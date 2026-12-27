#include <WiFi.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <time.h>
#include <math.h>

// --- Nuove funzionalità ---
#include <ESPmDNS.h>      // mDNS: esp-deskdeck.local
#include <ArduinoOTA.h>   // OTA updates via WiFi

const char* ssid_casa = "YOUR-WIFI-SSID";
const char* pass_casa = "YOUR-WIFI-PASSW";
const char* ap_ssid   = "ESP32-Meteo-Config";
const char* ap_pass   = "12345678";

WebServer server(80);

String cittaNome  = "Roma";
String lat        = "41.89";
String lon        = "12.49";

float  temperatura = NAN;
int    weathercode = -1;
float  windspeed_kmh = NAN;
int    humidity = -1;
float  visibility_km = NAN;
String lastTimeISO = "";

unsigned long ultimoAggiornamento = 0;
const unsigned long intervalloMeteo = 600000; // 10 minuti

#define OLED_SDA 8
#define OLED_SCL 9
Adafruit_SSD1306 display(128, 32, &Wire, -1);

enum Modalita { METEO, ORA };
Modalita modalitaAttuale = METEO;

#define NUM_TASTI   4
#define DEBOUNCE_MS 50
const int PIN_TASTI[NUM_TASTI] = {0, 1, 2, 3};

String azioniTasti[NUM_TASTI] = {
  "display_toggle",
  "media_play",
  "media_next",
  "media_prev"
};
String urlTasti[NUM_TASTI] = {"", "", "", ""};

// Eventi tasti (ISR -> loop)
volatile unsigned long inizioPressione[NUM_TASTI] = {};
volatile unsigned long durataPressione[NUM_TASTI]  = {};
volatile bool          eventoRilascio[NUM_TASTI]   = {};
volatile bool          tastoPremenuto[NUM_TASTI]   = {};

// Pulse per UI web
bool lastPressedPulse[NUM_TASTI] = {false,false,false,false};

// Protocollo eventi verso PC
uint32_t eventCounter = 0;

struct BtnEvent {
  uint32_t id;
  uint8_t idx;
  String action;
  String url;
  uint32_t ms;
  uint32_t ts;
};

const int EVENT_Q_MAX = 12;
BtnEvent eventQ[EVENT_Q_MAX];
volatile int qHead = 0;
volatile int qTail = 0;

void queueEvent(uint32_t id, int idx, const String& action, const String& url, unsigned long ms) {
  int nextTail = (qTail + 1) % EVENT_Q_MAX;
  if (nextTail == qHead) qHead = (qHead + 1) % EVENT_Q_MAX; // drop oldest
  eventQ[qTail] = BtnEvent{ id, (uint8_t)idx, action, url, (uint32_t)ms, (uint32_t)millis() };
  qTail = nextTail;
}

// ISR
void IRAM_ATTR isr0(){ if(digitalRead(0)==LOW){inizioPressione[0]=millis();tastoPremenuto[0]=true;}else{durataPressione[0]=millis()-inizioPressione[0];tastoPremenuto[0]=false;eventoRilascio[0]=true;}}
void IRAM_ATTR isr1(){ if(digitalRead(1)==LOW){inizioPressione[1]=millis();tastoPremenuto[1]=true;}else{durataPressione[1]=millis()-inizioPressione[1];tastoPremenuto[1]=false;eventoRilascio[1]=true;}}
void IRAM_ATTR isr2(){ if(digitalRead(2)==LOW){inizioPressione[2]=millis();tastoPremenuto[2]=true;}else{durataPressione[2]=millis()-inizioPressione[2];tastoPremenuto[2]=false;eventoRilascio[2]=true;}}
void IRAM_ATTR isr3(){ if(digitalRead(3)==LOW){inizioPressione[3]=millis();tastoPremenuto[3]=true;}else{durataPressione[3]=millis()-inizioPressione[3];tastoPremenuto[3]=false;eventoRilascio[3]=true;}}

String vistaToString() { return (modalitaAttuale == METEO) ? "METEO" : "ORA"; }

void mostraMessaggio(const String& r1, const String& r2 = "", int s2 = 1) {
  display.clearDisplay();
  display.setTextSize(1); display.setCursor(0,0); display.println(r1);
  display.drawLine(0,10,128,10,SSD1306_WHITE);
  display.setTextSize(s2); display.setCursor(0,15); display.println(r2);
  display.display();
}

void mostraMeteo() {
  display.clearDisplay();
  display.setTextSize(1); display.setCursor(0,0);
  display.println(cittaNome);
  display.drawLine(0,10,128,10,SSD1306_WHITE);
  display.setTextSize(2); display.setCursor(0,15);
  if (isnan(temperatura)) display.println("--.- C");
  else { display.print(String(temperatura,1)); display.println(" C"); }
  display.display();
}

void mostraOra() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) {
    display.clearDisplay(); display.setTextSize(1);
    display.setCursor(0,0); display.println("Ora N/D");
    display.display(); return;
  }
  char bufOra[9], bufData[12];
  strftime(bufOra,  sizeof(bufOra),  "%H:%M:%S", &timeinfo);
  strftime(bufData, sizeof(bufData), "%d/%m/%Y", &timeinfo);
  display.clearDisplay();
  display.setTextSize(1); display.setCursor(0,0); display.println(bufData);
  display.drawLine(0,10,128,10,SSD1306_WHITE);
  display.setTextSize(2); display.setCursor(0,15); display.println(bufOra);
  display.display();
}

void aggiornaDisplay() { (modalitaAttuale == METEO) ? mostraMeteo() : mostraOra(); }

bool trovaCoordinate(const String& citta) {
  mostraMessaggio("Ricerca...", citta);
  WiFiClient client;
  HTTPClient http;
  String url = "http://geocoding-api.open-meteo.com/v1/search?name=" + citta + "&count=1&language=it";
  url.replace(" ", "+");
  http.begin(client, url);
  http.setTimeout(15000);

  bool trovato = false;
  int code = http.GET();
  if (code == HTTP_CODE_OK) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, http.getString());
    if (!err && doc["results"].is<JsonArray>() && doc["results"].size() > 0) {
      lat       = doc["results"][0]["latitude"].as<String>();
      lon       = doc["results"][0]["longitude"].as<String>();
      cittaNome = doc["results"][0]["name"].as<String>();
      trovato   = true;
    }
  }
  http.end();
  return trovato;
}

int nearestHourlyIndex(JsonArray times, const String& targetISO) {
  struct tm tmt = {};
  if (!strptime(targetISO.c_str(), "%Y-%m-%dT%H:%M", &tmt)) strptime(targetISO.c_str(), "%Y-%m-%dT%H:%M:%S", &tmt);
  time_t target = mktime(&tmt);
  if (target == (time_t)-1) return -1;

  int bestIdx = -1;
  long bestDiff = LONG_MAX;
  for (int i = 0; i < (int)times.size(); i++) {
    const char* s = times[i];
    if (!s) continue;
    struct tm tmh = {};
    if (!strptime(s, "%Y-%m-%dT%H:%M", &tmh)) strptime(s, "%Y-%m-%dT%H:%M:%S", &tmh);
    time_t ti = mktime(&tmh);
    if (ti == (time_t)-1) continue;
    long diff = labs((long)difftime(ti, target));
    if (diff < bestDiff) { bestDiff = diff; bestIdx = i; }
  }
  return bestIdx;
}

void prendiMeteo() {
  if (WiFi.status() != WL_CONNECTED) return;
  mostraMessaggio("Aggiorno...", cittaNome);

  WiFiClient client;
  HTTPClient http;
  String url = "http://api.open-meteo.com/v1/forecast?latitude=" + lat +
               "&longitude=" + lon +
               "&current_weather=true&hourly=relativehumidity_2m,visibility&timezone=auto";
  http.begin(client, url);
  http.setTimeout(15000);

  int code = http.GET();
  if (code == HTTP_CODE_OK) {
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, http.getString());
    if (!err && doc["current_weather"].is<JsonObject>()) {
      temperatura = doc["current_weather"]["temperature"] | NAN;
      weathercode = doc["current_weather"]["weathercode"] | -1;
      windspeed_kmh = doc["current_weather"]["windspeed"] | NAN;
      lastTimeISO = doc["current_weather"]["time"].as<String>();

      humidity = -1;
      visibility_km = NAN;

      if (doc["hourly"].is<JsonObject>() && doc["hourly"]["time"].is<JsonArray>()) {
        JsonArray times = doc["hourly"]["time"].as<JsonArray>();
        int idx = nearestHourlyIndex(times, lastTimeISO);
        if (idx >= 0) {
          if (doc["hourly"]["relativehumidity_2m"].is<JsonArray>()) humidity = doc["hourly"]["relativehumidity_2m"][idx] | -1;
          if (doc["hourly"]["visibility"].is<JsonArray>()) {
            float vis_m = doc["hourly"]["visibility"][idx] | NAN;
            if (!isnan(vis_m)) visibility_km = vis_m / 1000.0f;
          }
        }
      }

      if (modalitaAttuale == METEO) mostraMeteo();
    } else mostraMessaggio("JSON Err", "");
  } else mostraMessaggio("Errore Rete", String(code));
  http.end();
}

void inviaEventoTastoSerial(uint32_t id, int idx, const String& action, const String& url, unsigned long ms) {
  JsonDocument d;
  d["type"] = "btn";
  d["id"] = id;
  d["idx"] = idx;
  d["action"] = action;
  d["url"] = url;
  d["ms"] = ms;
  d["ts"] = millis();
  String out;
  serializeJson(d, out);
  Serial.println(out);
}

void eseguiAzione(int idx, unsigned long durataMs) {
  String az = azioniTasti[idx];

  if (az == "display_toggle") {
    modalitaAttuale = (modalitaAttuale == METEO) ? ORA : METEO;
    aggiornaDisplay();
    return;
  }

  uint32_t id = ++eventCounter;
  String u = (az == "open_site") ? urlTasti[idx] : "";

  inviaEventoTastoSerial(id, idx, az, u, durataMs);
  queueEvent(id, idx, az, u, durataMs);
}

void gestisciTasti() {
  for (int i = 0; i < NUM_TASTI; i++) {
    if (eventoRilascio[i]) {
      eventoRilascio[i] = false;
      if (durataPressione[i] >= DEBOUNCE_MS) {
        lastPressedPulse[i] = true;
        eseguiAzione(i, durataPressione[i]);
      }
    }
  }
}

void handleApiMeteo() {
  JsonDocument doc;
  doc["citta"] = cittaNome;
  doc["lat"] = lat;
  doc["lon"] = lon;

  if (isnan(temperatura)) doc["temp"] = nullptr; else doc["temp"] = temperatura;
  doc["weathercode"] = weathercode;

  if (isnan(windspeed_kmh)) doc["windspeed_kmh"] = nullptr; else doc["windspeed_kmh"] = windspeed_kmh;
  if (humidity < 0) doc["humidity"] = nullptr; else doc["humidity"] = humidity;
  if (isnan(visibility_km)) doc["visibility_km"] = nullptr; else doc["visibility_km"] = visibility_km;

  doc["time"] = lastTimeISO;
  doc["vista_display"] = vistaToString();

  String json;
  serializeJson(doc, json);
  server.send(200, "application/json", json);
}

void handleApiView() {
  JsonDocument doc;
  doc["vista_display"] = vistaToString();
  doc["time"] = lastTimeISO;
  String json;
  serializeJson(doc, json);
  server.send(200, "application/json", json);
}

const char* ACTIONS_LIST = R"raw(
display_toggle
media_play
media_next
media_prev
media_vol_up
media_vol_down
media_mute
ctrl_c
ctrl_v
ctrl_z
win_d
screenshot
open_site
)raw";

void handleApiTasti() {
  JsonDocument doc;
  doc["actions_help"] = ACTIONS_LIST;
  for (int i = 0; i < NUM_TASTI; i++) {
    doc["az" + String(i)] = azioniTasti[i];
    doc["url" + String(i)] = urlTasti[i];
    doc["pulse" + String(i)] = lastPressedPulse[i];
    lastPressedPulse[i] = false;
  }
  String json; serializeJson(doc, json);
  server.send(200, "application/json", json);
}

void handleApiEvents() {
  uint32_t after = 0;
  if (server.hasArg("after")) after = (uint32_t) server.arg("after").toInt();

  JsonDocument doc;
  JsonArray arr = doc["events"].to<JsonArray>();

  int i = qHead;
  while (i != qTail) {
    BtnEvent &e = eventQ[i];
    if (e.id > after) {
      JsonObject o = arr.add<JsonObject>();
      o["id"] = e.id;
      o["idx"] = e.idx;
      o["action"] = e.action;
      o["url"] = e.url;
      o["ms"] = e.ms;
      o["ts"] = e.ts;
    }
    i = (i + 1) % EVENT_Q_MAX;
  }

  doc["now"] = (uint32_t)millis();
  String json;
  serializeJson(doc, json);
  server.send(200, "application/json", json);
}

void handleSetCity() {
  if (!server.hasArg("city")) { server.send(400, "text/plain", "Manca city"); return; }
  String c = server.arg("city");
  server.send(200, "text/plain", "OK");
  if (trovaCoordinate(c)) prendiMeteo();
  ultimoAggiornamento = millis();
}

void handleSetButton() {
  if (!(server.hasArg("idx") && server.hasArg("az"))) { server.send(400, "text/plain", "Errore"); return; }
  int idx = server.arg("idx").toInt();
  if (idx < 0 || idx >= NUM_TASTI) { server.send(400, "text/plain", "idx invalido"); return; }
  azioniTasti[idx] = server.arg("az");
  if (server.hasArg("url")) urlTasti[idx] = server.arg("url"); else urlTasti[idx] = "";
  server.send(200, "text/plain", "OK");
}

#include "deskdeck_ui.h"

void handleWebUI() {
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Cache-Control", "no-cache");
  server.send_P(200, "text/html; charset=utf-8",
                reinterpret_cast<const char*>(DESKDECK_UI), sizeof(DESKDECK_UI));
}

void setup() {
  Serial.begin(115200);

  for (int i = 0; i < NUM_TASTI; i++) pinMode(PIN_TASTI[i], INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(0), isr0, CHANGE);
  attachInterrupt(digitalPinToInterrupt(1), isr1, CHANGE);
  attachInterrupt(digitalPinToInterrupt(2), isr2, CHANGE);
  attachInterrupt(digitalPinToInterrupt(3), isr3, CHANGE);

  Wire.begin(OLED_SDA, OLED_SCL);
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) { for(;;){} }
  display.setTextColor(SSD1306_WHITE);
  mostraMessaggio("Avvio...", "Connessione...");

  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);

  IPAddress dns(8,8,8,8);
  WiFi.config(INADDR_NONE, INADDR_NONE, INADDR_NONE, dns);

  WiFi.begin(ssid_casa, pass_casa);
  WiFi.softAP(ap_ssid, ap_pass);

  int count = 0;
  while (WiFi.status() != WL_CONNECTED && count < 20) { delay(500); count++; }

  if (WiFi.status() == WL_CONNECTED) {
    mostraMessaggio("WiFi OK!", WiFi.localIP().toString());
    delay(1200);
    configTime(3600, 3600, "pool.ntp.org");

    // --- mDNS ---
    if (MDNS.begin("esp-deskdeck")) {
      Serial.println("[mDNS] esp-deskdeck.local avviato");
      MDNS.addService("http", "tcp", 80);
    }

    // --- OTA ---
    ArduinoOTA.setHostname("esp-deskdeck");
    ArduinoOTA.onStart([]() {
      String type = (ArduinoOTA.getCommand() == U_FLASH) ? "sketch" : "filesystem";
      Serial.println("[OTA] Inizio aggiornamento " + type);
    });
    ArduinoOTA.onEnd([]() { Serial.println("[OTA] Fine!"); });
    ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
      Serial.printf("[OTA] Progresso: %u%%\r", (progress * 100) / total);
    });
    ArduinoOTA.onError([](ota_error_t error) {
      Serial.printf("[OTA] Errore %d\n", error);
    });
    ArduinoOTA.begin();
    Serial.println("[OTA] Pronto per aggiornamenti via WiFi");

    prendiMeteo();
  } else {
    mostraMessaggio("WiFi OFF", "AP: 192.168.4.1");
  }

  server.on("/", handleWebUI);
  server.on("/tasti", handleWebUI);

  server.on("/api/meteo", handleApiMeteo);
  server.on("/api/view", handleApiView);
  server.on("/api/tasti", handleApiTasti);
  server.on("/api/events", handleApiEvents);

  server.on("/set", handleSetCity);
  server.on("/setbutton", handleSetButton);

  server.begin();
  ultimoAggiornamento = millis();
}

void loop() {
  gestisciTasti();
  server.handleClient();
  ArduinoOTA.handle();       // OTA updates

  static unsigned long ultimoTickOra = 0;
  if (modalitaAttuale == ORA && millis() - ultimoTickOra >= 1000) {
    ultimoTickOra = millis();
    mostraOra();
  }

  if (millis() - ultimoAggiornamento >= intervalloMeteo) {
    ultimoAggiornamento = millis();
    if (WiFi.status() == WL_CONNECTED) prendiMeteo();
    else WiFi.reconnect();
  }
}
