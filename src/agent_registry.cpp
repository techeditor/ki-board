#include "agent_registry.h"
#include "hid_actions.h"
#include "wifi_config.h"
#include "ble_gatt_comm.h"
#include "pairing.h"
#include "ota_manager.h"
#include <ArduinoJson.h>
#include <Preferences.h>
#include <cstring>

// Defined in main.cpp
extern void setVoiceEngineThirdParty(bool tp);
extern bool voiceEngineIsThirdParty();

// Protocol version
static constexpr uint8_t PROTOCOL_VERSION = 1;

// Firmware version (injected by auto_version.py)
#ifndef FW_VERSION_MAJOR
#define FW_VERSION_MAJOR 0
#define FW_VERSION_MINOR 1
#define FW_VERSION_PATCH 0
#endif

// NVS namespace for keymap and voice engine persistence
static constexpr const char* KEYMAP_NAMESPACE = "kirokb";
static constexpr const char* KEYMAP_KEY = "companion_keymap";
static constexpr const char* VOICE_ENGINE_KEY = "voice_engine";

// Default keymap JSON (matches physical key layout)
static constexpr const char* DEFAULT_KEYMAP_JSON =
  "{\"keys\":["
  "{\"label\":\"ESC\",\"action_type\":\"hotkey\",\"key\":\"Escape\",\"modifiers\":[]},"
  "{\"label\":\"Voice\",\"action_type\":\"voice\",\"key\":\"Voice\",\"modifiers\":[]},"
  "{\"label\":\"Next\",\"action_type\":\"agent_next\",\"key\":\"RightBracket\",\"modifiers\":[\"gui\"]}"
  "]}";

// Voice engine state is owned by main.cpp (voiceEngineThirdParty variable).
// We update it via setVoiceEngineThirdParty() extern.

void agentRegistryBegin() {
  // Load persisted voice engine setting
  Preferences prefs;
  if (prefs.begin(KEYMAP_NAMESPACE, true)) {
    String engine = prefs.getString(VOICE_ENGINE_KEY, "system");
    bool isThirdParty = (engine == "third_party" || engine == "doubao");
    setVoiceEngineThirdParty(isThirdParty);
    prefs.end();
  }
  Serial.printf("[VOICE] stored engine -> %s\n",
                voiceEngineIsThirdParty() ? "third_party" : "system");
}

const char* agentStateName(AgentState state) {
  switch (state) {
    case AGENT_IDLE: return "Idle";
    case AGENT_RUNNING: return "Running";
    case AGENT_ERROR: return "Error";
  }
  return "Unknown";
}

AgentState agentStateAt(const AgentSlot* slots, uint8_t agentIndex) {
  return slots[agentIndex].occupied ? slots[agentIndex].state : AGENT_IDLE;
}

const char* agentDisplayName(const AgentSlot* slots, uint8_t agentIndex) {
  if (!slots[agentIndex].occupied || slots[agentIndex].name[0] == '\0') {
    return "EMPTY";
  }
  return slots[agentIndex].name;
}

void clearAgentSlot(AgentSlot& agent) {
  agent.name[0] = '\0';
  agent.sessionId[0] = '\0';
  agent.cwd[0] = '\0';
  agent.state = AGENT_IDLE;
  agent.occupied = false;
  agent.lastUpdateMs = 0;
}

static uint8_t findAgentSlotByName(const AgentSlot* slots, const char* name) {
  for (uint8_t i = 0; i < AGENT_COUNT; i++) {
    if (slots[i].occupied && strcmp(slots[i].name, name) == 0) {
      return i;
    }
  }
  return AGENT_COUNT;
}

static uint8_t findAgentSlotBySessionId(const AgentSlot* slots, const char* sid) {
  if (!sid || !sid[0]) return AGENT_COUNT;
  for (uint8_t i = 0; i < AGENT_COUNT; i++) {
    if (slots[i].occupied && strcmp(slots[i].sessionId, sid) == 0) {
      return i;
    }
  }
  return AGENT_COUNT;
}

static uint8_t chooseAgentSlot(const AgentSlot* slots, const char* name, const char* sessionId) {
  uint8_t bySession = findAgentSlotBySessionId(slots, sessionId);
  if (bySession < AGENT_COUNT) return bySession;

  uint8_t byName = findAgentSlotByName(slots, name);
  if (byName < AGENT_COUNT) return byName;

  for (uint8_t i = 0; i < AGENT_COUNT; i++) {
    if (!slots[i].occupied) return i;
  }

  uint8_t oldest = 0;
  unsigned long oldestUpdate = slots[0].lastUpdateMs;
  for (uint8_t i = 1; i < AGENT_COUNT; i++) {
    if (slots[i].lastUpdateMs < oldestUpdate) {
      oldest = i;
      oldestUpdate = slots[i].lastUpdateMs;
    }
  }
  return oldest;
}

static bool applyRegistryEvent(AgentSlot* slots, uint8_t& selectedAgent,
                               const char* agentName, AgentState state,
                               const char* sessionId, const char* cwd) {
  if (!agentName || !agentName[0]) {
    return false;
  }

  uint8_t slot = chooseAgentSlot(slots, agentName, sessionId);
  AgentSlot& agent = slots[slot];
  strncpy(agent.name, agentName, sizeof(agent.name) - 1);
  agent.name[sizeof(agent.name) - 1] = '\0';
  if (sessionId && sessionId[0]) {
    strncpy(agent.sessionId, sessionId, sizeof(agent.sessionId) - 1);
    agent.sessionId[sizeof(agent.sessionId) - 1] = '\0';
  }
  if (cwd && cwd[0]) {
    strncpy(agent.cwd, cwd, sizeof(agent.cwd) - 1);
    agent.cwd[sizeof(agent.cwd) - 1] = '\0';
  }
  agent.state = state;
  agent.occupied = true;
  agent.lastUpdateMs = millis();
  if (selectedAgent >= AGENT_COUNT) {
    selectedAgent = 0;
  }
  Serial.printf("[REG] %s -> %s\n", agent.name, agentStateName(state));
  return true;
}

// --- Command handlers ---

static bool handleRegistryLine(AgentSlot* slots, uint8_t& selectedAgent,
                               const char* line, Print& output,
                               CompanionChannel channel) {
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, line);
  if (err) {
    return false;
  }

  // Check OTA commands first (they manage their own state)
  if (otaHandleCommand(doc, output)) {
    companionMarkSeen();
    return true;
  }

  const char* type = doc["type"] | "";

  // --- Protocol handshake: hello / companion_hello ---
  if (strcmp(type, "hello") == 0 || strcmp(type, "companion_hello") == 0) {
    companionMarkSeen();
    char resp[256];
    snprintf(resp, sizeof(resp),
      "{\"type\":\"hello_ack\",\"protocol\":%d,\"fw\":\"%d.%d.%d\","
      "\"channel\":\"%s\","
      "\"capabilities\":[\"usb_cdc\",\"ble_gatt\",\"keymap\",\"voice_state\",\"ota\"]}",
      PROTOCOL_VERSION, FW_VERSION_MAJOR, FW_VERSION_MINOR, FW_VERSION_PATCH,
      (channel == CHANNEL_BLE) ? "ble" : "usb");
    output.println(resp);
    Serial.println("[PROTO] hello_ack sent");
    return false;
  }

  // --- Protocol heartbeat: ping / companion_ping ---
  if (strcmp(type, "ping") == 0 || strcmp(type, "companion_ping") == 0) {
    companionMarkSeen();
    char resp[64];
    snprintf(resp, sizeof(resp),
      "{\"type\":\"pong\",\"protocol\":%d}", PROTOCOL_VERSION);
    output.println(resp);
    return false;
  }

  // --- get_keymap: return current keymap from NVS ---
  if (strcmp(type, "get_keymap") == 0) {
    companionMarkSeen();
    Preferences prefs;
    String keymap = DEFAULT_KEYMAP_JSON;
    if (prefs.begin(KEYMAP_NAMESPACE, true)) {
      keymap = prefs.getString(KEYMAP_KEY, DEFAULT_KEYMAP_JSON);
      prefs.end();
    }
    // Build response: merge stored keymap with response envelope
    JsonDocument response;
    deserializeJson(response, keymap);
    response["type"] = "keymap_response";
    response["request_id"] = doc["request_id"] | "";
    response["ok"] = true;
    serializeJson(response, output);
    output.println();
    Serial.println("[PROTO] keymap_response sent");
    return false;
  }

  // --- set_keymap: persist keymap to NVS ---
  if (strcmp(type, "set_keymap") == 0) {
    companionMarkSeen();
    JsonDocument stored;
    stored["keys"] = doc["keys"];
    String raw;
    serializeJson(stored, raw);

    bool ok = false;
    Preferences prefs;
    if (prefs.begin(KEYMAP_NAMESPACE, false)) {
      ok = prefs.putString(KEYMAP_KEY, raw) > 0;
      prefs.end();
    }

    JsonDocument response;
    response["type"] = "keymap_response";
    response["request_id"] = doc["request_id"] | "";
    response["ok"] = ok;
    if (!ok) {
      response["error"] = "NVS write failed";
    }
    response["keys"] = doc["keys"];
    serializeJson(response, output);
    output.println();
    Serial.printf("[PROTO] set_keymap %s\n", ok ? "ok" : "FAILED");
    return false;
  }

  // --- agent_state ---
  if (strcmp(type, "agent_state") == 0) {
    companionMarkSeen();
    const char* stateText = doc["state"] | "";
    AgentState state = AGENT_IDLE;
    if (strcmp(stateText, "running") == 0) {
      state = AGENT_RUNNING;
    } else if (strcmp(stateText, "error") == 0) {
      state = AGENT_ERROR;
    }
    return applyRegistryEvent(
      slots, selectedAgent,
      doc["agent_name"] | "", state,
      doc["session_id"] | "", doc["cwd"] | ""
    );
  }

  // --- set_os_platform (鏈」鐩壒鏈? Windows/macOS鍏煎) ---
  if (strcmp(type, "set_os_platform") == 0) {
    companionMarkSeen();
    const char* platform = doc["platform"] | "";
    if (strcmp(platform, "windows") == 0) {
      hidSetOsPlatform(OS_WINDOWS);
    } else if (strcmp(platform, "macos") == 0) {
      hidSetOsPlatform(OS_MACOS);
    }
    return true;
  }

  // --- set_hid_mode ---
  if (strcmp(type, "set_hid_mode") == 0) {
    companionMarkSeen();
    const char* mode = doc["mode"] | "";
    if (strcmp(mode, "ble") == 0) {
      hidSetOutputMode(HID_OUTPUT_BLE);
    } else if (strcmp(mode, "usb") == 0) {
      hidSetOutputMode(HID_OUTPUT_USB);
    }
    return true;
  }

  // --- set_wifi ---
  if (strcmp(type, "set_wifi") == 0) {
    companionMarkSeen();
    const char* ssid = doc["ssid"] | "";
    const char* password = doc["password"] | "";
    if (ssid[0]) {
      wifiSaveCredentials(String(ssid), String(password));
    }
    return true;
  }

  // --- forget_wifi ---
  if (strcmp(type, "forget_wifi") == 0) {
    companionMarkSeen();
    wifiForgetCredentials();
    return true;
  }

  // --- voice_engine: set engine and reply with voice_engine_response ---
  if (strcmp(type, "voice_engine") == 0) {
    companionMarkSeen();
    const char* engine = doc["engine"] | "system";
    bool isThirdParty = (strcmp(engine, "third_party") == 0 ||
                         strcmp(engine, "doubao") == 0);
    setVoiceEngineThirdParty(isThirdParty);

    // Persist to NVS
    bool persisted = false;
    Preferences prefs;
    if (prefs.begin(KEYMAP_NAMESPACE, false)) {
      persisted = prefs.putString(VOICE_ENGINE_KEY,
                    isThirdParty ? "third_party" : "system") > 0;
      prefs.end();
    }

    // Send response
    JsonDocument response;
    response["type"] = "voice_engine_response";
    response["ok"] = persisted;
    response["engine"] = isThirdParty ? "third_party" : "system";
    response["asr_provider"] = doc["asr_provider"] | "";
    response["persisted"] = persisted;
    serializeJson(response, output);
    output.println();
    Serial.printf("[VOICE] engine -> %s (persisted=%d)\n",
                  isThirdParty ? "third_party" : "system", persisted);
    return true;
  }

  // --- voice_state: Companion reflects ASR lifecycle; board acknowledges ---
  if (strcmp(type, "voice_state") == 0) {
    companionMarkSeen();
    // Currently the board doesn't act on this; it's for protocol completeness.
    // Future: could update screen UI to show ASR state.
    return false;
  }

  return false;
}

bool pollAgentRegistrySerial(Stream& serial, AgentSlot* slots, uint8_t& selectedAgent) {
  static char line[512];
  static size_t len = 0;
  bool changed = false;

  while (serial.available() > 0) {
    int ch = serial.read();
    if (ch < 0) {
      break;
    }
    if (ch == '\r') {
      continue;
    }
    if (ch == '\n') {
      line[len] = '\0';
      if (len > 0 && line[0] == '{') {
        // Pairing gateway: check auth before forwarding to registry
        PairLineAction pairAction = pairingHandleLine(line, serial, PAIR_TRANSPORT_USB);
        if (pairAction == PAIR_LINE_FORWARD) {
          changed = handleRegistryLine(slots, selectedAgent, line, serial, CHANNEL_USB) || changed;
        } else {
          changed = true;  // pairing state changed, UI refresh
        }
      }
      len = 0;
      continue;
    }
    if (len + 1 < sizeof(line)) {
      line[len++] = static_cast<char>(ch);
    } else {
      len = 0;
    }
  }

  return changed;
}

bool handleAgentRegistryLine(const char* line, AgentSlot* slots, uint8_t& selectedAgent) {
  // Called from BLE GATT module 鈥?uses BLE transport for pairing gateway
  // Note: BLE output goes through sendToCompanion (which routes to BLE TX)
  // We use Serial as the Print& for responses since sendToCompanion handles routing.
  // Actually, we need a proper BLE Print wrapper. For now, use the existing
  // sendToCompanion pattern by routing through Serial (which gets picked up
  // by the channel logic). The BLE GATT module already handles its own TX.

  // Check pairing gateway with BLE transport
  // For BLE, we can't easily pass the BLE TX as Print&, so we construct
  // a minimal wrapper. For now, use Serial and rely on sendToCompanion.
  PairLineAction pairAction = pairingHandleLine(line, Serial, PAIR_TRANSPORT_BLE);
  if (pairAction == PAIR_LINE_CONSUMED) {
    return true;
  }
  return handleRegistryLine(slots, selectedAgent, line, Serial, CHANNEL_BLE);
}
