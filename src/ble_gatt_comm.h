#ifndef BLE_GATT_COMM_H
#define BLE_GATT_COMM_H

#include <Arduino.h>
#include "agent_registry.h"

// Companion connection channel
enum CompanionChannel : uint8_t {
  CHANNEL_NONE = 0,
  CHANNEL_USB = 1,
  CHANNEL_BLE = 2,
};

// Callback type for handling incoming JSONL lines from BLE GATT
typedef bool (*BleGattLineHandler)(const char* line, AgentSlot* slots,
                                   uint8_t& selectedAgent);

// Initialize BLE GATT communication service
void bleGattCommBegin(BleGattLineHandler handler);

// Set the registry pointers so GATT module can access agent state
void bleGattCommSetRegistry(AgentSlot* slots, uint8_t* selectedAgent);

// Send a JSONL line to the connected Companion via BLE GATT notify
void bleGattCommSendLine(const char* line);

// Send a JSONL line to Companion via the appropriate channel (USB CDC / BLE GATT).
// Routes based on companionActiveChannel(): sends to both if CHANNEL_NONE,
// USB-only if CHANNEL_USB, BLE-only if CHANNEL_BLE.
void sendToCompanion(const char* line);

// Is a BLE GATT client currently connected?
bool bleGattCommConnected();

// Board ID (based on MAC address) for device identification
const char* bleGattCommBoardId();

// Device name used for advertising
const char* bleGattCommDeviceName();

// Companion online state (heartbeat-based, unified across USB + BLE)
bool companionIsOnline();

// Call this when a heartbeat (ping/hello) is received on USB CDC
void companionHeartbeatUsb();

// Which channel is currently active
CompanionChannel companionActiveChannel();

// Poll BLE GATT for incoming data (call from loop)
void bleGattCommLoop();

#endif // BLE_GATT_COMM_H
