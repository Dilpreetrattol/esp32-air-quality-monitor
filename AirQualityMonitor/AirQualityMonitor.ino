/*
 * Smart Air Quality Monitoring System
 * ESP32 + MQ135 (CO2/air quality) + MQ2 (combustible gas)
 * 16x2 I2C LCD + Blynk IoT dashboard + Buzzer/Push alerts
 *
 * See README.md for wiring, theory, and setup instructions.
 */

#define BLYNK_TEMPLATE_ID   "TMPL3WLzfRe_w"
#define BLYNK_TEMPLATE_NAME "air"
#define BLYNK_AUTH_TOKEN    "YOUR_BLYNK_AUTH_TOKEN"
#define BLYNK_PRINT Serial

#include <WiFi.h>
#include <BlynkSimpleEsp32.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <math.h>

// Wi-Fi credentials
char ssid[] = "YOUR_WIFI_SSID";
char pass[] = "YOUR_WIFI_PASSWORD";

// Pins
#define MQ135_PIN  34
#define MQ2_PIN    35
#define BUZZER_PIN 25

// ADC Constants
#define VCC     3.3
#define RL      10.0
#define ADC_MAX 4095.0

// MQ135 calibration constants
#define MQ135_PARA 116.6020682
#define MQ135_PARB -2.769034857
float RO_MQ135 = 1.74;

// MQ2 calibration constants
#define MQ2_PARA 574.25
#define MQ2_PARB -2.222
float RO_MQ2 = 9.8;

// Smoothing buffer
#define SMOOTH_SAMPLES 10
float co2Buffer[SMOOTH_SAMPLES];
float gasBuffer[SMOOTH_SAMPLES];
int bufIndex = 0;
bool bufFilled = false;

// LCD (I2C address 0x27, 16x2)
LiquidCrystal_I2C lcd(0x27, 16, 2);

BlynkTimer timer;
unsigned long lastBeep = 0;
int peakAQI = 0;
long peakCO2 = 0;
int lcdPage = 0;

float readVoltage(int pin) {
  long sum = 0;
  for (int i = 0; i < 20; i++) { sum += analogRead(pin); delay(3); }
  return (sum / 20.0 / ADC_MAX) * VCC;
}

float voltageToRs(float v) {
  if (v < 0.01) return 99999;
  return RL * (VCC - v) / v;
}

float toPPM(float rs, float ro, float para, float parb) {
  return para * pow(rs / ro, parb);
}

// Auto-calibrate RO on startup by averaging 50 samples in clean air
float calibrateSensor(int pin, float para, float parb) {
  float sum = 0;
  for (int i = 0; i < 50; i++) {
    sum += voltageToRs(readVoltage(pin));
    delay(20);
  }
  float rsAvg = sum / 50.0;
  // Assume clean-air ratio (RS/RO) close to 1 as a simple baseline estimate
  return rsAvg;
}

float smooth(float *buffer, float newValue) {
  buffer[bufIndex % SMOOTH_SAMPLES] = newValue;
  float sum = 0;
  int count = bufFilled ? SMOOTH_SAMPLES : (bufIndex % SMOOTH_SAMPLES) + 1;
  for (int i = 0; i < count; i++) sum += buffer[i];
  return sum / count;
}

int co2ToAQI(float ppm) {
  if (ppm <= 350)  return 10;
  if (ppm <= 600)  return map((long)ppm, 350,  600,  10, 50);
  if (ppm <= 1000) return map((long)ppm, 600,  1000, 50, 100);
  if (ppm <= 1500) return map((long)ppm, 1000, 1500, 100, 150);
  if (ppm <= 2000) return map((long)ppm, 1500, 2000, 150, 200);
  return 300;
}

String aqiLabel(int aqi) {
  if (aqi <= 50)  return "Good";
  if (aqi <= 100) return "Moderate";
  if (aqi <= 150) return "Unhealthy";
  if (aqi <= 200) return "V.Unhealthy";
  return "Hazardous";
}

void alertBuzzer(int aqi, int gas) {
  if (aqi > 150 || gas > 350) {
    if (millis() - lastBeep > 10000) {
      for (int i = 0; i < 3; i++) {
        digitalWrite(BUZZER_PIN, HIGH); delay(100);
        digitalWrite(BUZZER_PIN, LOW);  delay(100);
      }
      lastBeep = millis();
    }
  } else {
    digitalWrite(BUZZER_PIN, LOW);
  }
}

// LCD rotates 6 pages every 3 seconds:
// 0: AQI+Label  1: CO2 PPM  2: Gas PPM
// 3: Uptime     4: Peak CO2  5: WiFi RSSI
int lastAqi = 0, lastGas = 0, lastCo2 = 0;

void updateLCD() {
  lcd.clear();
  switch (lcdPage) {
    case 0:
      lcd.setCursor(0, 0); lcd.print("AQI: " + String(lastAqi));
      lcd.setCursor(0, 1); lcd.print(aqiLabel(lastAqi));
      break;
    case 1:
      lcd.setCursor(0, 0); lcd.print("CO2 Level");
      lcd.setCursor(0, 1); lcd.print(String(lastCo2) + " ppm");
      break;
    case 2:
      lcd.setCursor(0, 0); lcd.print("Gas Level");
      lcd.setCursor(0, 1); lcd.print(String(lastGas) + " ppm");
      break;
    case 3:
      lcd.setCursor(0, 0); lcd.print("Uptime");
      lcd.setCursor(0, 1); lcd.print(String(millis() / 1000) + " s");
      break;
    case 4:
      lcd.setCursor(0, 0); lcd.print("Peak CO2");
      lcd.setCursor(0, 1); lcd.print(String(peakCO2) + " ppm");
      break;
    case 5:
      lcd.setCursor(0, 0); lcd.print("WiFi RSSI");
      lcd.setCursor(0, 1); lcd.print(String(WiFi.RSSI()) + " dBm");
      break;
  }
  lcdPage = (lcdPage + 1) % 6;
}

void checkBlynk() {
  if (!Blynk.connected()) {
    Blynk.connect();
  }
}

void sendData() {           // called every 2 seconds
  float rs135  = voltageToRs(readVoltage(MQ135_PIN));
  float rawCO2 = constrain(toPPM(rs135, RO_MQ135, MQ135_PARA, MQ135_PARB), 350, 2000);
  float rs2    = voltageToRs(readVoltage(MQ2_PIN));
  float rawGas = constrain(toPPM(rs2, RO_MQ2, MQ2_PARA, MQ2_PARB), 0, 5000);

  // Rolling average applied
  float co2 = smooth(co2Buffer, rawCO2);
  float gas = smooth(gasBuffer, rawGas);
  bufIndex++;
  if (bufIndex >= SMOOTH_SAMPLES) bufFilled = true;

  int aqi = co2ToAQI(co2);

  lastAqi = aqi; lastGas = (int)gas; lastCo2 = (int)co2;
  if (aqi > peakAQI) peakAQI = aqi;
  if ((long)co2 > peakCO2) peakCO2 = (long)co2;

  Blynk.virtualWrite(V0, aqi);
  Blynk.virtualWrite(V1, (int)gas);
  Blynk.virtualWrite(V2, aqiLabel(aqi));
  Blynk.virtualWrite(V3, (int)co2);
  Blynk.virtualWrite(V4, peakAQI);
  Blynk.virtualWrite(V5, peakCO2);

  if (aqi > 150 || (int)gas > 350) {
    Blynk.logEvent("air_alert", "Danger! AQI:" + String(aqi));
  }
  alertBuzzer(aqi, (int)gas);
}

void setup() {
  Serial.begin(115200);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  Wire.begin(21, 22);
  lcd.init(); lcd.backlight();
  lcd.setCursor(0, 0); lcd.print("Connecting WiFi");

  Blynk.begin(BLYNK_AUTH_TOKEN, ssid, pass);
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print("Connected!");
  delay(1000);

  // 30-second warm-up, then auto-calibrate RO
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print("Warm-up...");
  for (int s = 30; s > 0; s--) {
    lcd.setCursor(0, 1); lcd.print(String(s) + "s remaining ");
    delay(1000);
  }

  RO_MQ135 = calibrateSensor(MQ135_PIN, MQ135_PARA, MQ135_PARB);
  RO_MQ2   = calibrateSensor(MQ2_PIN,   MQ2_PARA,   MQ2_PARB);

  lcd.clear();
  lcd.setCursor(0, 0); lcd.print("RO135:" + String(RO_MQ135, 2));
  lcd.setCursor(0, 1); lcd.print("RO2:" + String(RO_MQ2, 2));
  delay(2000);

  timer.setInterval(2000L,  sendData);
  timer.setInterval(30000L, checkBlynk);
  timer.setInterval(3000L,  updateLCD);
}

void loop() {
  Blynk.run();
  timer.run();
}
