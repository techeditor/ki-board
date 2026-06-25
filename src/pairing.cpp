/**
 * pairing.cpp - Application-level pairing with 6-digit code + NVS token
 *
 * Flow:
 * 1. User holds Left+Right 3s → enters PAIRING mode, 6-digit code shown on screen
 * 2. Companion sends {"type":"pair_request","code":"123456"}
 * 3. If code matches → generate random token, store in NVS, reply pair_ack
 * 4. Subsequent connections: Companion sends {"type":"auth","token":"..."}
 *    Board checks against stored token.
 */

#include "pairing.h"
#include "ble_gatt_comm.h"
#include <Preferences.h>
#include <ArduinoJson.h>
#include <cstring>

static constexpr const char* NVS_NS = "kirokb_pair";
static constexpr const char* NVS_TOKEN = "token";
static constexpr unsigned long PAIRING_TIMEOUT_MS = 60000;  // 60s window

static PairingPhase s_phase = PAIRING_UNPAIRED;
static char s_code[8] = "";
static char s_token[33] = "";  // 32 hex chars + null
static unsigned long s_pairingStartMs = 0;
static bool s_authenticated = false;

static void generateCode() {
  // 6-digit random code
  uint32_t r = esp_random();
  snprintf(s_code, sizeof(s_code), "%06lu", (unsigned long)(r % 1000000));
}

static void generateToken() {
  // 32-char hex token
  for (int i = 0; i < 32; i += 8) {
    uint32_t r = esp_random();
    snprintf(s_token + i, 9, "%08lx", (unsigned long)r);
  }
  s_token[32] = '\0';
}

static void loadToken() {
  Preferences prefs;
  if (prefs.begin(NVS_NS, true)) {
    String t = prefs.getString(NVS_TOKEN, "");
    if (t.length() == 32) {
      strncpy(s_token, t.c_str(), sizeof(s_token));
      s_phase = PAIRING_PAIRED;
    }
    prefs.end();
  }
}

static void saveToken() {
  Preferences prefs;
  if (prefs.begin(NVS_NS, false)) {
    prefs.putString(NVS_TOKEN, s_token);
    prefs.end();
  }
}

static void clearToken() {
  Preferences prefs;
  if (prefs.begin(NVS_NS, false)) {
    prefs.clear();
    prefs.end();
  }
  s_token[0] = '\0';
  s_phase = PAIRING_UNPAIRED;
  s_authenticated = false;
}

void pairingBegin() {
  loadToken();
  if (s_phase == PAIRING_PAIRED) {
    Serial.printf("[PAIR] Paired (token loaded from NVS)\n");
  } else {
    Serial.println("[PAIR] Unpaired, waiting for pairing gesture");
  }
}

void pairingEnterMode() {
  generateCode();
  s_phase = PAIRING_PAIRING;
  s_pairingStartMs = millis();
  s_authenticated = false;
  Serial.printf("[PAIR] Pairing mode entered, code: %s (60s timeout)\n", s_code);
}

void pairingConfirm() {
  // No-op in current flow — confirmation is code-based from Companion
  // But can be used for future "press middle to confirm" flow
  Serial.println("[PAIR] Confirm pressed (waiting for Companion code)");
}

void pairingCancel() {
  s_phase = (s_token[0] != '\0') ? PAIRING_PAIRED : PAIRING_UNPAIRED;
  Serial.println("[PAIR] Pairing cancelled");
}

bool pairingPoll(unsigned long now) {
  if (s_phase != PAIRING_PAIRING) return false;

  if (now - s_pairingStartMs > PAIRING_TIMEOUT_MS) {
    s_phase = (s_token[0] != '\0') ? PAIRING_PAIRED : PAIRING_UNPAIRED;
    Serial.println("[PAIR] Pairing timeout");
    return true;  // phase changed
  }
  return false;
}

PairLineAction pairingHandleLine(const JsonDocument& doc) {
  const char* type = doc["type"] | "";

  // pair_request: {"type":"pair_request","code":"123456"}
  if (strcmp(type, "pair_request") == 0) {
    if (s_phase != PAIRING_PAIRING) {
      sendToCompanion("{\"type\":\"pair_ack\",\"ok\":false,\"reason\":\"not in pairing mode\"}");
      return PAIR_LINE_CONSUMED;
    }
    const char* code = doc["code"] | "";
    if (strcmp(code, s_code) == 0) {
      // Code matches — generate and store token
      generateToken();
      saveToken();
      s_phase = PAIRING_PAIRED;
      s_authenticated = true;
      char resp[128];
      snprintf(resp, sizeof(resp),
        "{\"type\":\"pair_ack\",\"ok\":true,\"token\":\"%s\"}", s_token);
      sendToCompanion(resp);
      Serial.println("[PAIR] Pairing successful!");
    } else {
      sendToCompanion("{\"type\":\"pair_ack\",\"ok\":false,\"reason\":\"code mismatch\"}");
      Serial.println("[PAIR] Code mismatch");
    }
    return PAIR_LINE_CONSUMED;
  }

  // auth: {"type":"auth","token":"..."}
  if (strcmp(type, "auth") == 0) {
    const char* token = doc["token"] | "";
    if (s_phase == PAIRING_PAIRED && strcmp(token, s_token) == 0) {
      s_authenticated = true;
      sendToCompanion("{\"type\":\"auth_ack\",\"ok\":true}");
      Serial.println("[PAIR] Auth successful");
    } else {
      s_authenticated = false;
      sendToCompanion("{\"type\":\"auth_ack\",\"ok\":false}");
      Serial.println("[PAIR] Auth failed");
    }
    return PAIR_LINE_CONSUMED;
  }

  // unpair: {"type":"unpair"}
  if (strcmp(type, "unpair") == 0) {
    clearToken();
    sendToCompanion("{\"type\":\"unpair_ack\",\"ok\":true}");
    Serial.println("[PAIR] Unpaired");
    return PAIR_LINE_CONSUMED;
  }

  return PAIR_LINE_FORWARD;
}

void pairingOnDisconnect() {
  s_authenticated = false;
  if (s_phase == PAIRING_PAIRING) {
    pairingCancel();
  }
}

PairingPhase pairingPhase() {
  return s_phase;
}

const char* pairingCodeStr() {
  return s_code;
}
