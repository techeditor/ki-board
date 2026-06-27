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
| 启动 agent 时短暂弹出控制台窗口 | kiro-cli 内部行为，见下方"已知问题"说明 |

---

## 9. Windows Terminal 窗格操作

键盘配合 Windows Terminal 的多窗格使用，实现多 Agent 四象限工作流。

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

### 绝对定位快捷键（Alt+N 直达窗格）

Windows Terminal 默认只支持方向键式的相对导航，不适合快速切换到指定 Agent。
使用 `scripts/wt-pane-hotkeys.ps1` 脚本可一键注入 `Alt+1~9` 绝对定位快捷键：

```powershell
# 注入快捷键（修改 Windows Terminal settings.json）
.\scripts\wt-pane-hotkeys.ps1 -Install

# 复原（移除注入的快捷键，恢复原配置）
.\scripts\wt-pane-hotkeys.ps1 -Remove
```

注入后按 `Alt+N` 直接跳转到第 N 个窗格（按创建顺序编号，从 1 开始）。

脚本特性：
- 自动检测 Store 版 / Preview 版 / 便携版 Windows Terminal 配置路径
- 修改前自动备份 `settings.json` → `settings.json.bak`
- 通过隐藏标记字段识别注入条目，不会误删用户原有快捷键
- 幂等操作，重复 `-Install` 不会产生重复条目

### 推荐布局（4 Agent 四象限）

```
┌─────────────────┬──────────────────┐
│  Alt+1: planner │  Alt+2: coder    │
│     (左上)      │     (右上)       │
├─────────────────┼──────────────────┤
│  Alt+3: runner  │  Alt+4: reviewer │
│     (左下)      │     (右下)       │
└─────────────────┴──────────────────┘
```

### 一键启动 4 个 Agent（推荐）

使用脚本自动创建 2×2 窗格并启动全部 Agent：

```powershell
# PowerShell 版
.\scripts\start_demo_agents.ps1

# 或 CMD 版
.\scripts\start_demo_agents.bat
```

脚本按以下顺序创建窗格（确保 pane ID 与 Alt+N 一一对应）：
1. `new-tab` → planner (pane 0, 左上)
2. `split-pane --vertical` → coder (pane 1, 右上)
3. `move-focus left` + `split-pane --horizontal` → runner (pane 2, 左下)
4. `move-focus right` + `split-pane --horizontal` → reviewer (pane 3, 右下)

### 手动创建步骤

如果不用一键脚本，手动创建 2×2 布局：
1. 打开 Windows Terminal
2. `Alt+Shift++` 垂直拆分 → 得到左右两栏（左=planner, 右=coder）
3. 左栏聚焦，`Alt+Shift+–` 水平拆分 → 左栏上下两格（上=planner, 下=runner）
4. 右栏聚焦（`Alt+→`），`Alt+Shift+–` 水平拆分 → 右栏上下两格（上=coder, 下=reviewer）
5. 每个窗格分别启动对应的 Kiro agent

### Ki-board 与 Windows Terminal 的配合

固件在 Windows 模式下，**右键**（切换 Agent）发送 `Alt+→`，即切换到右侧窗格。

配合绝对定位快捷键，ki-board 可以直接发送 `Alt+1~4` 跳转到指定 Agent 窗格（需在 Web 配置中设置对应按键映射）。

> 如果需要自定义窗格切换快捷键，可在 Windows Terminal 的 `settings.json` 中修改 `nextPane` / `prevPane` 的 keybinding，并相应修改固件中 `hid_actions.cpp` 的 `sendSwitchPane()` 实现。

### 已知问题：启动时短暂弹出控制台窗口（Windows）

**现象**：运行 `start_demo_agents.ps1` 启动 4 个 Agent 后，会有若干控制台窗口短暂闪现后自动关闭。

**排查过程**：
1. 用进程监控脚本抓取新 `conhost.exe` 实例，确认弹窗是 console 分配导致
2. 尝试 `pythonw` 替换 hook 中的 `python3` → 无效
3. 尝试 `hook_launcher.pyw` + `CREATE_NO_WINDOW` wrapper → 无效
4. 对照实验：用 `cmd /k echo` 替代 `kiro-cli` 启动同样的 2×2 窗格 → 无弹窗

**根因**：弹窗来自 `kiro-cli` 自身的初始化过程，与 hook 脚本无关。`kiro-cli` 在启动时内部会 spawn 子进程（推测为 LSP server、MCP server 或认证检查等），这些子进程在 Windows 上没有指定 `CREATE_NO_WINDOW` 创建标志，导致 OS 为它们分配了 `conhost.exe`（控制台宿主进程），表现为短暂的黑窗口闪烁。

**影响**：仅在 Agent 首次启动时出现（约 1-2 秒），运行过程中不会再出现。不影响功能。

**解决状态**：属于 kiro-cli 上游问题，无法从项目层面修复。等待 kiro-cli 后续版本改进子进程创建方式。


---

## 10. Windows Terminal 窗格循环切换配置

固件 Windows 模式下，**右键**（切换 Agent）发送 `Alt+]`，需要 Windows Terminal 配置对应快捷键。

**必须配置**：打开 Windows Terminal 设置 → 左下角"打开 JSON 文件"（`settings.json`），在 `actions` 数组中添加：

```json
{ "command": { "action": "moveFocus", "direction": "nextInOrder" }, "keys": "alt+]" }
```

配置后效果：`Alt+]` 按创建顺序循环切换窗格（planner → reviewer → runner → coder → planner...），与 macOS Ghostty 的 `Cmd+]` 行为一致。

### 平台快捷键对照

| 平台 | 切换快捷键 | 终端 | 行为 |
|------|-----------|------|------|
| macOS | `Cmd+]` | Ghostty / iTerm | 内置循环，无需配置 |
| Windows | `Alt+]` | Windows Terminal | 需添加上述 keybinding |
