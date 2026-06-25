/**
 * pairing.cpp - Application-level pairing with trust model
 *
 * Trust model:
 * - USB CDC: physically trusted, no pairing/auth required.
 *   pair_request over USB immediately issues a token (just-works).
 * - BLE GATT: requires authorization. Pairing window + 6-digit code +
 *   on-device confirm (middle key) needed to issue a token.
 *
 * Flow (BLE):
 * 1. User holds Left+Right 3s → enters PAIRING mode, 6-digit code on screen.
 * 2. Companion connects BLE and sends {"type":"pair_request","client":"..."}
 * 3. Board replies {"type":"pair_code","code":"123456","board_id":"...","name":"Kiro KB"}
 * 4. User presses middle key to confirm → token generated, stored in NVS.
 *    Board sends {"type":"pair_ok","token":"...","board_id":"..."}
 * 5. Subsequent connections: Companion sends {"type":"auth","token":"..."}
 *    Board checks against stored token → "auth_ok" or "auth_required".
 *
 * Flow (USB):
 * 1. Companion sends {"type":"pair_request"} over USB CDC.
 * 2. Board immediately generates token, stores in NVS, replies pair_ok.
 *    No code, no on-device confirm needed.
 */

#include "pairing.h"
#include "ble_gatt_comm.h"
#include <Preferences.h>
#include <ArduinoJson.h>
#include <esp_random.h>
#include <cstring>

static constexpr const char* PAIR_NAMESPACE = "kiropair";
static constexpr const char* PAIR_TOKEN_KEY = "token";
static constexpr unsigned long PAIRING_WINDOW_MS = 30000;  // 30s window

static PairingPhase s_phase = PAIRING_UNPAIRED;
static bool s_auth[2] = {false, false};       // [USB], [BLE]
static char s_code[7] = "";                    // 6-digit code while Pairing
static char s_token[33] = "";                  // 32 hex chars + null
static char s_pendingToken[33] = "";           // token for the active window
static unsigned long s_windowDeadlineMs = 0;
static Print* s_pairOutput = nullptr;          // transport that requested pairing
static PairTransport s_pairTransport = PAIR_TRANSPORT_BLE;

// companionIsOnline() and companionHeartbeatUsb() live in ble_gatt_comm.cpp
// companionMarkSeen() bridges pairing into that heartbeat system.

// ---- helpers ---------------------------------------------------------------

static void loadToken() {
  Preferences prefs;
  s_token[0] = '\0';
  if (prefs.begin(PAIR_NAMESPACE, true)) {
    String stored = prefs.getString(PAIR_TOKEN_KEY, "");
    prefs.end();
    if (stored.length() == 32) {
      strncpy(s_token, stored.c_str(), sizeof(s_token) - 1);
      s_token[sizeof(s_token) - 1] = '\0';
    }
  }
}

static bool persistToken(const char* token) {
  Preferences prefs;
  bool ok = false;
  if (prefs.begin(PAIR_NAMESPACE, false)) {
    ok = prefs.putString(PAIR_TOKEN_KEY, token) >= 0;
    prefs.end();
  }
  return ok;
}

static void clearStoredToken() {
  Preferences prefs;
  if (prefs.begin(PAIR_NAMESPACE, false)) {
    prefs.remove(PAIR_TOKEN_KEY);
    prefs.end();
  }
}

static void genCode() {
  uint32_t n = esp_random() % 1000000UL;
  snprintf(s_code, sizeof(s_code), "%06lu", static_cast<unsigned long>(n));
}

static void genToken(char* out, size_t outSize) {
  static const char* hex = "0123456789abcdef";
  size_t pos = 0;
  for (int i = 0; i < 16 && pos + 2 < outSize; i++) {
    uint8_t b = static_cast<uint8_t>(esp_random() & 0xFF);
    out[pos++] = hex[(b >> 4) & 0x0F];
    out[pos++] = hex[b & 0x0F];
  }
  out[pos] = '\0';
}

static void sendLine(Print& out, const char* line) {
  out.println(line);
}

static void sendPairCode(Print& out) {
  char line[160];
  snprintf(line, sizeof(line),
           "{\"type\":\"pair_code\",\"code\":\"%s\",\"board_id\":\"%s\",\"name\":\"Kiro KB\"}",
           s_code, bleGattCommBoardId());
  sendLine(out, line);
}

static void sendPairOk(Print& out) {
  char line[160];
  snprintf(line, sizeof(line),
           "{\"type\":\"pair_ok\",\"token\":\"%s\",\"board_id\":\"%s\"}",
           s_token, bleGattCommBoardId());
  sendLine(out, line);
}

static void sendSimple(Print& out, const char* type) {
  char line[64];
  snprintf(line, sizeof(line), "{\"type\":\"%s\"}", type);
  sendLine(out, line);
}

static void sendPairFailed(Print& out, const char* reason) {
  char line[96];
  snprintf(line, sizeof(line), "{\"type\":\"pair_failed\",\"reason\":\"%s\"}", reason);
  sendLine(out, line);
}

// ---- public API ------------------------------------------------------------

void companionMarkSeen() {
  // Delegate to the existing heartbeat system in ble_gatt_comm.cpp
  companionHeartbeatUsb();
}

void pairingBegin() {
  loadToken();
  s_phase = (s_token[0] != '\0') ? PAIRING_PAIRED : PAIRING_UNPAIRED;
  s_auth[PAIR_TRANSPORT_USB] = false;
  s_auth[PAIR_TRANSPORT_BLE] = false;
  s_code[0] = '\0';
  if (s_phase == PAIRING_PAIRED) {
    Serial.println("[PAIR] Paired (token loaded from NVS)");
  } else {
    Serial.println("[PAIR] Unpaired, waiting for pairing gesture");
  }
}

void pairingEnterMode() {
  genCode();
  genToken(s_pendingToken, sizeof(s_pendingToken));
  s_phase = PAIRING_PAIRING;
  s_windowDeadlineMs = millis() + PAIRING_WINDOW_MS;
  s_pairOutput = nullptr;
  Serial.printf("[PAIR] Pairing window open, code=%s (30s)\n", s_code);
}

void pairingConfirm() {
  if (s_phase != PAIRING_PAIRING) {
    return;
  }
  if (s_pairOutput == nullptr) {
    // No companion has requested pairing yet. Close window.
    s_phase = (s_token[0] != '\0') ? PAIRING_PAIRED : PAIRING_UNPAIRED;
    s_code[0] = '\0';
    Serial.println("[PAIR] Confirm: no companion request, closing window");
    return;
  }
  // Commit the pending token
  strncpy(s_token, s_pendingToken, sizeof(s_token) - 1);
  s_token[sizeof(s_token) - 1] = '\0';
  persistToken(s_token);
  s_phase = PAIRING_PAIRED;
  s_auth[s_pairTransport] = true;
  s_code[0] = '\0';
  Serial.println("[PAIR] Confirmed, binding stored");
  sendPairOk(*s_pairOutput);
  s_pairOutput = nullptr;
}

void pairingCancel() {
  if (s_phase != PAIRING_PAIRING) {
    return;
  }
  s_phase = (s_token[0] != '\0') ? PAIRING_PAIRED : PAIRING_UNPAIRED;
  s_code[0] = '\0';
  Serial.println("[PAIR] Pairing cancelled");
  if (s_pairOutput) {
    sendPairFailed(*s_pairOutput, "cancelled");
    s_pairOutput = nullptr;
  }
}

bool pairingPoll(unsigned long now) {
  if (s_phase != PAIRING_PAIRING) return false;

  if ((long)(now - s_windowDeadlineMs) >= 0) {
    s_phase = (s_token[0] != '\0') ? PAIRING_PAIRED : PAIRING_UNPAIRED;
    s_code[0] = '\0';
    Serial.println("[PAIR] Pairing window timed out");
    if (s_pairOutput) {
      sendPairFailed(*s_pairOutput, "timeout");
      s_pairOutput = nullptr;
    }
    return true;
  }
  return false;
}

PairLineAction pairingHandleLine(const char* line, Print& out, PairTransport transport) {
  JsonDocument doc;
  if (deserializeJson(doc, line)) {
    return PAIR_LINE_FORWARD;
  }
  const char* type = doc["type"] | "";

  // --- pair_request ---
  if (strcmp(type, "pair_request") == 0) {
    companionMarkSeen();
    if (transport == PAIR_TRANSPORT_USB) {
      // USB is physically trusted: provision a token immediately.
      genToken(s_token, sizeof(s_token));
      persistToken(s_token);
      s_phase = PAIRING_PAIRED;
      s_auth[PAIR_TRANSPORT_USB] = true;
      Serial.println("[PAIR] USB trusted pairing: token issued");
      sendPairOk(out);
      return PAIR_LINE_CONSUMED;
    }
    // BLE requires an on-device pairing window + button confirm.
    s_pairOutput = &out;
    s_pairTransport = transport;
    if (s_phase == PAIRING_PAIRING) {
      sendPairCode(out);
    } else {
      sendPairFailed(out, "not_pairing");
    }
    return PAIR_LINE_CONSUMED;
  }

  // --- auth ---
  if (strcmp(type, "auth") == 0) {
    companionMarkSeen();
    const char* token = doc["token"] | "";
    if (s_phase == PAIRING_PAIRED && s_token[0] != '\0' && strcmp(token, s_token) == 0) {
      s_auth[transport] = true;
      sendSimple(out, "auth_ok");
      Serial.println("[PAIR] Auth successful");
    } else {
      s_auth[transport] = false;
      sendSimple(out, "auth_required");
      Serial.println("[PAIR] Auth failed");
    }
    return PAIR_LINE_CONSUMED;
  }

  // --- unpair ---
  if (strcmp(type, "unpair") == 0) {
    companionMarkSeen();
    clearStoredToken();
    s_token[0] = '\0';
    s_phase = PAIRING_UNPAIRED;
    s_auth[PAIR_TRANSPORT_USB] = false;
    s_auth[PAIR_TRANSPORT_BLE] = false;
    sendSimple(out, "unpaired");
    Serial.println("[PAIR] Unpaired, token cleared");
    return PAIR_LINE_CONSUMED;
  }

  // --- Connection-level messages: always allowed ---
  // A fresh hello resets this transport's auth so each new session must re-auth.
  if (strcmp(type, "hello") == 0 || strcmp(type, "companion_hello") == 0) {
    s_auth[transport] = false;
    return PAIR_LINE_FORWARD;
  }
  if (strcmp(type, "ping") == 0 || strcmp(type, "companion_ping") == 0) {
    return PAIR_LINE_FORWARD;
  }

  // --- Privileged commands: USB is trusted; BLE requires authentication ---
  if (strcmp(type, "agent_state") == 0 || strcmp(type, "get_keymap") == 0 ||
      strcmp(type, "set_keymap") == 0 || strcmp(type, "set_hid_mode") == 0 ||
      strcmp(type, "set_os_platform") == 0 || strcmp(type, "set_wifi") == 0 ||
      strcmp(type, "forget_wifi") == 0 || strcmp(type, "voice_engine") == 0 ||
      strcmp(type, "ota_begin") == 0 || strcmp(type, "ota_data") == 0 ||
      strcmp(type, "ota_end") == 0) {
    if (transport == PAIR_TRANSPORT_USB || s_auth[transport]) {
      return PAIR_LINE_FORWARD;  // authorized, let handler process it
    }
    sendSimple(out, "auth_required");
    Serial.printf("[PAIR] BLE unauthorized: %s rejected\n", type);
    return PAIR_LINE_CONSUMED;
  }

  // Unknown types: forward (protocol's forward-compat rule)
  return PAIR_LINE_FORWARD;
}

void pairingOnDisconnect(PairTransport transport) {
  s_auth[transport] = false;
  if (s_phase == PAIRING_PAIRING && s_pairTransport == transport) {
    s_phase = (s_token[0] != '\0') ? PAIRING_PAIRED : PAIRING_UNPAIRED;
    s_code[0] = '\0';
    s_pairOutput = nullptr;
    Serial.println("[PAIR] Pairing window closed (transport disconnected)");
  }
}

PairingPhase pairingPhase() {
  return s_phase;
}

const char* pairingCodeStr() {
  return s_code;
}
