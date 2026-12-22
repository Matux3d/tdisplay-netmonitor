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
#define BTN_BOOT   0   // Clique rápido: brilho | Segurar 3s: resetar Wi-Fi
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

// Controle de brilho (PWM no pino 38)
const int brightnessLevels[] = {255, 128, 50, 12}; // 100%, 50%, 20%, 5%
int brightnessIdx = 0;
bool lastBootBtn = HIGH;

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

  s.health = calcHealth(s.pingMs, s.httpCode, s.rssi);
  currentSample = s;

  // Atualiza buffer do gráfico na tela
  if (histCount < 120) {
    pingHistory[histCount] = s.pingMs;
    healthHistory[histCount] = s.health;
    histCount++;
  } else {
    for (int i = 1; i < 120; i++) {
      pingHistory[i - 1] = pingHistory[i];
      healthHistory[i - 1] = healthHistory[i];
    }
    pingHistory[119] = s.pingMs;
    healthHistory[119] = s.health;
  }

  appendCSV(s);
}

void drawDashboard() {
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(TL_DATUM);

  // Cabeçalho (0 a 30 px)
  tft.fillRect(0, 0, 320, 30, TFT_NAVY);
  tft.setTextColor(TFT_WHITE, TFT_NAVY);
  tft.drawString("NET MONITOR S3", 10, 7, 2);
  tft.setTextDatum(TR_DATUM);
  String ipStr = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP().toString() : "OFFLINE";
  tft.drawString(ipStr, 310, 7, 2);

  // Divisória vertical sutil para separar Saúde das Métricas
  tft.drawLine(158, 38, 158, 160, TFT_DARKGREY);

  // Lado Esquerdo: Saúde da Conexão (bem centralizado na vertical)
  uint16_t hColor = (currentSample.health >= 80) ? TFT_GREEN :
                    (currentSample.health >= 50) ? TFT_YELLOW : TFT_RED;
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  tft.drawString("SAUDE", 12, 46, 4);

  tft.setTextColor(hColor, TFT_BLACK);
  String hStr = String(currentSample.health);
  int w = tft.drawString(hStr, 10, 86, 6);
  tft.drawString("%", 12 + w, 100, 4);

  // Lado Direito: Métricas com fonte 4 e bem espaçadas até o rodapé
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  String pingTxt = (currentSample.pingMs >= 0) ? String(currentSample.pingMs) + " ms" : "FALHA";
  tft.drawString("PING: " + pingTxt, 170, 44, 4);

  tft.setTextColor((currentSample.httpCode >= 200 && currentSample.httpCode < 400) ? TFT_GREEN : TFT_RED, TFT_BLACK);
  tft.drawString("HTTP: " + String(currentSample.httpCode), 170, 86, 4);

  tft.setTextColor(TFT_ORANGE, TFT_BLACK);
  tft.drawString("RSSI: " + String(currentSample.rssi), 170, 128, 4);
  tft.drawString("dBm", 282, 134, 2);
}

void drawGraph() {
  tft.fillScreen(TFT_BLACK);
  tft.fillRect(0, 0, 320, 24, TFT_NAVY);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_NAVY);
  tft.drawString("HISTORICO DE SAUDE (%) / PING", 8, 4, 2);

  int gx = 20, gy = 34, gw = 288, gh = 110;
  tft.drawRect(gx, gy, gw, gh, TFT_DARKGREY);

  if (histCount < 2) {
    tft.setTextColor(TFT_YELLOW, TFT_BLACK);
    tft.drawString("Coletando amostras...", 90, 80, 2);
    return;
  }

  for (int i = 1; i < histCount; i++) {
    int x0 = gx + (i - 1) * gw / 119;
    int x1 = gx + i * gw / 119;

    int y0h = gy + gh - (healthHistory[i - 1] * gh / 100);
    int y1h = gy + gh - (healthHistory[i] * gh / 100);
    tft.drawLine(x0, y0h, x1, y1h, TFT_GREEN);

    int p0 = (pingHistory[i - 1] < 0) ? 300 : min(pingHistory[i - 1], 300);
    int p1 = (pingHistory[i] < 0) ? 300 : min(pingHistory[i], 300);
    int y0p = gy + gh - (p0 * gh / 300);
    int y1p = gy + gh - (p1 * gh / 300);
    tft.drawLine(x0, y0p, x1, y1p, TFT_CYAN);
  }

  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  tft.drawString("Verde: Saude%", 20, 148, 2);
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.drawString("Azul: Ping (0-300ms)", 160, 148, 2);
}

void updateScreen() {
  if (screenMode == 0) drawDashboard();
  else drawGraph();
}

void handleRoot() {
  String html = "<!DOCTYPE html><html lang='pt-br'><head><meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width,initial-scale=1'>";
  html += "<title>NetMonitor T-Display S3</title>";
  html += "<style>body{font-family:sans-serif;background:#111;color:#eee;text-align:center;padding:20px;}";
  html += ".card{background:#1e1e1e;padding:20px;border-radius:12px;max-width:400px;margin:auto;}";
  html += "a.btn{display:block;margin:12px 0;padding:12px;background:#0a84ff;color:#fff;text-decoration:none;border-radius:8px;font-weight:bold;}";
  html += "a.red{background:#d93025;}</style></head><body><div class='card'>";
  html += "<h2>NetMonitor T-Display S3</h2>";
  html += "<p><b>Saude:</b> " + String(currentSample.health) + "%</p>";
  html += "<p><b>Ping:</b> " + String(currentSample.pingMs) + " ms</p>";
  html += "<p><b>HTTP:</b> " + String(currentSample.httpCode) + "</p>";
  html += "<p><b>RSSI:</b> " + String(currentSample.rssi) + " dBm</p>";
  html += "<a class='btn' href='/download'>Baixar Historico CSV</a>";
  html += "<a class='btn red' href='/clear'>Limpar Historico</a>";
  html += "<a class='btn red' href='/resetwifi'>Reconfigurar Wi-Fi</a>";
  html += "</div></body></html>";
  server.send(200, "text/html", html);
}

void handleDownload() {
  File f = LittleFS.open(CSV_FILE, "r");
  if (!f) {
    server.send(404, "text/plain", "Sem dados gravados.");
    return;
  }
  server.sendHeader("Content-Disposition", "attachment; filename=netmonitor_24h.csv");
  server.streamFile(f, "text/csv");
  f.close();
}

void handleClear() {
  LittleFS.remove(CSV_FILE);
  File f = LittleFS.open(CSV_FILE, "w");
  if (f) {
    f.println("timestamp,ping_ms,http_code,rssi_dbm,health_pct");
    f.close();
  }
  histCount = 0;
  server.send(200, "text/plain", "Historico limpo!");
}

void handleResetWifi() {
  server.send(200, "text/plain", "Reiniciando em modo de configuracao Wi-Fi...");
  delay(1000);
  WiFiManager wm;
  wm.resetSettings();
  ESP.restart();
}

void setup() {
  Serial.begin(115200);
  pinMode(BTN_BOOT, INPUT_PULLUP);
  pinMode(BTN_RIGHT, INPUT_PULLUP);
  pinMode(LCD_PWR_EN, OUTPUT);
  digitalWrite(LCD_PWR_EN, HIGH);

  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);
  ledcSetup(0, 5000, 8);
  ledcAttachPin(TFT_BL_PIN, 0);
  ledcWrite(0, brightnessLevels[brightnessIdx]);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Iniciando NetMonitor...", 20, 60, 4);
  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.drawString("Wi-Fi Config: NetMonitor-Setup", 20, 100, 2);

  if (!LittleFS.begin(true)) {
    Serial.println("Erro no LittleFS");
  }
  if (!LittleFS.exists(CSV_FILE)) {
    File f = LittleFS.open(CSV_FILE, "w");
    if (f) {
      f.println("timestamp,ping_ms,http_code,rssi_dbm,health_pct");
      f.close();
    }
  }

  WiFiManager wm;
  wm.setConfigPortalTimeout(180);
  if (!wm.autoConnect("NetMonitor-Setup", "monitor123")) {
    ESP.restart();
  }

  configTime(-3 * 3600, 0, "pool.ntp.org", "a.st1.ntp.br");

  server.on("/", handleRoot);
  server.on("/download", handleDownload);
  server.on("/clear", handleClear);
  server.on("/resetwifi", handleResetWifi);
  server.begin();

  runChecks();
  updateScreen();
  lastSampleTime = millis();
}

void loop() {
  server.handleClient();

  // Botão direito alterna telas
  bool rightState = digitalRead(BTN_RIGHT);
  if (rightState == LOW && lastRightBtn == HIGH) {
    screenMode = !screenMode;
    updateScreen();
    delay(200);
  }
  lastRightBtn = rightState;

  // Botão BOOT: clique rápido muda brilho | segurar 3s reseta Wi-Fi
  bool bootState = digitalRead(BTN_BOOT);
  if (bootState == LOW) {
    if (bootPressStart == 0) {
      bootPressStart = millis();
    } else if (millis() - bootPressStart > 3000) {
      WiFiManager wm;
      wm.resetSettings();
      ESP.restart();
    }
  } else if (lastBootBtn == LOW) {
    // Soltou antes de 3s -> clique rápido muda o brilho
    if (bootPressStart > 0 && (millis() - bootPressStart < 3000)) {
      brightnessIdx = (brightnessIdx + 1) % 4;
      ledcWrite(0, brightnessLevels[brightnessIdx]);
      delay(150);
    }
    bootPressStart = 0;
  }
  lastBootBtn = bootState;

  if (millis() - lastSampleTime >= SAMPLE_INTERVAL_MS) {
    lastSampleTime = millis();
    runChecks();
    updateScreen();
  }
}
