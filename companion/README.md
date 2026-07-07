# Ki-board Companion

Desktop companion app for the Ki-board shortcut keyboard hardware. Built with Tauri 2 (Rust + React/TypeScript).

## Features

- **Device Connection** — USB CDC serial auto-discovery (VID `303A:1001`) + BLE GATT dual transport
- **Voice Dictation** — Third-party ASR (Doubao/Volcengine streaming recognition) or system dictation (macOS Control double-tap / Windows `Win+H`)
- **Hook Server** — Local HTTP endpoint (`127.0.0.1:47218/hook`) receives Kiro CLI agent state events and forwards them to the board
- **Key Mapping** — Sync 3-key bindings with the board via REST protocol
- **OTA Firmware Update** — Transfer gzip firmware chunks over serial/BLE
- **BLE Pairing** — Passcode pairing + OS keychain token persistence
- **Global Shortcuts** — `Ctrl+Shift+Space` to start/stop recording, `Ctrl+Shift+.` to cancel
- **Windows Terminal Integration** — One-click launch of 4 Kiro agents in a 2x2 grid layout

## Tech Stack

| Layer | Technology |
|-------|-----------|
| Desktop Framework | Tauri 2 |
| Backend | Rust (tokio, serialport, btleplug, cpal, tokio-tungstenite) |
| Frontend | React 19 + TypeScript + Vite 7 |
| Serial | serialport 4 (ESP32-S3 CDC auto-discovery) |
| BLE | btleplug 0.11 |
| Audio Capture | cpal 0.15 + hound (WAV) |
| ASR | Doubao WebSocket streaming (bigmodel_async) |
| Hook Service | axum (HTTP POST) |
| Secure Storage | keyring (OS keychain) |

## Directory Structure

```
companion/
  src/                    # Frontend (React/TypeScript)
    main.tsx              # Main UI: device connection, voice, keys, firmware, pairing
    App.tsx               # Debug terminal: agent status 2x2 grid + log stream
    voice-overlay.ts      # Recording overlay window
    styles.css            # Main UI styles
  src-tauri/              # Backend (Rust)
    src/
      lib.rs              # Tauri commands, state management, voice recording/ASR
      protocol.rs         # Wire protocol definitions (hello/ping/auth/voice_engine/pair)
      hook_server.rs      # HTTP hook server (127.0.0.1:47218)
      terminal.rs         # Windows Terminal 2x2 agent grid launcher
      serial_transport.rs # USB CDC serial transport (standalone module)
      transport/
        mod.rs            # BoardTransport trait definition
        usb_serial.rs     # USB CDC transport implementation + port enumeration
        ble_gatt.rs       # BLE GATT transport implementation
    examples/
      ble_probe.rs        # BLE scan/connect diagnostic tool
      asr_probe.rs        # ASR WebSocket end-to-end test
      ota_flash.rs        # OTA firmware flash tool
```

## Development

### Prerequisites

- [Rust](https://rustup.rs/) (stable)
- [Node.js](https://nodejs.org/) >= 18
- Tauri 2 CLI: `cargo install tauri-cli`

### Install Dependencies

```bash
cd companion
npm install
```

### Development Mode

```bash
npm run dev
```

Tauri starts both the Vite dev server and the Rust backend with hot-reload support.

### Production Build

```bash
npm run build
```

Output bundles are located in `src-tauri/target/release/bundle/`.

### Run Examples

```bash
cd companion/src-tauri

# BLE device scanning
# Scans for nearby Ki-board BLE devices and tests GATT notification delivery.
# Use RUST_LOG=btleplug=trace for detailed BLE tracing.
cargo run --example ble_probe

# ASR voice recognition test
# Streams a WAV file through the Doubao streaming ASR and prints transcription results.
# Requires: DOUBAO_API_KEY env var set to your Volcengine API key.
# Optional env: DOUBAO_ENDPOINT, DOUBAO_RESOURCE_ID, PROBE_CHUNK_MS (default 200)
cargo run --example asr_probe -- /path/to/test.wav

# OTA firmware flash
# Sends a firmware binary to the board over BLE or USB serial.
# --firmware <path>       Path to the .bin firmware image (required)
# --transport ble|usb     Transport layer to use (default: ble)
# --port <name>           CDC serial port name (for USB transport)
# --device-id <id>        BLE device ID (for BLE transport)
cargo run --example ota_flash -- --firmware firmware.bin --transport usb
```

## Communication Protocol

The companion communicates with the board via JSONL (one JSON object per line).

> **C** = Companion (PC app), **B** = Board (ESP32-S3 hardware)

| Direction | Message Type | Description |
|-----------|-------------|-------------|
| C->B | `hello` | Handshake with protocol version |
| C->B | `ping` | Heartbeat |
| C->B | `agent_state` | Agent state push (from Kiro CLI hook) |
| C->B | `voice_state` | Voice state change (recording/transcribing/idle) |
| C->B | `voice_engine` | Inform board of current voice engine (third_party/system) |
| C->B | `auth` | BLE authentication token |
| C->B | `pair_request` | Initiate pairing |
| B->C | `hello_ack` | Handshake acknowledgment with firmware version |
| B->C | `pong` | Heartbeat response |
| B->C | `button_event` | Button event (key/action/held_ms/voice_intent) |
| B->C | `pair_code` / `pair_ok` / `pair_failed` | Pairing flow |

## Configuration

All settings are stored in `~/.ki-board/settings.json`, including serial port name, BLE device ID, ASR endpoint, voice engine selection, etc. API keys are securely stored via the system keyring.

### Platform Notes

| Platform | System Dictation Shortcut | Notes |
|----------|--------------------------|-------|
| macOS | Double-tap Control | Board sends HID Control key events directly |
| Windows | `Win+H` | Board sends HID `GUI+H` key combo to invoke Windows Voice Typing |

When voice engine is set to `"system"`, the board triggers the OS-native dictation via HID keypresses and the companion stays out of the way. When set to `"third_party"`, the companion captures audio locally and streams it to the ASR provider.

## Hook Integration

The Kiro CLI hook script (`scripts/kiro_board_hook.py`) first attempts to POST agent state to the companion's HTTP endpoint (`http://127.0.0.1:47218/hook`). If the companion is offline, the script falls back to writing directly to the board's USB CDC serial port.

## License

Private project.
