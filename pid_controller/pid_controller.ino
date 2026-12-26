#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <esp_wifi.h>
#include <U8g2lib.h>
#include <Wire.h>
#include "webpage.h"

#define TCAADDR 0x70
U8G2_SH1106_128X64_NONAME_F_HW_I2C u8g2(U8G2_R0, U8X8_PIN_NONE);

// ═══════════════════════════════════════════
// WiFi Access Point
// ═══════════════════════════════════════════
const char* AP_SSID = "PID_Controller";
const char* AP_PASS = "12345678";

WebServer server(80);
DNSServer dnsServer;

// ═══════════════════════════════════════════
// أطراف الأزرار — أطراف آمنة مع WiFi
// (GPIO 25,26,27,14 = ADC2 يتعارض مع WiFi!)
// ═══════════════════════════════════════════
const int PIN_BTN_SELECT = 16;   // كان 25 (ADC2)
const int PIN_BTN_UP     = 17;   // كان 26 (ADC2)
const int PIN_BTN_DOWN   = 18;   // كان 27 (ADC2)
const int PIN_BTN_STEP   = 19;   // كان 14 (ADC2)
const int PIN_BTN_RESET  =  0;   // BOOT — آمن

// ═══════════════════════════════════════════
// أطراف المحرك والإنكودر
// ═══════════════════════════════════════════
const int PIN_ENC_A = 26; // تم التغيير من 34 إلى 26 (لأن 26 يدعم Pull-up الداخلي)
const int PIN_ENC_B = 27; // تم التغيير من 35 إلى 27 (لأن 27 يدعم Pull-up الداخلي)
const int PIN_MOT_ENA = 32;
const int PIN_MOT_IN1 = 33;
const int PIN_MOT_IN2 = 25;

// إعدادات الـ PWM للمحرك
const int PWM_FREQ = 5000;
const int PWM_RES = 8; // 0-255

// متغيرات الإنكودر والـ PID
volatile long encoderCount = 0;
// ✅ تم التصحيح: فرة واحدة = 1350 نبضة (تم التحقق من الكود البسيط)
float TICKS_PER_REV = 1350.0f;

unsigned long lastPidTime = 0;
float integral = 0;
float prevError = 0;
const unsigned long PID_INTERVAL = 10; // 10 ms

// ═══════════════════════════════════════════
// حدود كل معامل
// ═══════════════════════════════════════════
const float MAX_KP  = 10.0f;
const float MAX_KI  =  5.0f;
const float MAX_KD  =  1.0f;
const float MAX_DEG = 360.0f;
const float MIN_VAL =  0.0f;

// ═══════════════════════════════════════════
// القيم الحالية
// ═══════════════════════════════════════════
float val_sp = 180.0f;
float val_kp =   8.0f;
float val_ki =   0.1f;
float val_kd =   0.05f;
float current_degree = 0.0f;

// ═══════════════════════════════════════════
// الخطوات
// ═══════════════════════════════════════════
const float STEPS[]      = { 100.0f, 10.0f, 1.0f, 0.1f, 0.01f };
const char* STEP_NAMES[] = { "100",  "10",  "1",  "0.1", "0.01" };
const int   STEPS_COUNT  = 5;
int stepIdx = 2;
unsigned long stepFlashTime = 0;

// ═══════════════════════════════════════════
// المعامل النشط
// ═══════════════════════════════════════════
int activeParam = 0;
const char* PARAM_NAMES[] = { "SETPOINT", "Kp GAIN", "Ki GAIN", "Kd GAIN" };

// ═══════════════════════════════════════════
// أزرار — Debounce + Long Press
// ═══════════════════════════════════════════
struct Button {
  int       pin;
  bool      lastState   = HIGH;
  bool      pressed     = false;
  bool      held        = false;
  uint32_t  pressTime   = 0;
  uint32_t  repeatTime  = 0;
};

Button btnUp, btnDown;

const uint32_t DEBOUNCE_MS =  30;
const uint32_t HOLD_DELAY  = 500;
const uint32_t REPEAT_RATE =  80;

bool updateButton(Button& btn) {
  bool reading = digitalRead(btn.pin);
  uint32_t now = millis();
  bool fired = false;

  if (reading == LOW && btn.lastState == HIGH) {
    btn.pressTime  = now;
    btn.repeatTime = now + HOLD_DELAY;
    btn.pressed    = false;
    btn.held       = false;
  }
  if (reading == LOW) {
    if ((now - btn.pressTime) >= DEBOUNCE_MS && !btn.pressed) {
      btn.pressed = true;
      fired = true;
    }
    if (btn.pressed && !btn.held && now >= btn.repeatTime) {
      btn.held = true;
      btn.repeatTime = now + REPEAT_RATE;
      fired = true;
    } else if (btn.held && now >= btn.repeatTime) {
      btn.repeatTime = now + REPEAT_RATE;
      fired = true;
    }
  }
  if (reading == HIGH && btn.lastState == LOW) {
    btn.pressed = false;
    btn.held    = false;
  }
  btn.lastState = reading;
  return fired;
}

// ═══════════════════════════════════════════
// مقاطعات الإنكودر — Full Quadrature (A + B)
// ✅ تم إضافة كلا المقاطعتين لدقة عالية
// ═══════════════════════════════════════════
void IRAM_ATTR isrA() {
  if (digitalRead(PIN_ENC_A) == digitalRead(PIN_ENC_B)) encoderCount++;
  else encoderCount--;
}
void IRAM_ATTR isrB() {
  if (digitalRead(PIN_ENC_A) != digitalRead(PIN_ENC_B)) encoderCount++;
  else encoderCount--;
}

// ═══════════════════════════════════════════
// التحكم في المحرك (Motor Control)
// ✅ MIN_PWM: الحد الأدنى لكسر ثقل الـ Gearbox
// ═══════════════════════════════════════════
const int MIN_PWM = 80; // أقل من هذا يوقف الماطور بسبب الـ Gearbox

void setMotor(int speed) {
  if (speed > 0) {
    digitalWrite(PIN_MOT_IN1, HIGH);
    digitalWrite(PIN_MOT_IN2, LOW);
    // ✅ إذا كان الأمر بالتحرك للأمام، نضمن الحد الأدنى
    speed = constrain(speed, MIN_PWM, 255);
  } else if (speed < 0) {
    digitalWrite(PIN_MOT_IN1, LOW);
    digitalWrite(PIN_MOT_IN2, HIGH);
    speed = -speed;
    // ✅ إذا كان الأمر بالتحرك للخلف، نضمن الحد الأدنى
    speed = constrain(speed, MIN_PWM, 255);
  } else {
    // توقف تام
    digitalWrite(PIN_MOT_IN1, LOW);
    digitalWrite(PIN_MOT_IN2, LOW);
    speed = 0;
  }
  ledcWrite(PIN_MOT_ENA, speed);
}

// ═══════════════════════════════════════════
// Graph Buffer
// ═══════════════════════════════════════════
#define GRAPH_W 96
#define GRAPH_H 36
#define GRAPH_X 24
#define GRAPH_Y 16

float spHistory[GRAPH_W] = {};
float pvHistory[GRAPH_W] = {};
uint8_t histIdx = 0;

// علم تحديث الشاشات
bool needScreenUpdate = false;
bool needGraphUpdate  = false;
unsigned long lastScreenRefresh = 0;

// ═══════════════════════════════════════════
// TCA Multiplexer
// ═══════════════════════════════════════════
void tcaSelect(uint8_t i) {
  if (i > 7) return;
  Wire.beginTransmission(TCAADDR);
  Wire.write(1 << i);
  Wire.endTransmission();
}

// ═══════════════════════════════════════════
// رسم شاشة معامل
// ═══════════════════════════════════════════
void drawValueScreen(uint8_t port, const char* title, float value,
                     int decimals, bool isDegree, float maxVal, bool isActive) {
  tcaSelect(port);
  u8g2.clearBuffer();

  u8g2.drawRFrame(0, 0, 128, 64, 3);
  if (isActive) u8g2.drawRFrame(2, 2, 124, 60, 2);

  u8g2.setDrawColor(1);
  u8g2.drawBox(1, 1, 126, 13);
  u8g2.setDrawColor(0);
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(4, 11, title);

  if (isActive) {
    u8g2.setFont(u8g2_font_5x7_tf);
    char stpBuf[16];
    snprintf(stpBuf, sizeof(stpBuf), "Stp:%s", STEP_NAMES[stepIdx]);
    int w = u8g2.getStrWidth(stpBuf);
    u8g2.drawStr(124 - w, 11, stpBuf);
  }
  u8g2.setDrawColor(1);

  u8g2.setFont(u8g2_font_logisoso24_tn);
  char buf[16];
  if      (decimals == 1) snprintf(buf, sizeof(buf), "%.1f",  value);
  else if (decimals == 4) snprintf(buf, sizeof(buf), "%.4f",  value);
  else                    snprintf(buf, sizeof(buf), "%d",    (int)value);
  u8g2.drawStr(4, 54, buf);

  if (isActive) {
    char* dotPtr = strchr(buf, '.');
    int dotIdx = (dotPtr != NULL) ? (dotPtr - buf) : strlen(buf);
    int targetIdx = -1;
    if      (stepIdx == 0) targetIdx = dotIdx - 3;
    else if (stepIdx == 1) targetIdx = dotIdx - 2;
    else if (stepIdx == 2) targetIdx = dotIdx - 1;
    else if (stepIdx == 3) targetIdx = dotIdx + 1;
    else if (stepIdx == 4) targetIdx = dotIdx + 2;

    if (targetIdx >= 0 && targetIdx < (int)strlen(buf)) {
      char temp[16];
      strncpy(temp, buf, targetIdx);
      temp[targetIdx] = '\0';
      int xStart = 4 + u8g2.getStrWidth(temp);
      char digitStr[2] = { buf[targetIdx], '\0' };
      int dWidth = u8g2.getStrWidth(digitStr);
      u8g2.drawBox(xStart, 56, dWidth, 2);
      
      if (millis() - stepFlashTime < 150) {
        u8g2.setDrawColor(2);
        u8g2.drawBox(xStart - 2, 28, dWidth + 4, 30);
        u8g2.setDrawColor(1);
      }
    } else {
      if (millis() - stepFlashTime < 150) {
        u8g2.setDrawColor(2);
        u8g2.drawBox(4, 28, u8g2.getStrWidth(buf), 30);
        u8g2.setDrawColor(1);
      }
    }
  }

  if (isDegree) {
    int xEnd = 4 + u8g2.getStrWidth(buf) + 2;
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawCircle(xEnd + 2, 30, 2);
  }

  if (maxVal > 0) {
    int filled = constrain((int)((value / maxVal) * 116.0f), 0, 116);
    u8g2.drawFrame(6, 57, 116, 5);
    if (filled > 0) u8g2.drawBox(6, 57, filled, 5);
  }

  u8g2.sendBuffer();
}

// ═══════════════════════════════════════════
// شاشة Graph
// ═══════════════════════════════════════════
void drawGraphScreen(uint8_t port, float sp, float pv) {
  tcaSelect(port);
  u8g2.clearBuffer();
  u8g2.drawRFrame(0, 0, 128, 64, 3);

  u8g2.setDrawColor(1);
  u8g2.drawBox(1, 1, 126, 13);
  u8g2.setDrawColor(0);
  u8g2.setFont(u8g2_font_5x7_tf);
  u8g2.drawStr(4, 11, "SP --- PV ___");
  u8g2.setDrawColor(1);

  u8g2.drawFrame(GRAPH_X, GRAPH_Y, GRAPH_W, GRAPH_H);
  u8g2.setFont(u8g2_font_4x6_tf);
  u8g2.drawStr(1, GRAPH_Y + 6, "360");
  u8g2.drawStr(4, GRAPH_Y + GRAPH_H - 1, "0");

  for (int i = 0; i < GRAPH_W - 1; i++) {
    if (i % 3 != 0) continue;
    int idx = (histIdx + i) % GRAPH_W;
    int y = GRAPH_Y + GRAPH_H - 1 - (int)(spHistory[idx] / MAX_DEG * (GRAPH_H - 2));
    y = constrain(y, GRAPH_Y + 1, GRAPH_Y + GRAPH_H - 1);
    u8g2.drawPixel(GRAPH_X + i, y);
  }

  for (int i = 0; i < GRAPH_W - 1; i++) {
    int i0 = (histIdx + i) % GRAPH_W;
    int i1 = (histIdx + i + 1) % GRAPH_W;
    int y0 = GRAPH_Y + GRAPH_H - 1 - (int)(pvHistory[i0] / MAX_DEG * (GRAPH_H - 2));
    int y1 = GRAPH_Y + GRAPH_H - 1 - (int)(pvHistory[i1] / MAX_DEG * (GRAPH_H - 2));
    y0 = constrain(y0, GRAPH_Y + 1, GRAPH_Y + GRAPH_H - 1);
    y1 = constrain(y1, GRAPH_Y + 1, GRAPH_Y + GRAPH_H - 1);
    u8g2.drawLine(GRAPH_X + i, y0, GRAPH_X + i + 1, y1);
  }

  char buf[24];
  u8g2.setFont(u8g2_font_4x6_tf);
  snprintf(buf, sizeof(buf), "SP:%.0f  PV:%.0f", sp, pv);
  u8g2.drawStr(GRAPH_X, 62, buf);
  u8g2.sendBuffer();
}

// ═══════════════════════════════════════════
// تحديث جميع الشاشات
// ═══════════════════════════════════════════
void updateAllScreens(bool graphToo) {
  drawValueScreen(0, "SETPOINT", val_sp, 1,  true,  MAX_DEG, activeParam == 0);
  drawValueScreen(2, "Kp GAIN",  val_kp, 4,  false, MAX_KP,  activeParam == 1);
  drawValueScreen(3, "Ki GAIN",  val_ki, 4,  false, MAX_KI,  activeParam == 2);
  drawValueScreen(4, "Kd GAIN",  val_kd, 4,  false, MAX_KD,  activeParam == 3);

  if (graphToo) {
    spHistory[histIdx] = val_sp;
    pvHistory[histIdx] = current_degree;
    histIdx = (histIdx + 1) % GRAPH_W;
    drawGraphScreen(1, val_sp, current_degree);
  }
}

// ═══════════════════════════════════════════
// تغيير القيمة
// ═══════════════════════════════════════════
void applyChange(float delta) {
  switch (activeParam) {
    case 0: val_sp = constrain(val_sp + delta, MIN_VAL, MAX_DEG); break;
    case 1: val_kp = constrain(val_kp + delta, MIN_VAL, MAX_KP);  break;
    case 2: val_ki = constrain(val_ki + delta, MIN_VAL, MAX_KI);  break;
    case 3: val_kd = constrain(val_kd + delta, MIN_VAL, MAX_KD);  break;
  }
}

// ═══════════════════════════════════════════
// إرسال JSON بالحالة الحالية
// ═══════════════════════════════════════════
void sendStateJSON() {
  char json[200];
  snprintf(json, sizeof(json),
    "{\"sp\":%.2f,\"kp\":%.4f,\"ki\":%.4f,\"kd\":%.4f,\"pv\":%.2f,\"active\":%d,\"step\":%d}",
    val_sp, val_kp, val_ki, val_kd, current_degree, activeParam, stepIdx);
  server.send(200, "application/json", json);
}

// ═══════════════════════════════════════════
// معالجات Web Server
// ═══════════════════════════════════════════
void handleRoot() {
  server.send_P(200, "text/html", HTML_PAGE);
}

void handleData() {
  sendStateJSON();
}

void handleCmd() {
  String action = server.arg("action");

  if (action == "up") {
    applyChange(+STEPS[stepIdx]);
    needScreenUpdate = true;
    if (activeParam == 0) needGraphUpdate = true;

  } else if (action == "down") {
    applyChange(-STEPS[stepIdx]);
    needScreenUpdate = true;
    if (activeParam == 0) needGraphUpdate = true;

  } else if (action == "select") {
    if (server.hasArg("param")) {
      activeParam = constrain(server.arg("param").toInt(), 0, 3);
    } else {
      activeParam = (activeParam + 1) % 4;
    }
    needScreenUpdate = true;

  } else if (action == "step") {
    if (server.hasArg("idx")) {
      stepIdx = constrain(server.arg("idx").toInt(), 0, STEPS_COUNT - 1);
    } else {
      stepIdx = (stepIdx + 1) % STEPS_COUNT;
    }
    stepFlashTime = millis();
    needScreenUpdate = true;

  } else if (action == "reset") {
    val_sp = 0; val_kp = 0; val_ki = 0; val_kd = 0;
    stepIdx = 2; activeParam = 0;
    histIdx = 0;
    for (int i = 0; i < GRAPH_W; i++) { spHistory[i] = 0; pvHistory[i] = 0; }

    // رسالة Reset على الشاشات
    for (int i = 0; i <= 4; i++) {
      tcaSelect(i);
      u8g2.clearBuffer();
      u8g2.drawRFrame(0, 0, 128, 64, 3);
      u8g2.setDrawColor(1);
      u8g2.drawBox(1, 1, 126, 13);
      u8g2.setDrawColor(0);
      u8g2.setFont(u8g2_font_6x10_tf);
      u8g2.drawStr(4, 11, "** RESET **");
      u8g2.setDrawColor(1);
      u8g2.setFont(u8g2_font_logisoso24_tn);
      u8g2.drawStr(30, 50, "0.0");
      u8g2.sendBuffer();
    }
    delay(500);
    needScreenUpdate = true;
    needGraphUpdate  = true;
    Serial.println("=== RESET ALL ===");
  }

  sendStateJSON();
}

void handleNotFound() {
  server.sendHeader("Location", "/");
  server.send(302, "text/plain", "Redirecting...");
}

// ═══════════════════════════════════════════
// Setup
// ═══════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("=== PID Controller Starting ===");

  // ════════════════════════════════════════
  // 1) WiFi أولاً — قبل أي شيء آخر
  // ════════════════════════════════════════
  WiFi.persistent(false);
  WiFi.disconnect(true, true);  // disconnect + erase credentials
  WiFi.mode(WIFI_OFF);
  delay(500);

  WiFi.mode(WIFI_AP);
  delay(300);

  // أقصى طاقة بث
  esp_wifi_set_max_tx_power(78);  // 19.5 dBm max

  // ضبط IP ثابت
  IPAddress apIP(192, 168, 4, 1);
  IPAddress gateway(192, 168, 4, 1);
  IPAddress subnet(255, 255, 255, 0);
  WiFi.softAPConfig(apIP, gateway, subnet);
  delay(200);

  // بث الشبكة — قناة 6، غير مخفية، حد 4 أجهزة
  bool apOK = WiFi.softAP(AP_SSID, AP_PASS, 6, 0, 4);
  delay(1000);

  IPAddress ip = WiFi.softAPIP();
  Serial.println("--- WiFi Status ---");
  Serial.print("AP started: "); Serial.println(apOK ? "YES" : "FAILED");
  Serial.print("SSID: ");       Serial.println(AP_SSID);
  Serial.print("Pass: ");       Serial.println(AP_PASS);
  Serial.print("AP IP: ");      Serial.println(ip);
  Serial.print("WiFi Mode: ");  Serial.println(WiFi.getMode());
  Serial.print("MAC: ");        Serial.println(WiFi.softAPmacAddress());
  Serial.println("-------------------");

  // Web Server Routes
  server.on("/",     HTTP_GET, handleRoot);
  server.on("/data", HTTP_GET, handleData);
  server.on("/cmd",  HTTP_GET, handleCmd);
  server.onNotFound(handleNotFound);
  server.begin();

  // Captive Portal DNS
  dnsServer.start(53, "*", ip);

  Serial.println("Web Server Started");

  // ════════════════════════════════════════
  // 2) أزرار — أطراف آمنة فقط
  // ════════════════════════════════════════
  pinMode(PIN_BTN_SELECT, INPUT_PULLUP);
  pinMode(PIN_BTN_UP,     INPUT_PULLUP);
  pinMode(PIN_BTN_DOWN,   INPUT_PULLUP);
  pinMode(PIN_BTN_STEP,   INPUT_PULLUP);
  pinMode(PIN_BTN_RESET,  INPUT_PULLUP);
  btnUp.pin   = PIN_BTN_UP;
  btnDown.pin = PIN_BTN_DOWN;

  // ════════════════════════════════════════
  // 3) المحرك والإنكودر
  // ════════════════════════════════════════
  pinMode(PIN_ENC_A, INPUT_PULLUP);
  pinMode(PIN_ENC_B, INPUT_PULLUP);
  // ✅ تم تفعيل كلا المقاطعتين على CHANGE لـ Full Quadrature
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), isrA, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), isrB, CHANGE);

  pinMode(PIN_MOT_IN1, OUTPUT);
  pinMode(PIN_MOT_IN2, OUTPUT);
  ledcAttach(PIN_MOT_ENA, PWM_FREQ, PWM_RES);
  setMotor(0);

  // ════════════════════════════════════════
  // 3) I2C + شاشات OLED
  // ════════════════════════════════════════
  Wire.begin(21, 22);
  Wire.setClock(100000); // تم تخفيض السرعة إلى 100kHz لزيادة استقرار I2C
  Wire.setTimeOut(100);  // منع تعليق (Freeze) مكتبة الـ Wire

  for (int i = 0; i <= 4; i++) {
    tcaSelect(i);
    u8g2.begin();
    u8g2.setBusClock(100000); // توافق مع سرعة الـ I2C الجديدة
    u8g2.clearBuffer();
    u8g2.drawRFrame(0, 0, 128, 64, 3);
    u8g2.setDrawColor(1);
    u8g2.drawBox(1, 1, 126, 13);
    u8g2.setDrawColor(0);
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(4, 11, "WiFi Ready");
    u8g2.setDrawColor(1);
    u8g2.setFont(u8g2_font_6x10_tf);
    u8g2.drawStr(4, 30, AP_SSID);
    u8g2.setFont(u8g2_font_5x7_tf);
    u8g2.drawStr(4, 44, ip.toString().c_str());
    u8g2.drawStr(4, 56, "Pass: 12345678");
    u8g2.sendBuffer();
    delay(30);
  }
  delay(1500);

  // تاريخ Graph
  for (int i = 0; i < GRAPH_W; i++) {
    spHistory[i] = val_sp;
    pvHistory[i] = 0;
  }

  // رسم الشاشات الابتدائية
  updateAllScreens(true);
}

// ═══════════════════════════════════════════
// Loop
// ═══════════════════════════════════════════
void loop() {
  // معالجة DNS و HTTP
  dnsServer.processNextRequest();
  server.handleClient();

  bool changed  = false;
  bool graphUpd = false;

  // ── زر SELECT ───────────────────────────
  {
    bool reading = digitalRead(PIN_BTN_SELECT);
    static bool lastSel = HIGH;
    static uint32_t selTime = 0;
    uint32_t now = millis();
    if (reading == LOW && lastSel == HIGH) selTime = now;
    if (reading == HIGH && lastSel == LOW) {
      if (now - selTime >= DEBOUNCE_MS) {
        activeParam = (activeParam + 1) % 4;
        changed = true;
      }
    }
    lastSel = reading;
  }

  // ── زر UP (مع تكرار) ───────────────────
  if (updateButton(btnUp)) {
    applyChange(+STEPS[stepIdx]);
    changed = true;
    graphUpd = (activeParam == 0);
  }

  // ── زر DOWN (مع تكرار) ─────────────────
  if (updateButton(btnDown)) {
    applyChange(-STEPS[stepIdx]);
    changed = true;
    graphUpd = (activeParam == 0);
  }

  // ── زر STEP ────────────────────────────
  {
    bool reading = digitalRead(PIN_BTN_STEP);
    static bool lastStep = HIGH;
    static uint32_t stepTime = 0;
    uint32_t now = millis();
    if (reading == LOW && lastStep == HIGH) stepTime = now;
    if (reading == HIGH && lastStep == LOW) {
      if (now - stepTime >= DEBOUNCE_MS) {
        stepIdx = (stepIdx + 1) % STEPS_COUNT;
        stepFlashTime = millis();
        changed = true;
      }
    }
    lastStep = reading;
  }

  // ── زر BOOT — Reset ───────────────────
  {
    bool reading = digitalRead(PIN_BTN_RESET);
    static bool lastRst = HIGH;
    static uint32_t rstTime = 0;
    uint32_t now = millis();
    if (reading == LOW && lastRst == HIGH) rstTime = now;
    if (reading == HIGH && lastRst == LOW) {
      if (now - rstTime >= DEBOUNCE_MS) {
        val_sp = 0; val_kp = 0; val_ki = 0; val_kd = 0;
        stepIdx = 2; activeParam = 0; histIdx = 0;
        for (int i = 0; i < GRAPH_W; i++) { spHistory[i] = 0; pvHistory[i] = 0; }
        changed = true; graphUpd = true;
        Serial.println("=== RESET ===");
      }
    }
    lastRst = reading;
  }

  static bool wasFlashing = false;
  bool isFlashing = (millis() - stepFlashTime < 150);
  if (wasFlashing && !isFlashing) {
    changed = true; // Refresh screen to clear the flash effect
  }
  wasFlashing = isFlashing;

  // ── تحديث الشاشات ─────────────────────
  // 1. عند ضغط الأزرار
  if (changed) {
    updateAllScreens(graphUpd);
    lastScreenRefresh = millis();
  }

  // 2. من الويب أو تحديث دوري (كل 250ms) لرؤية تغيرات الـ PV
  if (millis() - lastScreenRefresh > 250) {
    // نحدث فقط الشاشة النشطة وشاشة الرسم البياني لتخفيف العبء على المعالج
    // activeParam (0=SP, 1=Kp, 2=Ki, 3=Kd)
    // منافذ الشاشات: SP=0, Graph=1, Kp=2, Ki=3, Kd=4
    if (activeParam == 0) drawValueScreen(0, "SETPOINT", val_sp, 1, true, MAX_DEG, true);
    else if (activeParam == 1) drawValueScreen(2, "Kp GAIN", val_kp, 4, false, MAX_KP, true);
    else if (activeParam == 2) drawValueScreen(3, "Ki GAIN", val_ki, 4, false, MAX_KI, true);
    else if (activeParam == 3) drawValueScreen(4, "Kd GAIN", val_kd, 4, false, MAX_KD, true);

    // تحديث الرسم البياني وقيمة PV
    spHistory[histIdx] = val_sp;
    pvHistory[histIdx] = current_degree;
    histIdx = (histIdx + 1) % GRAPH_W;
    drawGraphScreen(1, val_sp, current_degree);

    needScreenUpdate = false;
    needGraphUpdate  = false;
    lastScreenRefresh = millis();
  }

  // ── حلقة التحكم بالـ PID ───────────────
  unsigned long now = millis();
  if (now - lastPidTime >= PID_INTERVAL) {
    float dt = (now - lastPidTime) / 1000.0f;
    lastPidTime = now;

    // حساب الزاوية الحالية من نبضات الإنكودر
    current_degree = ((float)encoderCount / TICKS_PER_REV) * 360.0f;

    // حساب الخطأ (الفرق بين الهدف والزاوية الحالية)
    float error = val_sp - current_degree;

    // ✅ Deadband: توقف تام إذا كنا داخل ±1 درجة (منع الاهتزاز)
    const float DEADBAND = 1.0f;
    if (fabsf(error) < DEADBAND) {
      setMotor(0);
      integral = 0; // إعادة ضبط التكامل عند الوصول
      prevError = error;
      lastPidTime = now;
      delay(2);
      return; // تخطي بقية الـ loop
    }

    // الحساب التناسبي (Proportional)
    float pOut = val_kp * error;

    // الحساب التكاملي (Integral)
    integral += error * dt;
    // منع تراكم الخطأ (Anti-windup)
    integral = constrain(integral, -500.0f, 500.0f);
    float iOut = val_ki * integral;

    // الحساب التفاضلي (Derivative)
    float derivative = (error - prevError) / dt;
    float dOut = val_kd * derivative;

    prevError = error;

    // إجمالي الخرج
    float output = pOut + iOut + dOut;

    // ✅ تطبيق الخرج: setMotor تتكفل بـ MIN_PWM تلقائياً
    int pwmOutput = (int)output;
    setMotor(pwmOutput);

    // طباعة للتشخيص عبر السيريال (كل 500ms)
    static unsigned long lastPrint = 0;
    if (millis() - lastPrint > 500) {
      lastPrint = millis();
      Serial.printf("SP:%.1f PV:%.1f Err:%.1f PWM:%d Ticks:%ld\n",
                    val_sp, current_degree, error, pwmOutput, encoderCount);
    }
  }

  delay(2);
}
