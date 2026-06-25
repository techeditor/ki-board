/**
 * ble_gatt_comm.cpp - BLE GATT bidirectional JSONL communication
 *
 * Implements a custom BLE Service with RX (write) and TX (notify)
 * characteristics for Companion App communication.
 *
 * Service UUID:  6b69726f-6b62-0001-8000-00805f9b34fb  ("kiro-kb-0001")
 * RX Char UUID:  6b69726f-6b62-0002-8000-00805f9b34fb  (Companion -> Board)
 * TX Char UUID:  6b69726f-6b62-0003-8000-00805f9b34fb  (Board -> Companion)
 */

#include "ble_gatt_comm.h"
#include "pairing.h"
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <esp_mac.h>

// UUIDs
static const char* SERVICE_UUID = "6b69726f-6b62-0001-8000-00805f9b34fb";
static const char* RX_CHAR_UUID = "6b69726f-6b62-0002-8000-00805f9b34fb";
static const char* TX_CHAR_UUID = "6b69726f-6b62-0003-8000-00805f9b34fb";

static constexpr uint16_t COMPANION_TIMEOUT_MS = 10000;
static constexpr uint8_t  RX_BUF_SIZE = 255;

// State
static NimBLEServer* s_server = nullptr;
static NimBLECharacteristic* s_txChar = nullptr;
static NimBLECharacteristic* s_rxChar = nullptr;
static bool s_connected = false;
static unsigned long s_lastHeartbeatBleMs = 0;
static unsigned long s_lastHeartbeatUsbMs = 0;
static CompanionChannel s_activeChannel = CHANNEL_NONE;

static AgentSlot* s_slots = nullptr;
static uint8_t* s_selectedAgent = nullptr;
static BleGattLineHandler s_lineHandler = nullptr;

// Receive buffer for assembling JSONL lines from chunked writes
static char s_rxBuf[512];
static size_t s_rxLen = 0;

// Board identity
static char s_boardId[18] = "";
static char s_deviceName[24] = "ki-board";

static void generateBoardId() {
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_BT);
  snprintf(s_boardId, sizeof(s_boardId),
           "%02X:%02X:%02X:%02X:%02X:%02X",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  // Device name includes last 4 hex digits of MAC for uniqueness
  snprintf(s_deviceName, sizeof(s_deviceName),
           "ki-board-%02X%02X", mac[4], mac[5]);
}

static void processLine(const char* line) {
  if (!s_lineHandler || !s_slots || !s_selectedAgent) return;
  s_lineHandler(line, s_slots, *s_selectedAgent);
}

// --- NimBLE Callbacks ---
// NOTE: We do NOT set a ServerCallbacks here because HijelHID_BLEKeyboard
// already owns the NimBLE server callbacks. Setting our own would overwrite
// the HID library's callbacks (NimBLE only supports one ServerCallbacks).
// Instead, we detect BLE connect/disconnect by polling getConnectedCount()
// in bleGattCommLoop().

class RxCharCallbacks : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* chr, NimBLEConnInfo& connInfo) override {
    std::string val = chr->getValue();
    for (size_t i = 0; i < val.length(); i++) {
      char c = val[i];
      if (c == '\r') continue;
      if (c == '\n') {
        s_rxBuf[s_rxLen] = '\0';
        if (s_rxLen > 0 && s_rxBuf[0] == '{') {
          s_lastHeartbeatBleMs = millis();
          processLine(s_rxBuf);
        }
        s_rxLen = 0;
      } else if (s_rxLen + 1 < sizeof(s_rxBuf)) {
        s_rxBuf[s_rxLen++] = c;
      } else {
        s_rxLen = 0;  // overflow, discard
      }
    }
    // Handle case where a complete message arrives without trailing newline
    // (some clients send messages as complete writes)
    if (s_rxLen > 0 && s_rxBuf[0] == '{') {
      // Check if it looks like a complete JSON object
      if (s_rxBuf[s_rxLen - 1] == '}') {
        s_rxBuf[s_rxLen] = '\0';
        s_lastHeartbeatBleMs = millis();
        processLine(s_rxBuf);
        s_rxLen = 0;
      }
    }
  }
};

static RxCharCallbacks s_rxCb;

// --- Public API ---

void bleGattCommBegin(BleGattLineHandler handler) {
  s_lineHandler = handler;
  generateBoardId();

  // NimBLEDevice may already be initialized by bleHidBegin().
  // If not, initialize it here.
  if (!NimBLEDevice::isInitialized()) {
    NimBLEDevice::init(s_deviceName);
  }

  s_server = NimBLEDevice::getServer();
  if (!s_server) {
    s_server = NimBLEDevice::createServer();
  }
  // Do NOT call s_server->setCallbacks() here — HijelHID_BLEKeyboard owns
  // the server callbacks. We detect connection state via polling.

  // Create the GATT service
  NimBLEService* service = s_server->createService(SERVICE_UUID);

  // RX Characteristic: Companion writes to board
  s_rxChar = service->createCharacteristic(
    RX_CHAR_UUID,
    NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR
  );
  s_rxChar->setCallbacks(&s_rxCb);

  // TX Characteristic: Board notifies Companion
  s_txChar = service->createCharacteristic(
    TX_CHAR_UUID,
    NIMBLE_PROPERTY::NOTIFY
  );

  service->start();

  // Advertise the service
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(SERVICE_UUID);
  adv->setName(s_deviceName);
  adv->start();

  s_activeChannel = CHANNEL_USB;  // default to USB until BLE connects
  Serial.printf("[BLE_GATT] Service started, advertising as: %s\n", s_deviceName);
}

void bleGattCommSetRegistry(AgentSlot* slots, uint8_t* selectedAgent) {
  s_slots = slots;
  s_selectedAgent = selectedAgent;
}

void bleGattCommSendLine(const char* line) {
  if (!s_connected || !s_txChar) return;

  size_t len = strlen(line);
  // BLE MTU is typically 20-512 bytes. NimBLE handles chunking for notify.
  // Append newline for JSONL framing.
  char buf[520];
  if (len + 2 < sizeof(buf)) {
    memcpy(buf, line, len);
    buf[len] = '\n';
    buf[len + 1] = '\0';
    s_txChar->setValue((uint8_t*)buf, len + 1);
    s_txChar->notify();
  }
}

bool bleGattCommConnected() {
  return s_connected;
}

void sendToCompanion(const char* line) {
  CompanionChannel ch = companionActiveChannel();
  // USB CDC: send unless channel is BLE-exclusive
  if (ch != CHANNEL_BLE) {
    Serial.println(line);
  }
  // BLE GATT: send unless channel is USB-exclusive
  if (ch != CHANNEL_USB) {
    bleGattCommSendLine(line);
  }
}

const char* bleGattCommBoardId() {
  return s_boardId;
}

const char* bleGattCommDeviceName() {
  return s_deviceName;
}

bool companionIsOnline() {
  unsigned long now = millis();
  // BLE channel: connected + heartbeat within timeout
  if (s_activeChannel == CHANNEL_BLE) {
    return s_connected && (now - s_lastHeartbeatBleMs) < COMPANION_TIMEOUT_MS;
  }
  // USB channel: heartbeat within timeout
  return (now - s_lastHeartbeatUsbMs) < COMPANION_TIMEOUT_MS;
}

void companionHeartbeatUsb() {
  s_lastHeartbeatUsbMs = millis();
  if (s_activeChannel == CHANNEL_NONE || (!s_connected && s_activeChannel == CHANNEL_BLE)) {
    s_activeChannel = CHANNEL_USB;
  }
}

CompanionChannel companionActiveChannel() {
  return s_activeChannel;
}

void bleGattCommLoop() {
  // Detect BLE connection state changes by polling (avoids ServerCallbacks conflict)
  if (s_server) {
    bool nowConnected = s_server->getConnectedCount() > 0;
    if (nowConnected && !s_connected) {
      // Transition: disconnected → connected
      s_connected = true;
      s_lastHeartbeatBleMs = millis();
      s_activeChannel = CHANNEL_BLE;
      Serial.println("[BLE_GATT] Client connected (polled)");
    } else if (!nowConnected && s_connected) {
      // Transition: connected → disconnected
      s_connected = false;
      if (s_activeChannel == CHANNEL_BLE) {
        s_activeChannel = CHANNEL_USB;
      }
      pairingOnDisconnect(PAIR_TRANSPORT_BLE);
      Serial.println("[BLE_GATT] Client disconnected (polled)");
    }
  }

  // Check heartbeat timeout for BLE channel
  if (s_connected && (millis() - s_lastHeartbeatBleMs) > COMPANION_TIMEOUT_MS) {
    // Companion went silent but BLE still connected - status handled by companionIsOnline()
  }
}
