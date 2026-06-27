#include "hid_actions.h"
#include "ble_hid.h"
#include <USB.h>
#include <Preferences.h>

static constexpr uint16_t HID_TAP_MS = 70;
static constexpr const char* NVS_NS = "kirokb";
static constexpr const char* NVS_HID_MODE = "hid_mode";
static constexpr const char* NVS_OS_PLATFORM = "os_platform";

// BLE HID key codes (from USB HID spec, used by HijelHID_BLEKeyboard)
// We define them here to avoid conflicts with USBHIDKeyboard.h's different numbering
namespace BleKey {
  static constexpr uint8_t A         = 0x04;
  static constexpr uint8_t H         = 0x0B;
  static constexpr uint8_t BACKSPACE = 0x2A;
  static constexpr uint8_t RIGHT     = 0x4F;
  static constexpr uint8_t RIGHTBRACE = 0x30;  // ] and }
}

// BLE modifier bits (from USB HID spec)
namespace BleMod {
  static constexpr uint8_t LCTRL  = 0x01;
  static constexpr uint8_t LSHIFT = 0x02;
  static constexpr uint8_t LALT   = 0x04;
  static constexpr uint8_t LGUI   = 0x08;
}

static USBHIDKeyboard UsbKb;
static HidOutputMode s_hidMode = HID_OUTPUT_USB;
static OsPlatform s_osPlatform = OS_MACOS;

// Translate Arduino USB key code (0x88+ for non-printing, 0x80-0x87 for modifiers)
// to standard USB HID key code used by BLE HID library.
static uint8_t arduinoKeyToBleKey(uint8_t k) {
  if (k >= 0x88) return k - 0x88;  // non-printing key
  if (k >= 0x80) return 0xE0 + (k - 0x80);  // modifier -> HID modifier range
  return k;  // ASCII (BLE library handles similarly)
}

// --- NVS load helpers ---

static void loadSettings() {
  Preferences prefs;
  if (prefs.begin(NVS_NS, true)) {
    s_hidMode = static_cast<HidOutputMode>(prefs.getUChar(NVS_HID_MODE, HID_OUTPUT_USB));
    s_osPlatform = static_cast<OsPlatform>(prefs.getUChar(NVS_OS_PLATFORM, OS_MACOS));
    prefs.end();
  }
}

// --- Public API ---

void hidBegin() {
  UsbKb.begin();
  USB.begin();
  loadSettings();
  Serial.printf("[HID] output: %s, os: %s\n",
                s_hidMode == HID_OUTPUT_BLE ? "BLE" : "USB",
                hidOsPlatformName());
}

// --- OS Platform ---

void hidSetOsPlatform(OsPlatform platform) {
  s_osPlatform = platform;
  Preferences prefs;
  if (prefs.begin(NVS_NS, false)) {
    prefs.putUChar(NVS_OS_PLATFORM, platform);
    prefs.end();
  }
  Serial.printf("[HID] os platform set: %s\n", hidOsPlatformName());
}

OsPlatform hidGetOsPlatform() {
  return s_osPlatform;
}

const char* hidOsPlatformName() {
  return s_osPlatform == OS_WINDOWS ? "windows" : "macos";
}

// --- HID Output Mode ---

void hidSetOutputMode(HidOutputMode mode) {
  s_hidMode = mode;
  Preferences prefs;
  if (prefs.begin(NVS_NS, false)) {
    prefs.putUChar(NVS_HID_MODE, mode);
    prefs.end();
  }
  Serial.printf("[HID] output mode set: %s\n", mode == HID_OUTPUT_BLE ? "BLE" : "USB");
}

HidOutputMode hidGetOutputMode() {
  return s_hidMode;
}

// --- Key sending (routes to USB or BLE) ---

// USB combo helper: press modifier + key, hold briefly, release all.
static void usbCombo(uint8_t modifier, uint8_t key) {
  UsbKb.press(modifier);
  UsbKb.press(key);
  delay(HID_TAP_MS);
  UsbKb.releaseAll();
}

void hidTap(uint8_t key) {
  if (s_hidMode == HID_OUTPUT_BLE) {
    bleHidSendKey(arduinoKeyToBleKey(key));
  } else {
    UsbKb.press(key);
    delay(HID_TAP_MS);
    UsbKb.releaseAll();
    delay(30);
  }
}

// --- Platform-aware actions ---

void sendDoubleControl() {
  hidTap(KEY_LEFT_CTRL);
  delay(90);
  hidTap(KEY_LEFT_CTRL);
}

void sendCommandRightBracket() {
  if (s_hidMode == HID_OUTPUT_BLE) {
    KeyAction action = {ActionType::HOTKEY, BleMod::LGUI, BleKey::RIGHTBRACE, 0, "Cmd+]"};
    bleHidSendAction(action);
  } else {
    usbCombo(KEY_LEFT_GUI, ']');
  }
}

void sendSwitchPane() {
  if (s_osPlatform == OS_WINDOWS) {
    // Windows: Alt+] to cycle panes in Windows Terminal (nextInOrder)
    // Requires user to add keybinding in WT settings.json:
    //   { "command": { "action": "moveFocus", "direction": "nextInOrder" }, "keys": "alt+]" }
    if (s_hidMode == HID_OUTPUT_BLE) {
      KeyAction action = {ActionType::HOTKEY, BleMod::LALT, BleKey::RIGHTBRACE, 0, "Alt+]"};
      bleHidSendAction(action);
    } else {
      usbCombo(KEY_LEFT_ALT, ']');
    }
  } else {
    // macOS: Cmd+] to switch split in Ghostty/iTerm (cycles automatically)
    sendCommandRightBracket();
  }
}

void sendVoiceTrigger() {
  if (s_osPlatform == OS_WINDOWS) {
    // Windows: Win+H to trigger voice typing
    if (s_hidMode == HID_OUTPUT_BLE) {
      KeyAction action = {ActionType::HOTKEY, BleMod::LGUI, BleKey::H, 0, "Win+H"};
      bleHidSendAction(action);
    } else {
      usbCombo(KEY_LEFT_GUI, 'h');
    }
  } else {
    // macOS: double-tap Control to trigger dictation
    sendDoubleControl();
  }
}

void sendClearInput() {
  if (s_osPlatform == OS_WINDOWS) {
    // Windows: Ctrl+A then Backspace
    if (s_hidMode == HID_OUTPUT_BLE) {
      KeyAction action = {ActionType::HOTKEY, BleMod::LCTRL, BleKey::A, 0, "Ctrl+A"};
      bleHidSendAction(action);
      delay(40);
      bleHidSendKey(BleKey::BACKSPACE);
    } else {
      usbCombo(KEY_LEFT_CTRL, 'a');
      delay(40);
      hidTap(KEY_BACKSPACE);
    }
  } else {
    // macOS: Cmd+A then Backspace
    if (s_hidMode == HID_OUTPUT_BLE) {
      KeyAction action = {ActionType::HOTKEY, BleMod::LGUI, BleKey::A, 0, "Cmd+A"};
      bleHidSendAction(action);
      delay(40);
      bleHidSendKey(BleKey::BACKSPACE);
    } else {
      usbCombo(KEY_LEFT_GUI, 'a');
      delay(40);
      hidTap(KEY_BACKSPACE);
    }
  }
}
