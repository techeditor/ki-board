#include "hid_actions.h"
#include <USB.h>

static constexpr uint16_t HID_TAP_MS = 70;

static USBHIDKeyboard Keyboard;

void hidBegin() {
  Keyboard.begin();
  USB.begin();
}

void hidTap(uint8_t key) {
  Keyboard.press(key);
  delay(HID_TAP_MS);
  Keyboard.releaseAll();
  delay(30);
}

// --- Platform-specific actions ---

#ifdef KIRO_OS_WINDOWS

// Windows: Alt+Right to switch pane in Windows Terminal
void sendSwitchPane() {
  Keyboard.press(KEY_LEFT_ALT);
  Keyboard.press(KEY_RIGHT_ARROW);
  delay(HID_TAP_MS);
  Keyboard.releaseAll();
}

// Windows: Win+H to trigger voice typing
void sendVoiceTrigger() {
  Keyboard.press(KEY_LEFT_GUI);
  Keyboard.press('h');
  delay(HID_TAP_MS);
  Keyboard.releaseAll();
}

// Windows: Ctrl+A then Backspace to clear input
void sendClearInput() {
  Keyboard.press(KEY_LEFT_CTRL);
  Keyboard.press('a');
  delay(HID_TAP_MS);
  Keyboard.releaseAll();
  delay(40);
  hidTap(KEY_BACKSPACE);
}

#else  // macOS (default)

// macOS: Cmd+] to switch split in Ghostty/iTerm
void sendSwitchPane() {
  Keyboard.press(KEY_LEFT_GUI);
  Keyboard.press(']');
  delay(HID_TAP_MS);
  Keyboard.releaseAll();
}

// macOS: double-tap Control to trigger dictation
void sendVoiceTrigger() {
  hidTap(KEY_LEFT_CTRL);
  delay(90);
  hidTap(KEY_LEFT_CTRL);
}

// macOS: Cmd+A then Backspace to clear input
void sendClearInput() {
  Keyboard.press(KEY_LEFT_GUI);
  Keyboard.press('a');
  delay(HID_TAP_MS);
  Keyboard.releaseAll();
  delay(40);
  hidTap(KEY_BACKSPACE);
}

#endif
