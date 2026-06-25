#include "agent_registry.h"
#include "hid_actions.h"
#include "wifi_config.h"
#include "ble_gatt_comm.h"
#include "pairing.h"
#include "ota_manager.h"
#include <ArduinoJson.h>
#include <cstring>

// Defined in main.cpp
extern void setVoiceEngineThirdParty(bool tp);

// Protocol version
static constexpr uint8_t PROTOCOL_VERSION = 1;

// Firmware version (injected by auto_version.py)
#ifndef FW_VERSION_MAJOR
#define FW_VERSION_MAJOR 0
#define FW_VERSION_MINOR 1
#define FW_VERSION_PATCH 0
#endif

void agentRegistryBegin() {
  // No local state to initialize; heartbeat is managed by ble_gatt_comm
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

// --- Command handlers (each returns true if UI refresh needed) ---

static bool cmdHello(const JsonDocument& doc) {
  (void)doc;
  companionHeartbeatUsb();
  char resp[192];
  snprintf(resp, sizeof(resp),
    "{\"type\":\"hello_ack\",\"protocol\":%d,\"fw\":\"%d.%d.%d\","
    "\"capabilities\":[\"usb_cdc\",\"ble_gatt\",\"voice_state\"]}",
    PROTOCOL_VERSION, FW_VERSION_MAJOR, FW_VERSION_MINOR, FW_VERSION_PATCH);
  sendToCompanion(resp);
  Serial.println("[PROTO] hello_ack sent");
  return false;
}

static bool cmdPing(const JsonDocument& doc) {
  (void)doc;
  companionHeartbeatUsb();
  sendToCompanion("{\"type\":\"pong\",\"protocol\":1}");
  return false;
}

static bool cmdAgentState(const JsonDocument& doc, AgentSlot* slots, uint8_t& selectedAgent) {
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

static bool cmdSetOsPlatform(const JsonDocument& doc, AgentSlot*, uint8_t&) {
  const char* platform = doc["platform"] | "";
  if (strcmp(platform, "windows") == 0) {
    hidSetOsPlatform(OS_WINDOWS);
  } else if (strcmp(platform, "macos") == 0) {
    hidSetOsPlatform(OS_MACOS);
  }
  return true;
}

static bool cmdSetHidMode(const JsonDocument& doc, AgentSlot*, uint8_t&) {
  const char* mode = doc["mode"] | "";
  if (strcmp(mode, "ble") == 0) {
    hidSetOutputMode(HID_OUTPUT_BLE);
  } else if (strcmp(mode, "usb") == 0) {
    hidSetOutputMode(HID_OUTPUT_USB);
  }
  return true;
}

static bool cmdSetWifi(const JsonDocument& doc, AgentSlot*, uint8_t&) {
  const char* ssid = doc["ssid"] | "";
  const char* password = doc["password"] | "";
  if (ssid[0]) {
    wifiSaveCredentials(String(ssid), String(password));
  }
  return true;
}

static bool cmdForgetWifi(const JsonDocument& doc, AgentSlot*, uint8_t&) {
  (void)doc;
  wifiForgetCredentials();
  return true;
}

static bool cmdVoiceEngine(const JsonDocument& doc, AgentSlot*, uint8_t&) {
  const char* engine = doc["engine"] | "";
  setVoiceEngineThirdParty(strcmp(engine, "third_party") == 0);
  Serial.printf("[VOICE] engine set: %s\n", engine);
  return true;
}

static bool handleRegistryLine(AgentSlot* slots, uint8_t& selectedAgent, const char* line) {
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, line);
  if (err) {
    return false;
  }

  // Check pairing first — it may consume the message
  PairLineAction pairAction = pairingHandleLine(doc);
  if (pairAction == PAIR_LINE_CONSUMED) {
    return true;  // UI refresh for pairing state changes
  }

  // Check OTA commands
  if (otaHandleCommand(doc, Serial)) {
    return true;
  }

  const char* type = doc["type"] | "";

  // --- Command dispatch table ---
  // Each handler returns: true = UI refresh needed, false = no refresh.
  // A special sentinel (-1 cast) means "not matched" — fall through.

  // Protocol handshake: hello / companion_hello
  if (strcmp(type, "hello") == 0 || strcmp(type, "companion_hello") == 0) {
    return cmdHello(doc);
  }
  // Protocol heartbeat: ping / companion_ping
  if (strcmp(type, "ping") == 0 || strcmp(type, "companion_ping") == 0) {
    return cmdPing(doc);
  }

  // Single-type commands via dispatch table
  struct CmdEntry {
    const char* type;
    bool (*handler)(const JsonDocument& doc, AgentSlot* slots, uint8_t& sel);
  };
  static const CmdEntry commands[] = {
    {"agent_state",     cmdAgentState},
    {"set_os_platform", cmdSetOsPlatform},
    {"set_hid_mode",    cmdSetHidMode},
    {"set_wifi",        cmdSetWifi},
    {"forget_wifi",     cmdForgetWifi},
    {"voice_engine",    cmdVoiceEngine},
  };

  for (const auto& cmd : commands) {
    if (strcmp(type, cmd.type) == 0) {
      return cmd.handler(doc, slots, selectedAgent);
    }
  }

  return false;
}

bool pollAgentRegistrySerial(Stream& serial, AgentSlot* slots, uint8_t& selectedAgent) {
  static char line[256];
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
        changed = handleRegistryLine(slots, selectedAgent, line) || changed;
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
  return handleRegistryLine(slots, selectedAgent, line);
}
