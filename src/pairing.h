#ifndef PAIRING_H
#define PAIRING_H

#include <Arduino.h>

/**
 * Application-level pairing + authentication over both transports
 * (USB CDC and BLE GATT).
 *
 * Trust model:
 *  - USB CDC is physically trusted — plugging the cable is authorization.
 *    All commands are accepted. pair_request over USB issues a token immediately.
 *  - BLE GATT requires authentication — privileged commands are gated behind
 *    a shared token established by pairing. Unauthenticated BLE only accepts:
 *    hello, ping, pair_request, auth, unpair.
 *
 * One board binds to one companion via a token stored in NVS (namespace "kiropair").
 */

// Transport identifier for pairing/auth
enum PairTransport : uint8_t {
  PAIR_TRANSPORT_USB = 0,
  PAIR_TRANSPORT_BLE = 1,
};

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

/**
 * Inspect an incoming JSONL line. Returns CONSUMED if pairing handled it.
 *
 * @param line      raw JSON string
 * @param out       Print& to send responses to (Serial for USB, BLE TX wrapper)
 * @param transport which transport this line came from (USB or BLE)
 *
 * For privileged commands on BLE, if the transport is not authenticated,
 * responds with {"type":"auth_required"} and returns CONSUMED.
 */
PairLineAction pairingHandleLine(const char* line, Print& out, PairTransport transport);

// Reset auth state on disconnect for the given transport.
void pairingOnDisconnect(PairTransport transport);

// Mark companion as recently seen (unified heartbeat for online detection).
void companionMarkSeen();

PairingPhase pairingPhase();
const char* pairingCodeStr();

#endif // PAIRING_H
