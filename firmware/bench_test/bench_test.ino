// Field node bench test: 12V battery voltage, float input, GPS
// Board: LilyGO T3_V1.6.1 (TTGO LoRa32 V2.1)
// Serial Monitor: 115200 baud. Type r + Enter to toggle raw GPS (NMEA) output.
// Libraries (Library Manager): TinyGPSPlus (Mikal Hart), Adafruit SSD1306
// (say yes to installing Adafruit GFX and BusIO with it).
// No LoRa in this sketch. It only checks the three inputs.

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <TinyGPSPlus.h>

// ---- Is the GPS power MOSFET (Q1) fitted? ----
// The green onboard LED and the Q1 gate share IO25.
// false: GPS wired straight to 5V/3V3, IO25 blinks the green LED as a heartbeat.
// true:  IO25 is held LOW to keep the GPS on, so the LED stays off.
const bool GPS_SWITCH_FITTED = false;

// ---- Pins (match the schematic) ----
const int PIN_BATT    = 36;  // S_VP on the silkscreen. Divider midpoint (R1/R2).
const int PIN_FLOAT   = 4;   // IO4. PC817 pin 4 (collector), R4 10k pull-up to 3V3.
const int PIN_GPS_RX  = 34;  // IO34. Wire from GPS TX.
const int PIN_IO25    = 25;  // Green LED, also the Q1 gate (LOW = GPS on)
const int PIN_SDA     = 21;  // Onboard OLED I2C
const int PIN_SCL     = 22;

// ---- Battery divider ----
const float R1_K = 100.0;    // top resistor, k ohm
const float R2_K = 22.0;     // bottom resistor, k ohm
const float DIVIDER_RATIO = (R1_K + R2_K) / R2_K;  // about 5.545
float BATT_CAL = 1.000;      // after testing: multimeter volts / printed volts
const float LOW_BATT_V = 11.8;

const unsigned long REPORT_MS = 2000;

Adafruit_SSD1306 display(128, 64, &Wire, -1);
bool haveDisplay = false;

TinyGPSPlus gps;
HardwareSerial GPSSerial(1);

bool rawNmea = false;
int  reportedFloat = -1;
unsigned long lastReport = 0;

// Float debounce state
int  floatRaw = -1;
int  floatStable = -1;
unsigned long floatChangedAt = 0;

// ---------------------------------------------------------------------------

bool i2cPresent(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

void setupDisplay() {
  Wire.begin(PIN_SDA, PIN_SCL);

  Serial.print("I2C scan:");
  int found = 0;
  for (uint8_t a = 1; a < 127; a++) {
    if (i2cPresent(a)) { Serial.printf(" 0x%02X", a); found++; }
  }
  Serial.println(found ? "" : " nothing found");

  uint8_t addr = 0;
  if (i2cPresent(0x3C)) addr = 0x3C;
  else if (i2cPresent(0x3D)) addr = 0x3D;

  if (addr == 0) {
    Serial.println("OLED: not found on SDA 21 / SCL 22. Check it is soldered on"
                   " and all 4 pins (GND, VCC, SCL, SDA) are connected.");
    return;
  }
  if (!display.begin(SSD1306_SWITCHCAPVCC, addr)) {
    Serial.println("OLED: found but failed to start (out of memory)");
    return;
  }
  haveDisplay = true;
  Serial.printf("OLED: OK at 0x%02X\n", addr);

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("Field node test");
  display.println("Starting...");
  display.display();
}

void heartbeat() {
  if (GPS_SWITCH_FITTED) return;
  // Short green blink once per second
  digitalWrite(PIN_IO25, (millis() % 1000) < 100 ? HIGH : LOW);
}

float readPinMillivolts() {
  uint32_t sum = 0;
  for (int i = 0; i < 32; i++) {
    sum += analogReadMilliVolts(PIN_BATT);  // factory-calibrated reading
    delayMicroseconds(500);
  }
  return sum / 32.0;
}

void updateFloat() {
  int r = digitalRead(PIN_FLOAT);
  if (r != floatRaw) {
    floatRaw = r;
    floatChangedAt = millis();
  }
  if (millis() - floatChangedAt >= 30) {
    floatStable = floatRaw;
  }
}

const char* floatText(int level) {
  // PC817 LED lit (24V through the float contact) pulls IO4 LOW.
  return level == LOW ? "24V PRESENT (float contact closed, IO4 LOW)"
                      : "no 24V (float contact open, IO4 HIGH)";
}

void printReport() {
  unsigned long s = millis() / 1000;
  Serial.printf("\n---- %lus ----\n", s);

  // Battery
  float pinMv = readPinMillivolts();
  float battV = pinMv / 1000.0 * DIVIDER_RATIO * BATT_CAL;
  const char* battNote;
  if (pinMv < 50)           battNote = "~0V: check battery + wire, R1, R2, BAT- on GND";
  else if (pinMv > 3000)    battNote = "near ADC limit (about 17V max): check divider";
  else if (battV < LOW_BATT_V) battNote = "LOW";
  else                      battNote = "OK";
  Serial.printf("Battery : %.2f V   (S_VP pin %.0f mV)   %s\n", battV, pinMv, battNote);

  // Float
  Serial.printf("Float   : %s\n", floatText(floatStable));

  // GPS
  Serial.printf("GPS data: %lu chars, %lu good sentences, %lu bad checksums\n",
                (unsigned long)gps.charsProcessed(),
                (unsigned long)gps.passedChecksum(),
                (unsigned long)gps.failedChecksum());

  bool gpsNoData = gps.charsProcessed() < 10 && s > 5;
  if (gpsNoData) {
    Serial.println("          NO DATA: check GPS VCC/GND, GPS TX to IO34, and Q1/IO25 if fitted");
  } else if (gps.failedChecksum() > gps.passedChecksum() && gps.charsProcessed() > 500) {
    Serial.println("          Mostly bad data: wrong baud rate or noisy wiring");
  }

  int sats = gps.satellites.isValid() ? (int)gps.satellites.value() : 0;
  bool fix = gps.location.isValid() && gps.location.age() < 5000;
  if (fix) {
    Serial.printf("GPS fix : YES  lat %.6f  lon %.6f  sats %d  hdop %.1f  age %lu ms\n",
                  gps.location.lat(), gps.location.lng(), sats,
                  gps.hdop.isValid() ? gps.hdop.hdop() : 99.9,
                  (unsigned long)gps.location.age());
  } else {
    Serial.printf("GPS fix : NO   sats %d  (first fix outdoors can take 1 to 5 min;"
                  " module LED blinks once it has a fix)\n", sats);
  }

  // OLED
  if (haveDisplay) {
    display.clearDisplay();
    display.setCursor(0, 0);
    display.printf("Field node  %lus\n", s);
    display.printf("Batt  %.2fV %s\n", battV,
                   pinMv < 50 ? "NONE" : (battV < LOW_BATT_V ? "LOW" : "OK"));
    display.printf("Float %s\n", floatStable == LOW ? "24V ON" : "OFF");
    if (gpsNoData) {
      display.println("GPS   NO DATA");
    } else {
      display.printf("GPS   %s  sats %d\n", fix ? "FIX" : "no fix", sats);
    }
    if (fix) {
      display.printf("%.5f\n%.5f\n", gps.location.lat(), gps.location.lng());
    } else {
      display.printf("chars %lu\n", (unsigned long)gps.charsProcessed());
    }
    display.display();
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\nField node bench test");
  Serial.println("Type r + Enter to toggle raw GPS output.");

  pinMode(PIN_IO25, OUTPUT);
  digitalWrite(PIN_IO25, LOW);          // GPS on if Q1 fitted; LED off otherwise

  pinMode(PIN_FLOAT, INPUT_PULLUP);     // R4 is the main pull-up; this is backup

  analogReadResolution(12);
  analogSetPinAttenuation(PIN_BATT, ADC_11db);  // about 0 to 3.1 V at the pin

  setupDisplay();

  GPSSerial.setRxBufferSize(1024);
  GPSSerial.begin(9600, SERIAL_8N1, PIN_GPS_RX, -1);  // RX only, no TX pin

  floatRaw = digitalRead(PIN_FLOAT);
  floatStable = floatRaw;
  reportedFloat = floatStable;
}

void loop() {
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
    }
  }

  heartbeat();

  updateFloat();
  if (floatStable != reportedFloat) {
    Serial.printf("\n>>> FLOAT CHANGED at %lus: %s\n", millis() / 1000, floatText(floatStable));
    reportedFloat = floatStable;
    lastReport = 0;  // refresh the screen right away
  }

  if (!rawNmea && millis() - lastReport >= REPORT_MS) {
    lastReport = millis();
    printReport();
  }
}
