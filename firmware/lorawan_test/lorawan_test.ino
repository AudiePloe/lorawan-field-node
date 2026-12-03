// Field node LoRaWAN test: joins Helium through MeteoScientific (OTAA, US915
// sub-band 2) and sends the 11-byte payload the Datacake decoder expects.
// 11 bytes is the most US915 allows at SF10 (DR0), our longest-range setting.
// Board: LilyGO T3_V1.6.1 (TTGO LoRa32 V2.1)
// Serial Monitor 115200. Keys: s + Enter = send now, r + Enter = raw GPS on/off.
// Libraries (Library Manager): MCCI LoRaWAN LMIC library (Terry Moore),
// TinyGPSPlus (Mikal Hart), Adafruit SSD1306 (plus GFX and BusIO).
// Bench version: no deep sleep, stays awake, shows status on the OLED.

#include <Arduino.h>
#include <SPI.h>
#include <Wire.h>
#include <lmic.h>
#include <hal/hal.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <TinyGPSPlus.h>

// ---- Device keys ----
// Copy secrets.example.h to secrets.h in this folder and fill in your keys.
// secrets.h is listed in .gitignore so your keys never get committed.
#include "secrets.h"

const bool GPS_SWITCH_FITTED = false;  // true only if Q1 is fitted (then the green LED stays off)

const unsigned long TX_INTERVAL_MS = 5UL * 60UL * 1000UL;  // timed send every 5 minutes
const unsigned long MIN_GAP_MS     = 30000;                // float changes send, but not faster than this

// ---- Pins ----
const int PIN_BATT    = 36;  // S_VP, battery divider
const int PIN_FLOAT   = 4;   // IO4, PC817 output, LOW = 24V present
const int PIN_GPS_RX  = 34;  // IO34, from GPS TX
const int PIN_IO25    = 25;  // green LED, also Q1 gate
const int PIN_SDA     = 21;
const int PIN_SCL     = 22;

// ---- Battery divider ----
const float DIVIDER_RATIO = (100.0 + 22.0) / 22.0;
float BATT_CAL = 1.000;            // same value you found in the bench test
const uint16_t LOW_12V_MV = 11800;

// ---- LoRa radio pins on the T3 V1.6.1 ----
const lmic_pinmap lmic_pins = {
  .nss = 18,
  .rxtx = LMIC_UNUSED_PIN,
  .rst = 23,
  .dio = {26, 33, 32},
};

Adafruit_SSD1306 display(128, 64, &Wire, -1);
bool haveDisplay = false;
TinyGPSPlus gps;
HardwareSerial GPSSerial(1);

bool credsOk = false;
bool joined = false;
bool rawNmea = false;
bool everFix = false;
bool floatPending = false;
uint32_t uplinks = 0;
unsigned long lastTx = 0;
unsigned long lastScreen = 0;
char status[22] = "Starting";

int floatRaw = -1, floatStable = -1, reportedFloat = -1;
unsigned long floatChangedAt = 0;

uint8_t payload[11];

// ---------------------------------------------------------------------------
// Keys

static bool parseHex(const char* s, uint8_t* out, int n) {
  int count = 0, hi = -1;
  for (; *s; s++) {
    char c = *s;
    int v;
    if (c >= '0' && c <= '9') v = c - '0';
    else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
    else continue;                      // skip spaces, colons, dashes
    if (hi < 0) { hi = v; }
    else {
      if (count < n) out[count] = (uint8_t)((hi << 4) | v);
      count++;
      hi = -1;
    }
  }
  return count == n && hi < 0;
}

// LMIC wants the two EUIs least-significant byte first, the AppKey as shown.
void os_getDevEui(u1_t* buf) { uint8_t t[8];  parseHex(DEVEUI_HEX, t, 8);  for (int i = 0; i < 8; i++) buf[i] = t[7 - i]; }
void os_getArtEui(u1_t* buf) { uint8_t t[8];  parseHex(JOINEUI_HEX, t, 8); for (int i = 0; i < 8; i++) buf[i] = t[7 - i]; }
void os_getDevKey(u1_t* buf) { parseHex(APPKEY_HEX, buf, 16); }

// ---------------------------------------------------------------------------
// Status helpers

static void say(const char* msg) {
  strncpy(status, msg, sizeof(status) - 1);
  status[sizeof(status) - 1] = 0;
  Serial.printf("[%lus] %s\n", millis() / 1000, msg);
}

void heartbeat() {
  if (GPS_SWITCH_FITTED) return;
  // Joined: one short blink per second. Not joined yet: two quick blinks.
  unsigned long t = millis() % 1000;
  bool on = joined ? (t < 100) : (t < 80 || (t > 200 && t < 280));
  digitalWrite(PIN_IO25, on ? HIGH : LOW);
}

// ---------------------------------------------------------------------------
// Readings and payload

static uint16_t read12vMv() {
  uint32_t sum = 0;
  for (int i = 0; i < 32; i++) { sum += analogReadMilliVolts(PIN_BATT); delayMicroseconds(500); }
  float mv = (sum / 32.0f) * DIVIDER_RATIO * BATT_CAL;
  return (uint16_t)lroundf(mv);
}

void updateFloat() {
  int r = digitalRead(PIN_FLOAT);
  if (r != floatRaw) { floatRaw = r; floatChangedAt = millis(); }
  if (millis() - floatChangedAt >= 30) floatStable = floatRaw;
}

static bool gpsFresh() {
  return gps.location.isValid() && gps.location.age() < 5000;
}

// Bytes 0-1 battery mV
// Byte 2: low 4 bits flags (1 float 24V present, 2 low 12V battery,
//         4 GPS fix fresh, 8 no fix since power-up), high 4 bits satellites (0-15)
// Bytes 3-6 latitude, 7-10 longitude (degrees x 1,000,000, signed, big-endian)
static void buildPayload() {
  uint8_t flags = 0;
  if (floatStable == LOW) flags |= 0x01;

  uint16_t battMv = read12vMv();
  if (battMv < LOW_12V_MV) flags |= 0x02;

  static int32_t lastLat = 0, lastLon = 0;
  uint8_t sats = gps.satellites.isValid() ? (uint8_t)gps.satellites.value() : 0;
  if (gpsFresh()) {
    lastLat = (int32_t)lround(gps.location.lat() * 1000000.0);
    lastLon = (int32_t)lround(gps.location.lng() * 1000000.0);
    everFix = true;
    flags |= 0x04;
  } else if (!everFix) {
    flags |= 0x08;
  }

  payload[0] = battMv >> 8;  payload[1] = battMv & 0xFF;
  if (sats > 15) sats = 15;
  payload[2] = (uint8_t)((sats << 4) | (flags & 0x0F));
  uint32_t la = (uint32_t)lastLat, lo = (uint32_t)lastLon;
  payload[3] = la >> 24; payload[4] = la >> 16; payload[5] = la >> 8; payload[6]  = la;
  payload[7] = lo >> 24; payload[8] = lo >> 16; payload[9] = lo >> 8; payload[10] = lo;

  Serial.print("Payload hex: ");
  for (int i = 0; i < (int)sizeof(payload); i++) Serial.printf("%02X ", payload[i]);
  Serial.printf("\n  battery %u mV, flags 0x%02X, sats %u, lat %ld, lon %ld\n",
                battMv, flags, sats, (long)lastLat, (long)lastLon);
}

static void queueUplink(const char* why) {
  if (LMIC.opmode & (OP_TXRXPEND | OP_TXDATA)) {
    Serial.println("Radio busy, send skipped");
    return;
  }
  buildPayload();
  if (joined) LMIC_setDrTxpow(DR_SF10, KEEP_TXPOW);   // reapply SF10 in case the network changed it
  LMIC_setTxData2(1, payload, sizeof(payload), 0);  // port 1, unconfirmed
  lastTx = millis();
  Serial.printf("Queued uplink (%s)\n", why);
  say(joined ? "Sending..." : "Joining...");
}

// ---------------------------------------------------------------------------
// LoRaWAN events

void onEvent(ev_t ev) {
  char buf[22];
  switch (ev) {
    case EV_JOINING:         say("Joining..."); break;
    case EV_JOIN_TXCOMPLETE: say("No join reply, retry"); break;
    case EV_JOINED:
      joined = true;
      LMIC_setLinkCheckMode(0);
      LMIC_setAdrMode(0);
      LMIC_setDrTxpow(DR_SF10, KEEP_TXPOW);   // fixed SF10, keep full transmit power
      say("Joined");
      break;
    case EV_JOIN_FAILED:     say("Join failed"); break;
    case EV_REJOIN_FAILED:   say("Rejoin failed"); break;
    case EV_TXSTART:
      Serial.printf("[%lus] Radio transmitting: DR%d, %d dBm, %lu Hz\n",
                    millis() / 1000, (int)LMIC.datarate, (int)LMIC.txpow,
                    (unsigned long)LMIC.freq);
      break;
    case EV_TXCOMPLETE:
      uplinks++;
      snprintf(buf, sizeof(buf), "Sent #%lu", (unsigned long)uplinks);
      say(buf);
      if (LMIC.dataLen) Serial.printf("  Downlink received: %d bytes\n", LMIC.dataLen);
      break;
    default:
      Serial.printf("[%lus] LMIC event %d\n", millis() / 1000, (int)ev);
      break;
  }
}

// ---------------------------------------------------------------------------
// Display

void setupDisplay() {
  Wire.begin(PIN_SDA, PIN_SCL);
  uint8_t addr = 0;
  Wire.beginTransmission(0x3C);
  if (Wire.endTransmission() == 0) addr = 0x3C;
  else { Wire.beginTransmission(0x3D); if (Wire.endTransmission() == 0) addr = 0x3D; }
  if (addr && display.begin(SSD1306_SWITCHCAPVCC, addr)) {
    haveDisplay = true;
    display.setTextColor(SSD1306_WHITE);
    display.setTextSize(1);
  } else {
    Serial.println("OLED not found, continuing with Serial only");
  }
}

void refreshScreen() {
  if (!haveDisplay) return;
  display.clearDisplay();
  display.setCursor(0, 0);
  display.println(status);
  display.printf("Uplinks %lu\n", (unsigned long)uplinks);
  if (credsOk) {
    long next = (long)(TX_INTERVAL_MS - (millis() - lastTx)) / 1000;
    display.printf("Next in %lds\n", next < 0 ? 0 : next);
  } else {
    display.println("Set keys in sketch");
  }
  uint32_t mv = 0;
  for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_BATT);
  display.printf("Batt  %.2fV\n", (mv / 8.0f) * DIVIDER_RATIO * BATT_CAL / 1000.0f);
  display.printf("Float %s\n", floatStable == LOW ? "24V ON" : "OFF");
  int sats = gps.satellites.isValid() ? (int)gps.satellites.value() : 0;
  if (gps.charsProcessed() < 10 && millis() > 5000) display.println("GPS   NO DATA");
  else display.printf("GPS   %s sats %d\n", gpsFresh() ? "FIX" : "no fix", sats);
  display.display();
}

// ---------------------------------------------------------------------------

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\nField node LoRaWAN test");

  pinMode(PIN_IO25, OUTPUT);
  digitalWrite(PIN_IO25, LOW);
  pinMode(PIN_FLOAT, INPUT_PULLUP);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_BATT, ADC_11db);

  setupDisplay();

  GPSSerial.setRxBufferSize(1024);
  GPSSerial.begin(9600, SERIAL_8N1, PIN_GPS_RX, -1);

  floatRaw = floatStable = reportedFloat = digitalRead(PIN_FLOAT);

  uint8_t t8[8], t16[16];
  bool devOk  = parseHex(DEVEUI_HEX, t8, 8);
  bool joinOk = parseHex(JOINEUI_HEX, t8, 8);
  bool keyOk  = parseHex(APPKEY_HEX, t16, 16);
  bool keyBlank = true;                       // the example file's all-zero key
  for (int i = 0; i < 16; i++) if (t16[i]) keyBlank = false;
  if (keyBlank) keyOk = false;
  credsOk = devOk && joinOk && keyOk;
  if (!credsOk) {
    Serial.printf("Keys missing or wrong length: DevEUI %s, JoinEUI %s, AppKey %s\n",
                  devOk ? "ok" : "BAD", joinOk ? "ok" : "BAD", keyOk ? "ok" : "BAD");
    say("Keys not set");
    refreshScreen();
    return;
  }

  SPI.begin(5, 19, 27, 18);        // SCK, MISO, MOSI, CS for the LoRa chip
  os_init();
  LMIC_reset();
  LMIC_setClockError(MAX_CLOCK_ERROR * 1 / 100);  // widen receive windows a little
  LMIC_selectSubBand(1);           // sub-band 2 (channels 8-15 + 65), used by Helium

  queueUplink("startup");          // joins first, then sends
}

void loop() {
  if (credsOk) os_runloop_once();

  while (GPSSerial.available()) {
    char c = GPSSerial.read();
    gps.encode(c);
    if (rawNmea) Serial.write(c);
  }

  while (Serial.available()) {
    char k = Serial.read();
    if (k == 'r' || k == 'R') {
      rawNmea = !rawNmea;
      Serial.printf("\nRaw GPS output %s\n", rawNmea ? "ON" : "OFF");
    } else if ((k == 's' || k == 'S') && credsOk) {
      queueUplink("manual");
    }
  }

  heartbeat();

  updateFloat();
  if (floatStable != reportedFloat) {
    Serial.printf("[%lus] Float changed: %s\n", millis() / 1000,
                  floatStable == LOW ? "24V present" : "no 24V");
    reportedFloat = floatStable;
    floatPending = true;
  }

  bool radioActive = LMIC.opmode & OP_TXRXPEND;
  bool sendBusy = LMIC.opmode & (OP_TXRXPEND | OP_TXDATA | OP_JOINING);
  if (credsOk && !sendBusy) {
    if (floatPending && millis() - lastTx >= MIN_GAP_MS) {
      floatPending = false;
      queueUplink("float changed");
    } else if (millis() - lastTx >= TX_INTERVAL_MS) {
      queueUplink("timer");
    }
  }

  // Skip the screen while the radio is mid-exchange so receive windows stay on time
  if (!radioActive && millis() - lastScreen >= 2000) {
    lastScreen = millis();
    refreshScreen();
  }
}