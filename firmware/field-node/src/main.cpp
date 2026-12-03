// src/main.cpp: LoRaWAN field node (LilyGO T3 V1.6.1 / TTGO LoRa32 V2.1,
// MCCI LMIC, US915 sub-band 2). Reports GPS position, 12V battery voltage and a
// 24V float input, then deep-sleeps. Wakes on a timer or when the float changes.
//
// Status: payload, radio settings and join flow are proven on the bench with the
// LoRaWAN test sketch. The deep-sleep cycle in this file has not been run on
// hardware yet.

#include <Arduino.h>
#include <SPI.h>
#include <lmic.h>
#include <hal/hal.h>
#include "driver/rtc_io.h"
#include <TinyGPSPlus.h>
#include "credentials.h"   // copy include/credentials.example.h to include/credentials.h

// ---------------- Settings ----------------
#define TX_INTERVAL_S     900       // seconds between readings (15 minutes)
#define AWAKE_LIMIT_MS    180000    // give up and sleep if nothing was sent by then
#define GPS_WARM_WAIT_MS  4000      // wait this long for a fix when one was found before
#define GPS_COLD_WAIT_MS  45000     // wait this long on a first start
#define LOW_12V_MV        11800     // low-battery flag below this

#define PIN_FLOAT         4         // PC817 output: LOW means 24V is present at the float input
#define PIN_BATT12        36        // 12V battery divider (S_VP, ADC1)
#define PIN_GPS_RX        34        // GPS module TX connects here
#define PIN_GPS_PWR       25        // LOW turns the GPS power switch (Q1) on

#define R_TOP_OHMS        100000.0f
#define R_BOTTOM_OHMS     22000.0f
#define BATT_CAL          1.000f    // trim after comparing with a multimeter

// ---------------- LoRaWAN identity and radio pins ----------------
// Keys are hex strings in credentials.h, written exactly as the console shows them.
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

// LMIC wants the two EUIs least-significant byte first, and the AppKey as shown.
void os_getDevEui(u1_t* buf) { uint8_t t[8]; parseHex(DEVEUI_HEX, t, 8);  for (int i = 0; i < 8; i++) buf[i] = t[7 - i]; }
void os_getArtEui(u1_t* buf) { uint8_t t[8]; parseHex(JOINEUI_HEX, t, 8); for (int i = 0; i < 8; i++) buf[i] = t[7 - i]; }
void os_getDevKey(u1_t* buf) { parseHex(APPKEY_HEX, buf, 16); }

const lmic_pinmap lmic_pins = {
  .nss = 18,
  .rxtx = LMIC_UNUSED_PIN,
  .rst = 23,
  .dio = {26, 33, 32},
};

RTC_DATA_ATTR lmic_t RTC_LMIC;       // the LoRaWAN session survives deep sleep here
RTC_DATA_ATTR int32_t lastLat = 0;   // last good GPS fix, kept across sleeps
RTC_DATA_ATTR int32_t lastLon = 0;
RTC_DATA_ATTR bool haveFix = false;
static bool txDone = false;

// ---------------- Readings ----------------
static uint16_t read12vMv() {
  analogSetPinAttenuation(PIN_BATT12, ADC_11db);
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) { sum += analogReadMilliVolts(PIN_BATT12); delay(2); }
  float pinMv = sum / 16.0f;
  float mv = pinMv * ((R_TOP_OHMS + R_BOTTOM_OHMS) / R_BOTTOM_OHMS) * BATT_CAL;
  return (uint16_t)lroundf(mv);
}

static bool readFloatActive() {
  pinMode(PIN_FLOAT, INPUT_PULLUP);
  delay(10);
  int lows = 0;
  for (int i = 0; i < 5; i++) { if (digitalRead(PIN_FLOAT) == LOW) lows++; delay(5); }
  return lows >= 3;                  // LOW = the opto is on = 24V is present
}

static bool readGps(int32_t &lat, int32_t &lon, uint8_t &sats) {
  TinyGPSPlus gps;
  pinMode(PIN_GPS_PWR, OUTPUT);
  digitalWrite(PIN_GPS_PWR, LOW);    // power the GPS
  Serial1.begin(9600, SERIAL_8N1, PIN_GPS_RX, -1);   // receive only
  uint32_t waitMs = haveFix ? GPS_WARM_WAIT_MS : GPS_COLD_WAIT_MS;
  uint32_t start = millis();
  bool ok = false;
  while (millis() - start < waitMs) {
    while (Serial1.available()) gps.encode(Serial1.read());
    if (gps.location.isValid() && gps.location.age() < 2000) { ok = true; break; }
    delay(10);
  }
  if (ok) {
    lat = (int32_t)lround(gps.location.lat() * 1000000.0);
    lon = (int32_t)lround(gps.location.lng() * 1000000.0);
    sats = gps.satellites.isValid() ? (uint8_t)gps.satellites.value() : 0;
  }
  Serial1.end();
  digitalWrite(PIN_GPS_PWR, HIGH);   // power the GPS off
  pinMode(PIN_GPS_PWR, INPUT);       // R5 holds Q1 off during deep sleep
  return ok;
}

// ---------------- Payload ----------------
// See docs/payload-format.md.
// Bytes 0-1 battery in mV
// Byte 2:   low 4 bits flags (1 float 24V present, 2 low 12V battery,
//           4 GPS fix is fresh, 8 no fix since power-up), high 4 bits satellites (0-15)
// Bytes 3-6 latitude, 7-10 longitude (degrees x 1,000,000, signed, big-endian)
// 11 bytes is the most US915 allows at SF10 (DR0), the longest-range rate.
static uint8_t payload[11];

static void buildPayload() {
  uint8_t flags = 0;
  if (readFloatActive()) flags |= 0x01;          // read the float first, so a float wake is quick

  uint16_t battMv = read12vMv();
  if (battMv < LOW_12V_MV) flags |= 0x02;

  int32_t lat = lastLat, lon = lastLon;
  uint8_t sats = 0;
  if (readGps(lat, lon, sats)) {
    lastLat = lat; lastLon = lon; haveFix = true;
    flags |= 0x04;
  } else if (!haveFix) {
    flags |= 0x08;
  }

  payload[0] = battMv >> 8;  payload[1] = battMv & 0xFF;
  if (sats > 15) sats = 15;
  payload[2] = (uint8_t)((sats << 4) | (flags & 0x0F));
  uint32_t la = (uint32_t)lat, lo = (uint32_t)lon;
  payload[3] = la >> 24;  payload[4] = la >> 16;  payload[5] = la >> 8;  payload[6] = la;
  payload[7] = lo >> 24;  payload[8] = lo >> 16;  payload[9] = lo >> 8;  payload[10] = lo;
}

static void printPayload() {
  Serial.print("Payload: ");
  for (int i = 0; i < (int)sizeof(payload); i++) Serial.printf("%02X ", payload[i]);
  Serial.printf("\nbattery_mv=%u flags=0x%X sats=%u lat=%ld lon=%ld\n",
                (payload[0] << 8) | payload[1], payload[2] & 0x0F, payload[2] >> 4,
                (long)(int32_t)(((uint32_t)payload[3] << 24) | ((uint32_t)payload[4] << 16) | (payload[5] << 8) | payload[6]),
                (long)(int32_t)(((uint32_t)payload[7] << 24) | ((uint32_t)payload[8] << 16) | (payload[9] << 8) | payload[10]));
}

#ifdef BENCH_NO_RADIO
// ---------------- Wiring test: no radio ----------------
void onEvent(ev_t ev) {}   // the radio library expects this function to exist
void setup() { Serial.begin(115200); }
void loop() { buildPayload(); printPayload(); delay(2000); }

#else
// ---------------- Normal operation ----------------
void onEvent(ev_t ev) {
  switch (ev) {
    case EV_JOINING:     Serial.println(F("Joining")); break;
    case EV_JOINED:
      Serial.println(F("Joined"));
      LMIC_setLinkCheckMode(0);
      LMIC_setAdrMode(0);
      // KEEP_TXPOW keeps full transmit power. Passing 14 here (common in EU
      // examples) cuts US915 uplinks to 14 dBm, which cost us most packets.
      LMIC_setDrTxpow(DR_SF10, KEEP_TXPOW);
      break;
    case EV_JOIN_FAILED: Serial.println(F("Join failed")); break;
    case EV_TXCOMPLETE:  Serial.println(F("Sent")); txDone = true; break;
    default: break;
  }
}

static void goToSleep() {
  RTC_LMIC = LMIC;
  Serial.println(F("Sleeping"));
  Serial.flush();
  esp_sleep_enable_timer_wakeup((uint64_t)TX_INTERVAL_S * 1000000ULL);
  int level = digitalRead(PIN_FLOAT);
  rtc_gpio_pullup_en((gpio_num_t)PIN_FLOAT);
  rtc_gpio_pulldown_dis((gpio_num_t)PIN_FLOAT);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_FLOAT, level ? 0 : 1);   // wake when the float changes
  esp_deep_sleep_start();
}

void setup() {
  Serial.begin(115200);
  buildPayload();
  printPayload();

  SPI.begin(5, 19, 27, 18);       // SCK, MISO, MOSI, CS for the LoRa chip
  os_init();
  LMIC_reset();
  LMIC_setClockError(MAX_CLOCK_ERROR * 1 / 100);  // widen receive windows a little
  LMIC_selectSubBand(1);          // sub-band 2 (channels 8-15 and 65), which Helium uses
  if (RTC_LMIC.seqnoUp != 0) {
    LMIC = RTC_LMIC;              // resume the saved session instead of rejoining
    LMIC_setDrTxpow(DR_SF10, KEEP_TXPOW);   // reapply SF10 in case the network changed it
  }
  LMIC_setTxData2(1, payload, sizeof(payload), 0);   // joins first if there is no session
}

void loop() {
  os_runloop_once();
  bool jobsPending = os_queryTimeCriticalJobs(ms2osticksRound(30000));
  if (txDone && !jobsPending && !(LMIC.opmode & OP_TXRXPEND)) goToSleep();
  if (millis() > AWAKE_LIMIT_MS) goToSleep();   // no coverage: try again next cycle
}
#endif
