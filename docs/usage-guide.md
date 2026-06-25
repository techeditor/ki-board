# 使用指南

本文档涵盖固件烧录、Companion App 运行、日常操作的完整流程。

---

## 1. 固件编译与烧录

### 环境要求

- PlatformIO CLI（`pio` 命令可用）
- USB 数据线连接 ESP32-S3 开发板

### 编译

```bash
# macOS/Windows 通用固件（运行时切换平台）
pio run -e esp32-s3

# 焊接交换版（物理 Key1/Key3 对调的板子）
pio run -e esp32-s3-swap-key1-key3
```

### 烧录

```bash
# 自动检测 CH340 串口
pio run -e esp32-s3 --target upload

# 手动指定串口（Windows 示例）
pio run -e esp32-s3 --target upload --upload-port COM3

# macOS 示例
pio run -e esp32-s3 --target upload --upload-port /dev/cu.usbmodem5B901608471
```

> 如果烧录失败，按住 BOOT → 按一下 RST → 松开 BOOT，再重试。

---

## 2. Companion App（PC 端桌面应用）

### 功能

- 自动发现并连接 ki-board（通过 VID/PID `303A:1001`）
- 接收 Kiro hook HTTP 事件 (`127.0.0.1:47218/hook`) 并转发到板子
- 系统托盘常驻，连接状态实时显示
- OS 平台切换、HID 模式切换的图形界面
- 实时 JSONL 通信日志

### 环境要求

| 工具 | 版本 | 说明 |
|------|------|------|
| Node.js | >= 18 | 前端构建 |
| Rust | >= 1.75 | 后端编译 |
| MSVC Build Tools | 2022+ | Windows 上 Rust 编译需要 |
| Windows 11 SDK | 任意版本 | 提供 kernel32.lib 等系统库 |

### 运行

```bash
cd companion
npm install        # 首次运行
npm run tauri dev  # 开发模式（热重载）
```

> **Windows 注意**：如果报 `link.exe not found`，需要先加载 MSVC 环境：
> ```
> "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvarsall.bat" x64
> ```
> 或直接从 **Developer Command Prompt for VS** 启动。

### 构建安装包

```bash
npm run tauri build
```

产物在 `companion/src-tauri/target/release/bundle/`。

---

## 3. 串口区分

ESP32-S3 开发板暴露两个 USB 串口，用途完全不同：

| 端口 | 用途 | VID:PID | Windows 示例 | macOS 示例 |
|------|------|---------|-------------|-----------|
| CH340 烧录口 | `pio upload` 烧录固件 | `1A86:55D3` | COM3 | /dev/cu.usbmodem5B9... |
| ESP32-S3 CDC | Serial 通信 / Companion | `303A:1001` | COM4 | /dev/cu.usbmodem14C... |

> 端口号拔插后可能变化。Companion App 通过 VID/PID 自动发现，无需手动配置。

---

## 4. OS 平台切换

固件支持 macOS 和 Windows 两套快捷键，运行时切换，NVS 持久化（重启保留）。

### 通过 Companion App

界面上直接点击 **macOS** / **Windows** 按钮。

### 通过串口命令

向 CDC 串口发送 JSONL：

```json
{"type":"set_os_platform","platform":"windows"}
{"type":"set_os_platform","platform":"macos"}
```

### 平台行为对照

| 功能 | macOS | Windows |
|------|-------|---------|
| 语音输入触发 | 双击 Control | Win+H |
| 切换 Agent split | Cmd+] | Alt+→ |
| 全选清除输入 | Cmd+A → Backspace | Ctrl+A → Backspace |

---

## 5. 按键操作

### 基本操作

| 按键 | 普通状态 | 语音录入中 | 语音编辑中 |
|------|---------|-----------|-----------|
| 左键 | ESC / 打断 Agent | 停止录音 → 编辑态 | 退出编辑 |
| 中键 | 开始语音输入 | 发送输入 (Enter) | 发送输入 |
| 右键 | 切换下一个 Agent | 退格 | 退格 (长按连发) |

### 特殊手势

| 手势 | 效果 |
|------|------|
| 左键 + 右键 长按 3秒 | 进入配对模式（显示6位配对码） |
| 三键同时长按 5秒 | 重置 WiFi 配置 |
| 右键长按 5秒 | 清除当前 Agent 槽位 |

---

## 6. Kiro Hook 集成

### 方式 A：通过 Companion App（推荐）

Companion 启动后自动监听 `http://127.0.0.1:47218/hook`。

Kiro CLI hook 脚本将事件 POST 到此地址，Companion 自动转发到板子。

### 方式 B：直接写串口（无 Companion 时）

```bash
pip install pyserial
python scripts/kiro_board_hook.py --agent-name planner --serial-port COM4
```

### Hook 配置

在 `.kiro/agents/<agent>.json` 中配置（样例见 `docs/kiro-cli-hooks.example.json`）：

```json
{
  "name": "planner",
  "hooks": {
    "agentSpawn": [{ "command": "python3 scripts/kiro_board_hook.py --agent-name planner" }],
    "userPromptSubmit": [{ "command": "python3 scripts/kiro_board_hook.py --agent-name planner" }],
    "stop": [{ "command": "python3 scripts/kiro_board_hook.py --agent-name planner" }],
    "postToolUse": [{ "command": "python3 scripts/kiro_board_hook.py --agent-name planner" }]
  }
}
```

---

## 7. 常用串口命令

通过 CDC 串口或 Companion "Send" 功能发送：

| 命令 | 说明 |
|------|------|
| `{"type":"ping","protocol":1}` | 心跳测试，板子回复 pong |
| `{"type":"set_os_platform","platform":"windows"}` | 切换到 Windows 快捷键 |
| `{"type":"set_os_platform","platform":"macos"}` | 切换到 macOS 快捷键 |
| `{"type":"set_hid_mode","mode":"usb"}` | HID 输出走 USB |
| `{"type":"set_hid_mode","mode":"ble"}` | HID 输出走 BLE |
| `{"type":"voice_engine","engine":"system"}` | 使用系统语音输入 |
| `{"type":"voice_engine","engine":"third_party"}` | 使用第三方 ASR |

---

## 8. 故障排查

| 问题 | 解决方法 |
|------|---------|
| 烧录失败 "No serial data received" | 按住 BOOT → 按 RST → 松 BOOT，重试 |
| Companion 连接后立即断开 | 确保使用最新代码（已修复 DTR/RTS + 超时误判） |
| 串口被占用 | 关闭其他串口监视器（PIO Monitor、Arduino IDE 等） |
| 屏幕花屏/不亮 | 检查 SPI 接线，确认 CS 片选正确 |
| Hook 事件不显示 | 确认 Companion 运行中或 hook 脚本指向正确的 CDC 口 |
| Windows 上 cargo 找不到 link.exe | 加载 vcvarsall.bat x64 环境后再编译 |

---

## 9. Windows Terminal 窗格操作

键盘配合 Windows Terminal 的多窗格使用，实现类似 macOS Ghostty 的多 Agent split 工作流。

### 窗格管理快捷键

| 操作 | 快捷键 |
|------|--------|
| 水平拆分窗格 | `Alt+Shift+–` (减号) |
| 垂直拆分窗格 | `Alt+Shift++` (加号) |
| 切换到右侧窗格 | `Alt+→` |
| 切换到左侧窗格 | `Alt+←` |
| 切换到上方窗格 | `Alt+↑` |
| 切换到下方窗格 | `Alt+↓` |
| 关闭当前窗格 | `Ctrl+Shift+W` |
| 调整窗格大小 | `Alt+Shift+方向键` |
| 切换缩放（最大化单窗格） | `Ctrl+Shift+鼠标左键点击窗格` |

### 推荐布局（4 Agent 四象限）

```
┌───────────┬───────────┐
│  Agent 1  │  Agent 3  │
│ (planner) │ (reviewer)│
├───────────┼───────────┤
│  Agent 2  │  Agent 4  │
│  (coder)  │  (runner) │
└───────────┴───────────┘
```

创建步骤：
1. 打开 Windows Terminal
2. `Alt+Shift++` 垂直拆分 → 得到左右两栏
3. 左栏聚焦，`Alt+Shift+–` 水平拆分 → 左栏变成上下两格
4. 右栏聚焦（`Alt+→`），`Alt+Shift+–` 水平拆分 → 右栏也变成上下两格
5. 每个窗格分别启动一个 Kiro agent

### Ki-board 与 Windows Terminal 的配合

固件在 Windows 模式下，**右键**（切换 Agent）发送的是 `Alt+→`，即切换到右侧窗格。连续按右键可在各窗格间循环切换。

> 如果需要自定义窗格切换快捷键，可在 Windows Terminal 的 `settings.json` 中修改 `nextPane` / `prevPane` 的 keybinding，并相应修改固件中 `hid_actions.cpp` 的 `sendSwitchPane()` 实现。
