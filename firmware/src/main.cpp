// Restarts an Intex PureSpa (SB-H20 panel) after it shuts itself off. See README.md.
#include <Arduino.h>
#include <ArduinoOTA.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>

#include "PanelBus.h"
#include "PanelDecoder.h"
#include "PanelProtocol.h"
#include "RestartController.h"
#include "config.h"
#include "page.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Copy include/secrets.example.h to include/secrets.h and fill it in"
#endif

static_assert(sizeof(WEB_PASSWORD) > 8 && sizeof(OTA_PASSWORD) > 8,
              "use passwords of at least 8 characters");

namespace {
constexpr uint32_t SAVED_VERSION = 1;
constexpr int LOG_SIZE = 40;

uint64_t nowMs() { return esp_timer_get_time() / 1000; }

struct SavedBlob {
  uint32_t version;
  Saved saved;
};

struct LogEntry {
  uint64_t ms;
  char text[112];
};
LogEntry events[LOG_SIZE];
int eventCount = 0, eventNext = 0;

Preferences prefs;
bool prefsOk = false;

class DeviceHooks : public Hooks {
 public:
  void press(Button b) override {
    panelbus::press(b == Button::Power ? panel::SCAN_POWER : panel::SCAN_HEATER);
  }
  void release() override { panelbus::release(); }
  bool save(const Saved& s) override {
    if (!prefsOk) return false;
    SavedBlob blob = {SAVED_VERSION, s};
    return prefs.putBytes("state", &blob, sizeof blob) == sizeof blob;
  }
  void log(const char* text) override {
    LogEntry& e = events[eventNext];
    e.ms = nowMs();
    snprintf(e.text, sizeof e.text, "%s", text);
    eventNext = (eventNext + 1) % LOG_SIZE;
    if (eventCount < LOG_SIZE) eventCount++;
    Serial.println(text);
  }
} hooks;

// Guards everything below, plus the event log
SemaphoreHandle_t mutex;
struct Guard {
  Guard() { xSemaphoreTake(mutex, portMAX_DELAY); }
  ~Guard() { xSemaphoreGive(mutex); }
};
PanelDecoder decoder;
RestartController* controller;
bool busOk = false;

WebServer server(80);

Saved loadSaved() {
  SavedBlob blob = {};
  prefsOk = prefs.begin("spa", false);
  if (prefsOk && prefs.getBytesLength("state") == sizeof blob &&
      prefs.getBytes("state", &blob, sizeof blob) == sizeof blob && blob.version == SAVED_VERSION)
    return blob.saved;
  return Saved();  // automatic restart off
}

// Separate from loop(), so a slow web request cannot hold up the panel. The watchdog
// reboots the board if this stops; after a reboot nothing is pressed until a person
// has turned the spa on.
void controlTask(void*) {
  {
    Guard g;
    busOk = panelbus::begin();
    if (!busOk) hooks.log("Could not start reading the panel pins");
  }
  esp_task_wdt_add(nullptr);
  for (;;) {
    {
      Guard g;
      const uint64_t now = nowMs();
      panelbus::Word w;
      while (panelbus::read(w)) decoder.onWord(w.value, w.panelLow, now);
      controller->tick(now, decoder.state(now));
    }
    esp_task_wdt_reset();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

const char* modeName(Mode m) {
  switch (m) {
    case Mode::NoReading: return "No panel reading";
    case Mode::Running: return "Spa on";
    case Mode::ConfirmingOff: return "Spa just went off";
    case Mode::Holding: return "Staying off";
    case Mode::Waiting: return "Waiting to restart";
    case Mode::StartingPower:
    case Mode::Settling:
    case Mode::StartingHeater: return "Restarting";
    case Mode::Locked: return "Locked out";
  }
  return "";
}

const char* resetName() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "power on";
    case ESP_RST_BROWNOUT: return "supply voltage dipped";
    case ESP_RST_SW: return "restart or update";
    case ESP_RST_PANIC: return "firmware crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "watchdog";
    default: return "other";
  }
}

// The custom header stops other websites from sending commands through your browser.
bool allowed() {
  if (!server.authenticate(WEB_USER, WEB_PASSWORD)) {
    server.requestAuthentication(DIGEST_AUTH, "spa");
    return false;
  }
  if (server.uri() != "/" && server.header("X-Spa") != "1") {
    server.send(403, "text/plain", "Use the page");
    return false;
  }
  return true;
}

void sendStatus() {
  if (!allowed()) return;
  String j;
  j.reserve(5000);
  {
    Guard g;
    const uint64_t now = nowMs();
    const PanelState p = decoder.state(now);
    const Saved& s = controller->saved();
    const panelbus::Stats b = panelbus::stats();
    char temp[12] = "null", wait[16] = "null", buf[900];
    if (controller->haveTemp()) snprintf(temp, sizeof temp, "%.1f", double(controller->lastTempC()));
    if (const uint64_t at = controller->restartAt())
      snprintf(wait, sizeof wait, "%lu", at > now ? (unsigned long)((at - now) / 1000) : 0UL);
    auto tf = [](bool v) { return v ? "true" : "false"; };
    snprintf(buf, sizeof buf,
             "{\"mode\":\"%s\",\"detail\":\"%s\",\"restartIn\":%s,\"enabled\":%s,\"verified\":%s,"
             "\"locked\":%s,\"canTest\":%s,\"presses\":%u,\"pressesNeeded\":%u,\"restarts\":%u,"
             "\"maxRestarts\":%u,\"fresh\":%s,\"power\":%s,\"heater\":%s,\"unreadable\":%s,"
             "\"display\":\"%s\",\"temp\":%s,\"uptime\":%lu,\"reset\":\"%s\",\"rssi\":%d,"
             "\"words\":%u,\"bad\":%u,\"dropped\":%u,\"clocks\":%u,\"log\":[",
             modeName(controller->mode()), controller->detail(), wait, tf(s.enabled),
             tf(controller->panelVerified()), tf(s.locked),
             tf(controller->mode() == Mode::Holding && p.fresh && !p.powerOn), s.pressesVerified,
             RestartController::VERIFY_COUNT, s.ageCount, Limits().maxRestartsPerDay, tf(p.fresh),
             tf(p.powerOn), tf(p.heaterActive), tf(p.displayUnreadable), p.display, temp,
             (unsigned long)(now / 1000), resetName(), int(WiFi.RSSI()), b.words, b.badFrames,
             b.dropped, b.clocks);
    j = buf;
    for (int i = 1; i <= eventCount; i++) {
      const LogEntry& e = events[(eventNext - i + LOG_SIZE) % LOG_SIZE];
      snprintf(buf, sizeof buf, "%s[%lu,\"%s\"]", i > 1 ? "," : "",
               (unsigned long)((now - e.ms) / 1000), e.text);
      j += buf;
    }
    j += "]}";
  }
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}

template <typename F>
void onCommand(const char* path, const char* done, F run) {
  server.on(path, HTTP_POST, [done, run]() {
    if (!allowed()) return;
    const char* refused;
    {
      Guard g;
      refused = run();
    }
    server.send(refused ? 409 : 200, "text/plain", refused ? refused : done);
  });
}
}  // namespace

void setup() {
  Serial.begin(115200);
  mutex = xSemaphoreCreateMutex();
  controller = new RestartController(hooks, loadSaved());
  esp_task_wdt_init(10, true);
  xTaskCreatePinnedToCore(controlTask, "spa", 8192, nullptr, 5, nullptr, 1);

  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  // The spare current on the spa's 5V supply is unknown, so keep Wi-Fi peaks low.
  WiFi.setTxPower(WIFI_POWER_11dBm);

  ArduinoOTA.setHostname(HOSTNAME);
  ArduinoOTA.setPassword(OTA_PASSWORD);

  const char* headers[] = {"X-Spa"};
  server.collectHeaders(headers, 1);
  server.on("/", HTTP_GET, []() {
    if (allowed()) server.send_P(200, "text/html", PAGE);
  });
  server.on("/api/status", HTTP_GET, sendStatus);
  onCommand("/api/enable", "Automatic restart is on", []() { return controller->setEnabled(true); });
  onCommand("/api/disable", "Automatic restart is off", []() { return controller->setEnabled(false); });
  onCommand("/api/clear", "Lockout cleared", []() { return controller->clearLockout(); });
  onCommand("/api/test", "Test started", []() { return controller->startTest(nowMs()); });
  server.begin();
}

void loop() {
  static bool otaStarted = false;
  if (!otaStarted && WiFi.status() == WL_CONNECTED) {
    ArduinoOTA.begin();
    otaStarted = true;
    Serial.printf("Open http://%s.local or http://%s\n", HOSTNAME, WiFi.localIP().toString().c_str());
  }
  if (otaStarted) ArduinoOTA.handle();
  server.handleClient();
  delay(5);
}
