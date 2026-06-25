#ifndef PAIRING_H
#define PAIRING_H

#include <Arduino.h>
#include <ArduinoJson.h>

// Application-level pairing + authentication over both transports
// (USB CDC and BLE GATT). One board binds to one companion via a shared
// token; each transport authenticates independently with that token.

enum PairingPhase : uint8_t {
  PAIRING_UNPAIRED = 0,
  PAIRING_PAIRING,     // Pairing window open, showing code on screen
  PAIRING_PAIRED,      // Paired, token stored
};

// What the transport should do with an incoming line after pairing inspects it.
enum PairLineAction : uint8_t {
  PAIR_LINE_FORWARD = 0,  // pass to the normal agent-registry handler
  PAIR_LINE_CONSUMED,     // pairing handled (or rejected) it; do not forward
};

// Load any persisted token from NVS and set the initial phase.
void pairingBegin();

// Enter the pairing window (button-triggered on the board).
void pairingEnterMode();

// On-device confirm (middle key) / cancel (left key).
void pairingConfirm();
void pairingCancel();

// Drive the pairing timeout. Returns true if the phase changed (UI refresh).
bool pairingPoll(unsigned long now);

// Inspect an incoming JSON line. Returns CONSUMED if pairing handled it.
// Accepts a pre-parsed JsonDocument to avoid redundant deserialization.
// Responses are sent via sendToCompanion() to route to the active channel.
PairLineAction pairingHandleLine(const JsonDocument& doc);

// Reset pairing state on disconnect.
void pairingOnDisconnect();

PairingPhase pairingPhase();
const char* pairingCodeStr();

#endif // PAIRING_H
