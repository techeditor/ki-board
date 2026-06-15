#ifndef HID_ACTIONS_H
#define HID_ACTIONS_H

#include <Arduino.h>
#include <USBHIDKeyboard.h>

void hidBegin();
void hidTap(uint8_t key);
void sendSwitchPane();       // macOS: Cmd+]  Windows: Alt+Right
void sendVoiceTrigger();     // macOS: double-tap Ctrl  Windows: Win+H
void sendClearInput();       // macOS: Cmd+A, BS  Windows: Ctrl+A, BS

#endif // HID_ACTIONS_H
