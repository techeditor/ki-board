import { useEffect, useState } from "react";
import { invoke } from "@tauri-apps/api/core";
import { listen } from "@tauri-apps/api/event";
import "./App.css";

interface DeviceStatus {
  connected: boolean;
  port: string | null;
}

interface LogEntry {
  time: string;
  direction: "in" | "out" | "sys";
  text: string;
}

function App() {
  const [status, setStatus] = useState<DeviceStatus>({ connected: false, port: null });
  const [logs, setLogs] = useState<LogEntry[]>([]);
  const [osPlatform, setOsPlatform] = useState<"macos" | "windows">("windows");

  const addLog = (direction: LogEntry["direction"], text: string) => {
    const time = new Date().toLocaleTimeString("en-US", { hour12: false });
    setLogs((prev) => [...prev.slice(-99), { time, direction, text }]);
  };

  useEffect(() => {
    // Get initial status
    invoke<DeviceStatus>("get_device_status").then(setStatus);

    // Listen for board connection status changes
    const unlistenStatus = listen<DeviceStatus>("board-status", (event) => {
      setStatus(event.payload);
      addLog("sys", event.payload.connected
        ? `Connected: ${event.payload.port}`
        : "Disconnected");
    });

    // Listen for messages from board
    const unlistenMsg = listen<string>("board-message", (event) => {
      addLog("in", event.payload);
    });

    return () => {
      unlistenStatus.then((fn) => fn());
      unlistenMsg.then((fn) => fn());
    };
  }, []);

  const sendCommand = async (cmd: object) => {
    const json = JSON.stringify(cmd);
    try {
      await invoke("send_to_board", { message: json });
      addLog("out", json);
    } catch (e) {
      addLog("sys", `Send failed: ${e}`);
    }
  };

  const handleSetPlatform = (platform: "macos" | "windows") => {
    setOsPlatform(platform);
    sendCommand({ type: "set_os_platform", platform });
  };

  return (
    <main className="app">
      {/* Header */}
      <header className="header">
        <h1>Kiro Keyboard</h1>
        <div className={`status-dot ${status.connected ? "online" : "offline"}`} />
      </header>

      {/* Connection Info */}
      <section className="card">
        <div className="card-title">Device</div>
        <div className="card-body">
          <span className={`badge ${status.connected ? "badge-green" : "badge-red"}`}>
            {status.connected ? "Connected" : "Disconnected"}
          </span>
          {status.port && <span className="port-name">{status.port}</span>}
        </div>
      </section>

      {/* OS Platform Switch */}
      <section className="card">
        <div className="card-title">OS Platform</div>
        <div className="card-body btn-group">
          <button
            className={`btn ${osPlatform === "macos" ? "btn-active" : ""}`}
            onClick={() => handleSetPlatform("macos")}
          >
            macOS
          </button>
          <button
            className={`btn ${osPlatform === "windows" ? "btn-active" : ""}`}
            onClick={() => handleSetPlatform("windows")}
          >
            Windows
          </button>
        </div>
      </section>

      {/* Quick Actions */}
      <section className="card">
        <div className="card-title">Quick Actions</div>
        <div className="card-body btn-group">
          <button className="btn" onClick={() => sendCommand({ type: "ping", protocol: 1 })}>
            Ping
          </button>
          <button className="btn" onClick={() => sendCommand({ type: "set_hid_mode", mode: "usb" })}>
            HID: USB
          </button>
          <button className="btn" onClick={() => sendCommand({ type: "set_hid_mode", mode: "ble" })}>
            HID: BLE
          </button>
        </div>
      </section>

      {/* Terminal / Agents */}
      <section className="card">
        <div className="card-title">Terminal Agents</div>
        <div className="card-body btn-group" style={{ flexDirection: "column", gap: "8px" }}>
          <button
            className="btn btn-launch"
            onClick={async () => {
              try {
                await invoke("launch_agents");
                addLog("sys", "Launching 4 agents in Windows Terminal...");
              } catch (e) {
                addLog("sys", `Launch failed: ${e}`);
              }
            }}
          >
            Launch 4 Agents (2x2)
          </button>
          <div className="pane-grid">
            <button className="btn btn-pane" onClick={() => invoke("focus_pane", { direction: "first" })}>
              ◤ planner
            </button>
            <button className="btn btn-pane" onClick={() => invoke("focus_pane", { direction: "right" })}>
              ◥ reviewer
            </button>
            <button className="btn btn-pane" onClick={() => invoke("focus_pane", { direction: "down" })}>
              ◣ coder
            </button>
            <button className="btn btn-pane" onClick={() => invoke("focus_pane", { direction: "nextInOrder" })}>
              ◢ runner
            </button>
          </div>
        </div>
      </section>

      {/* Log */}
      <section className="card log-card">
        <div className="card-title">
          Log
          <button className="btn-small" onClick={() => setLogs([])}>Clear</button>
        </div>
        <div className="log-body">
          {logs.length === 0 && <div className="log-empty">No messages yet</div>}
          {logs.map((entry, i) => (
            <div key={i} className={`log-entry log-${entry.direction}`}>
              <span className="log-time">{entry.time}</span>
              <span className="log-dir">
                {entry.direction === "in" ? "◀" : entry.direction === "out" ? "▶" : "●"}
              </span>
              <span className="log-text">{entry.text}</span>
            </div>
          ))}
        </div>
      </section>
    </main>
  );
}

export default App;
