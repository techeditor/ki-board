# Ki-board Companion

PC 端伴侣程序，配合 Ki-board 快捷键盘硬件使用。基于 Tauri 2 (Rust + React/TypeScript) 构建。

## 功能

- **设备连接** — USB CDC 串口自动发现 (VID `303A:1001`) + BLE GATT 双传输层
- **语音听写** — 第三方 ASR (豆包/Volcengine 流式识别) 或系统听写 (macOS Control 双击 / Windows `Win+H`)
- **Hook 服务器** — 本地 HTTP (`127.0.0.1:47218/hook`) 接收 Kiro CLI agent 状态推送，转发到板子
- **键位配置** — 通过 REST 协议与板子同步 3 键映射
- **OTA 固件更新** — 通过串口/BLE 传输 gzip 固件分片
- **BLE 配对** — 密码配对 + 系统 keyring 持久化 token
- **全局快捷键** — `Ctrl+Shift+Space` 开始/停止录音，`Ctrl+Shift+.` 取消录音
- **Windows Terminal 集成** — 一键启动 4 个 Kiro agent 的 2x2 网格布局

## 技术栈

| 层 | 技术 |
|---|------|
| 桌面框架 | Tauri 2 |
| 后端 | Rust (tokio, serialport, btleplug, cpal, tokio-tungstenite) |
| 前端 | React 19 + TypeScript + Vite 7 |
| 串口 | serialport 4 (自动发现 ESP32-S3 CDC) |
| BLE | btleplug 0.11 |
| 音频采集 | cpal 0.15 + hound (WAV) |
| ASR | 豆包 WebSocket 流式识别 (bigmodel_async) |
| Hook 服务 | axum (HTTP POST) |
| 安全存储 | keyring (OS keychain) |

## 目录结构

```
companion/
  src/                    # 前端 (React/TypeScript)
    main.tsx              # 主界面: 设备连接、语音、键位、固件、配对
    App.tsx               # 调试终端: agent 状态四宫格 + 日志流
    voice-overlay.ts      # 录音悬浮窗
    styles.css            # 主界面样式
  src-tauri/              # 后端 (Rust)
    src/
      lib.rs              # Tauri 命令、状态管理、语音录制/ASR、连接管理
      protocol.rs         # 线协议定义 (hello/ping/auth/voice_engine/pair)
      hook_server.rs      # HTTP hook 服务器 (127.0.0.1:47218)
      terminal.rs         # Windows Terminal 2x2 agent 网格启动
      serial_transport.rs # USB CDC 串口传输 (备用独立模块)
      transport/
        mod.rs            # BoardTransport trait 定义
        usb_serial.rs     # USB CDC 传输实现 + 端口枚举
        ble_gatt.rs       # BLE GATT 传输实现
    examples/
      ble_probe.rs        # BLE 扫描/连接诊断工具
      asr_probe.rs        # ASR WebSocket 端到端测试
      ota_flash.rs        # OTA 固件刷写工具
```

## 开发环境

### 前置要求

- [Rust](https://rustup.rs/) (stable)
- [Node.js](https://nodejs.org/) >= 18
- Tauri 2 CLI: `cargo install tauri-cli`

### 安装依赖

```bash
cd companion
npm install
```

### 开发模式

```bash
npm run dev
```

Tauri 会同时启动 Vite dev server 和 Rust 后端，支持前后端热重载。

### 构建发行版

```bash
npm run build
```

产物在 `src-tauri/target/release/bundle/` 下。

### 运行示例

```bash
cd companion/src-tauri

# BLE 设备扫描
# 扫描附近的 Ki-board BLE 设备，测试 GATT 通知是否正常接收。
# 加 RUST_LOG=btleplug=trace 可看到详细 BLE 日志。
cargo run --example ble_probe

# ASR 语音识别测试
# 将 WAV 文件通过豆包流式 ASR 发送并打印识别结果。
# 必须设置环境变量: DOUBAO_API_KEY=<你的火山引擎 API Key>
# 可选环境变量: DOUBAO_ENDPOINT, DOUBAO_RESOURCE_ID, PROBE_CHUNK_MS (默认 200ms)
cargo run --example asr_probe -- /path/to/test.wav

# OTA 固件刷写
# 将固件二进制文件通过 BLE 或 USB 串口发送到板子。
# --firmware <路径>       固件 .bin 文件路径 (必填)
# --transport ble|usb     传输方式 (默认: ble)
# --port <串口名>         CDC 串口名 (USB 传输时使用)
# --device-id <id>        BLE 设备 ID (BLE 传输时使用)
cargo run --example ota_flash -- --firmware firmware.bin --transport usb
```

## 通信协议

Companion 与板子之间通过 JSONL (每行一个 JSON 对象) 通信。

> **C** = Companion (PC 端程序), **B** = Board (ESP32-S3 硬件板子)

| 方向 | 消息类型 | 说明 |
|------|---------|------|
| C->B | `hello` | 握手，携带协议版本 |
| C->B | `ping` | 心跳 |
| C->B | `agent_state` | agent 状态推送 (来自 Kiro CLI hook) |
| C->B | `voice_state` | 语音状态变更 (recording/transcribing/idle) |
| C->B | `voice_engine` | 告知板子当前语音引擎 (third_party/system) |
| C->B | `auth` | BLE 认证 token |
| C->B | `pair_request` | 发起配对 |
| B->C | `hello_ack` | 握手确认，返回固件版本 |
| B->C | `pong` | 心跳响应 |
| B->C | `button_event` | 按键事件 (key/action/held_ms/voice_intent) |
| B->C | `pair_code` / `pair_ok` / `pair_failed` | 配对流程 |

## 配置存储

所有配置保存在 `~/.ki-board/settings.json`，包含串口名、BLE 设备 ID、ASR 端点、语音引擎选择等。API Key 通过系统 keyring 安全存储。

### 平台说明

| 平台 | 系统听写快捷键 | 说明 |
|------|--------------|------|
| macOS | 双击 Control | 板子直接发送 HID Control 键事件 |
| Windows | `Win+H` | 板子发送 HID `GUI+H` 组合键调用 Windows 语音输入 |

当语音引擎设为 `"system"` 时，板子通过 HID 按键触发系统原生听写，companion 不参与录音。当设为 `"third_party"` 时，companion 本地采集音频并流式发送到 ASR 服务商。

## Hook 集成

Kiro CLI 的 hook 脚本 (`scripts/kiro_board_hook.py`) 优先将 agent 状态推送到 companion 的 HTTP 端点 (`http://127.0.0.1:47218/hook`)。如果 companion 离线，脚本回退到直接写串口。

## 许可证

私有项目。
