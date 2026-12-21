#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <WiFiManager.h>
#include <ESP32Ping.h>
#include <LittleFS.h>
#include <TFT_eSPI.h>
#include <time.h>

// Pinos dos botões do LilyGO T-Display-S3
#define BTN_BOOT   0   // Segurar 3s para resetar Wi-Fi
#define BTN_RIGHT  14  // Alternar telas
#define TFT_BL_PIN 38
#define LCD_PWR_EN 15

TFT_eSPI tft = TFT_eSPI();
WebServer server(80);

// Configurações de teste
const char* PING_HOST = "8.8.8.8";
const char* HTTP_URL  = "http://clients3.google.com/generate_204";
const unsigned long SAMPLE_INTERVAL_MS = 60000; // 1 minuto
const int MAX_POINTS = 1440; // 24 horas (1440 minutos)
const char* CSV_FILE = "/history.csv";

struct Sample {
  unsigned long ts;
  int pingMs;
  int httpCode;
  int rssi;
  int health;
};

Sample currentSample = {0, -1, 0, -100, 0};
int pingHistory[120];   // Últimas 120 amostras compactadas para o gráfico
int healthHistory[120];
int histCount = 0;

unsigned long lastSampleTime = 0;
int screenMode = 0; // 0 = Dashboard, 1 = Gráfico
unsigned long bootPressStart = 0;
bool lastRightBtn = HIGH;

int calcHealth(int pingMs, int httpCode, int rssi) {
  int score = 100;
  // Penalidade de Ping
  if (pingMs < 0) score -= 50;
  else if (pingMs > 200) score -= 35;
  else if (pingMs > 100) score -= 20;
  else if (pingMs > 50) score -= 10;

  // Penalidade de HTTP
  if (httpCode < 200 || httpCode >= 400) score -= 35;

  // Penalidade de RSSI
  if (rssi < -85) score -= 20;
  else if (rssi < -75) score -= 10;
  else if (rssi < -65) score -= 5;

  if (score < 0) score = 0;
  if (score > 100) score = 100;
  return score;
}

void appendCSV(const Sample &s) {
  // Verifica tamanho máximo simples (~60KB para ~1440 linhas)
  File fCheck = LittleFS.open(CSV_FILE, "r");
  if (fCheck && fCheck.size() > 75000) {
    fCheck.close();
    LittleFS.remove(CSV_FILE);
    File fNew = LittleFS.open(CSV_FILE, "w");
    if (fNew) {
      fNew.println("timestamp,ping_ms,http_code,rssi_dbm,health_pct");
      fNew.close();
    }
  } else if (fCheck) {
    fCheck.close();
  }

  File f = LittleFS.open(CSV_FILE, "a");
  if (f) {
    f.printf("%lu,%d,%d,%d,%d\n", s.ts, s.pingMs, s.httpCode, s.rssi, s.health);
    f.close();
  }
}

void runChecks() {
  Sample s;
  time_t now;
  time(&now);
  s.ts = (now > 100000) ? (unsigned long)now : millis() / 1000;
  s.rssi = (WiFi.status() == WL_CONNECTED) ? WiFi.RSSI() : -100;

  if (WiFi.status() == WL_CONNECTED) {
    // 1. Ping
    bool pingOk = Ping.ping(PING_HOST, 2);
    s.pingMs = pingOk ? (int)Ping.averageTime() : -1;

    // 2. HTTP
    HTTPClient http;
    http.setTimeout(3500);
    http.begin(HTTP_URL);
    s.httpCode = http.GET();
    http.end();
  } else {
    s.pingMs = -1;
    s.httpCode = 0;
  }

  s.health =
