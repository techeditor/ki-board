#ifndef OTA_MANAGER_H
#define OTA_MANAGER_H

#include <Arduino.h>
#include <ArduinoJson.h>

// Handle an OTA command from Companion.
// Returns true if the command was an OTA command (consumed).
bool otaHandleCommand(const JsonDocument& request, Print& output);

// Is an OTA update currently in progress?
bool otaIsActive();

// Current progress (0-100)
uint8_t otaProgressPercent();

// Current phase description
const char* otaPhase();

// Call from loop() to drive OTA state machine
void otaLoop();

#endif // OTA_MANAGER_H
