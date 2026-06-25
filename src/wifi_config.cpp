#include "wifi_config.h"
#include <WiFi.h>
#include <Preferences.h>

static constexpr const char* NVS_NS = "kirokb_wifi";
static constexpr const char* NVS_SSID = "ssid";
static constexpr const char* NVS_PASS = "pass";
static constexpr unsigned long RECONNECT_INTERVAL_MS = 30000;

static String s_ssid;
static String s_pass;
static bool s_hasCredentials = false;
static bool s_connecting = false;
static unsigned long s_lastAttemptMs = 0;

static void loadCredentials() {
  Preferences prefs;
  if (prefs.begin(NVS_NS, true)) {
    s_ssid = prefs.getString(NVS_SSID, "");
    s_pass = prefs.getString(NVS_PASS, "");
    s_hasCredentials = s_ssid.length() > 0;
    prefs.end();
  }
}

void wifiConfigBegin() {
  loadCredentials();
  if (s_hasCredentials) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(s_ssid.c_str(), s_pass.c_str());
    s_connecting = true;
    s_lastAttemptMs = millis();
    Serial.printf("[WIFI] Connecting to %s...\n", s_ssid.c_str());
  } else {
    Serial.println("[WIFI] No saved credentials, WiFi disabled.");
  }
}

void wifiConfigLoop() {
  if (!s_hasCredentials) return;

  if (s_connecting && WiFi.status() == WL_CONNECTED) {
    s_connecting = false;
    Serial.printf("[WIFI] Connected! IP: %s\n", WiFi.localIP().toString().c_str());
  }

  // Auto-reconnect if disconnected
  if (!s_connecting && WiFi.status() != WL_CONNECTED) {
    unsigned long now = millis();
    if (now - s_lastAttemptMs > RECONNECT_INTERVAL_MS) {
      s_lastAttemptMs = now;
      WiFi.reconnect();
      s_connecting = true;
      Serial.println("[WIFI] Reconnecting...");
    }
  }
}

bool wifiIsConnected() {
  return WiFi.status() == WL_CONNECTED;
}

bool wifiHasSavedCredentials() {
  return s_hasCredentials;
}

String wifiCurrentSsid() {
  return s_ssid;
}

String wifiIpAddress() {
  if (WiFi.status() == WL_CONNECTED) {
    return WiFi.localIP().toString();
  }
  return "";
}

bool wifiSaveCredentials(const String& ssid, const String& password) {
  Preferences prefs;
  if (!prefs.begin(NVS_NS, false)) return false;
  prefs.putString(NVS_SSID, ssid);
  prefs.putString(NVS_PASS, password);
  prefs.end();

  s_ssid = ssid;
  s_pass = password;
  s_hasCredentials = true;
  Serial.printf("[WIFI] Credentials saved for %s\n", ssid.c_str());
  return true;
}

void wifiForgetCredentials() {
  Preferences prefs;
  if (prefs.begin(NVS_NS, false)) {
    prefs.clear();
    prefs.end();
  }
  s_ssid = "";
  s_pass = "";
  s_hasCredentials = false;
  WiFi.disconnect(true);
  Serial.println("[WIFI] Credentials forgotten, WiFi disabled.");
}
