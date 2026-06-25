#ifndef HID_ACTIONS_H
#define HID_ACTIONS_H

#include <Arduino.h>
#include <USBHIDKeyboard.h>

// --- OS Platform (runtime switchable, NVS persisted) ---
enum OsPlatform : uint8_t {
  OS_MACOS = 0,
  OS_WINDOWS = 1,
};

// --- HID Output Mode (runtime switchable, NVS persisted) ---
enum HidOutputMode : uint8_t {
  HID_OUTPUT_USB = 0,
  HID_OUTPUT_BLE = 1,
};

void hidBegin();

// OS platform
void hidSetOsPlatform(OsPlatform platform);
OsPlatform hidGetOsPlatform();
const char* hidOsPlatformName();

// HID output mode
void hidSetOutputMode(HidOutputMode mode);
HidOutputMode hidGetOutputMode();

// Key actions
void hidTap(uint8_t key);
void sendSwitchPane();       // macOS: Cmd+]  Windows: Alt+Right
void sendVoiceTrigger();     // macOS: double-tap Ctrl  Windows: Win+H
void sendClearInput();       // macOS: Cmd+A, BS  Windows: Ctrl+A, BS
void sendDoubleControl();    // double-tap Control (macOS dictation)
void sendCommandRightBracket(); // Cmd+] (macOS) or Alt+Right (Windows)

#endif // HID_ACTIONS_H
