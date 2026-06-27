import { useEffect, useRef, useState } from "react";
import { invoke } from "@tauri-apps/api/core";
import { listen } from "@tauri-apps/api/event";
import "./App.css";

interface DeviceStatus {
  connected: boolean;
  port: string | null;
}

interface DeviceInfo {
  firmware_version: string;
  protocol: number;
  capabilities: string[];
  connected_since: number | null;
}

interface BoardState {
  selected_agent: number;
  voice_recording: boolean;
  voice_editing: boolean;
  last_button: string;
  last_action: string;
  last_intent: string;
}

interface LogEntry {
  time: string;
  direction: "in" | "out" | "sys";
  text: string;
}

interface AgentSlot {
  name: string;
  state: string;
  cwd: string;
  occupied: boolean;
}

function App() {
  const [status, setStatus] = useState<DeviceStatus>({ connected: false, port: null });
  const [deviceInfo, setDeviceInfo] = useState<DeviceInfo | null>(null);
  const [boardState, setBoardState] = useState<BoardState | null>(null);
  const [agents, setAgents] = useState<AgentSlot[]>([
    { name: "", state: "idle", cwd: "", occupied: false },
    { name: "", state: "idle", cwd: "", occupied: false },
    { name: "", state: "idle", cwd: "", occupied: false },
    { name: "", state: "idle", cwd: "", occupied: false },
  ]);
  const [logs, setLogs] = useState<LogEntry[]>([]);
  const [osPlatform, setOsPlatform] = useState<"macos" | "windows">("windows");
  const [connectedAt, setConnectedAt] = useState<number | null>(null);
  const [uptime, setUptime] = useState<string>("");
  const [customCmd, setCustomCmd] = useState<string>("");
  const logEndRef = useRef<HTMLDivElement>(null);

  const addLog = (direction: LogEntry["direction"], text: string) => {
    const time = new Date().toLocaleTimeString("en-US", { hour12: false });
    setLogs((prev) => [...prev.slice(-99), { time, direction, text }]);
  };

  useEffect(() => {
    invoke<DeviceStatus>("get_device_status").then(setStatus);

    const unlistenStatus = listen<DeviceStatus>("board-status", (event) => {
      setStatus(event.payload);
      if (event.payload.connected) {
        setConnectedAt(Date.now());
      } else {
        setConnectedAt(null);
        setDeviceInfo(null);
        setBoardState(null);
      }
      addLog("sys", event.payload.connected
        ? `Connected: ${event.payload.port}`
        : "Disconnected");
    });

    const unlistenMsg = listen<string>("board-message", (event) => {
      addLog("in", event.payload);
    });

    const unlistenInfo = listen<DeviceInfo>("device-info", (event) => {
      setDeviceInfo(event.payload);
    });

    const unlistenState = listen<BoardState>("board-state", (event) => {
      setBoardState(event.payload);
    });

    const unlistenAgent = listen<{ agent_name: string; state: string; session_id?: string; cwd?: string }>(
      "agent-state",
      (event) => {
        const { agent_name, state, cwd } = event.payload;
        setAgents((prev) => {
          const updated = [...prev];
          // Fixed position mapping matching Terminal layout
          const positionMap: Record<string, number> = {
            planner: 0,   // top-left
            coder: 1,     // top-right
            runner: 2,    // bottom-left
            reviewer: 3,  // bottom-right
          };
          let idx = positionMap[agent_name];
          if (idx === undefined) {
            // Unknown agent: find by name or first empty slot
            idx = updated.findIndex((a) => a.name === agent_name);
            if (idx === -1) idx = updated.findIndex((a) => !a.occupied);
            if (idx === -1) idx = 3;
          }
          updated[idx] = {
            name: agent_name,
            state,
            cwd: cwd || "",
            occupied: true,
          };
          return updated;
        });
      }
    );

    return () => {
      unlistenStatus.then((fn) => fn());
      unlistenMsg.then((fn) => fn());
      unlistenInfo.then((fn) => fn());
      unlistenState.then((fn) => fn());
      unlistenAgent.then((fn) => fn());
    };
  }, []);

  // Uptime timer
  useEffect(() => {
    if (!connectedAt) { setUptime(""); return; }
    const interval = setInterval(() => {
      const secs = Math.floor((Date.now() - connectedAt) / 1000);
      const m = Math.floor(secs / 60);
      const s = secs % 60;
      setUptime(`${m}:${s.toString().padStart(2, "0")}`);
    }, 1000);
    return () => clearInterval(interval);
  }, [connectedAt]);

  // Auto-scroll log to bottom
  useEffect(() => {
    logEndRef.current?.scrollIntoView({ behavior: "smooth" });
  }, [logs]);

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

  const voiceLabel = boardState?.voice_recording ? "REC" :
    boardState?.voice_editing ? "EDIT" : "IDLE";

  const voiceColor = boardState?.voice_recording ? "badge-red" :
    boardState?.voice_editing ? "badge-yellow" : "badge-dim";

  return (
    <main className="app">
      {/* Header + Device Status */}
      <header className="header">
        <h1>Kiro Keyboard</h1>
        <div className="header-right">
          <span className={`badge ${status.connected ? "badge-green" : "badge-red"}`}>
            {status.connected ? "Connected" : "Disconnected"}
          </span>
          {status.port && <span className="port-name">{status.port}</span>}
          {deviceInfo && <span className="port-name">v{deviceInfo.firmware_version}</span>}
          {uptime && <span className="port-name">{uptime}</span>}
        </div>
      </header>

      {/* Board State */}
      {boardState && (
        <section className="card">
          <div className="card-title">Board State</div>
          <div className="card-body state-row">
            <div className="state-item">
              <span className="state-label">Agent</span>
              <span className="state-value">{boardState.selected_agent + 1}</span>
            </div>
            <div className="state-item">
              <span className="state-label">Voice</span>
              <span className={`badge ${voiceColor}`}>{voiceLabel}</span>
            </div>
            <div className="state-item">
              <span className="state-label">OS</span>
              <span className="state-value">{osPlatform === "windows" ? "Win" : "Mac"}</span>
            </div>
            <div className="state-item">
              <span className="state-label">Last</span>
              <span className="state-value">{boardState.last_button} {boardState.last_action}</span>
            </div>
            {boardState.last_intent && (
              <div className="state-item">
                <span className="state-label">Intent</span>
                <span className="state-value">{boardState.last_intent}</span>
              </div>
            )}
          </div>
        </section>
      )}

      {/* Agents + Terminal (side by side) */}
      <div className="card-row">
        <section className="card card-half">
          <div className="card-title">Agents</div>
          <div className="agent-grid">
            {agents.map((agent, i) => {
              const isSelected = boardState?.selected_agent === i;
              const stateColor = agent.state === "running" ? "agent-running" :
                agent.state === "error" ? "agent-error" : "agent-idle";
              return (
                <div key={i} className={`agent-tile ${isSelected ? "agent-selected" : ""}`}>
                  <span className="agent-name">{agent.occupied ? agent.name : "—"}</span>
                  <span className={`agent-state ${stateColor}`}>
                    {agent.occupied ? agent.state : "empty"}
                  </span>
                  {agent.cwd && (
                    <span className="agent-cwd">{agent.cwd.split(/[/\\]/).pop()}</span>
                  )}
                </div>
              );
            })}
          </div>
        </section>

        <section className="card card-half">
          <div className="card-title">Terminal</div>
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
              Launch 4 Agents
            </button>
            <div className="pane-grid">
              <button className="btn btn-pane" onClick={() => invoke("focus_pane_by_id", { id: 0 })}>
                ◤ planner
              </button>
              <button className="btn btn-pane" onClick={() => invoke("focus_pane_by_id", { id: 2 })}>
                ◥ coder
              </button>
              <button className="btn btn-pane" onClick={() => invoke("focus_pane_by_id", { id: 1 })}>
                ◣ runner
              </button>
              <button className="btn btn-pane" onClick={() => invoke("focus_pane_by_id", { id: 3 })}>
                ◢ reviewer
              </button>
            </div>
          </div>
        </section>
      </div>

      {/* OS Platform + Voice Engine (side by side) */}
      <div className="card-row">
        <section className="card card-half">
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

        <section className="card card-half">
          <div className="card-title">Voice Engine</div>
          <div className="card-body btn-group">
            <button
              className="btn"
              onClick={() => sendCommand({ type: "voice_engine", engine: "system" })}
            >
              System
            </button>
            <button
              className="btn"
              onClick={() => sendCommand({ type: "voice_engine", engine: "third_party" })}
            >
              3rd Party
            </button>
          </div>
        </section>
      </div>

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
        <form className="send-form" onSubmit={(e) => {
          e.preventDefault();
          if (customCmd.trim()) {
            invoke("send_to_board", { message: customCmd }).then(() => {
              addLog("out", customCmd);
              setCustomCmd("");
            }).catch((err) => addLog("sys", `Send failed: ${err}`));
          }
        }}>
          <input
            className="send-input"
            value={customCmd}
            onChange={(e) => setCustomCmd(e.target.value)}
            placeholder='{"type":"ping","protocol":1}'
          />
          <button type="submit" className="btn">Send</button>
        </form>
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
          <div ref={logEndRef} />
        </div>
      </section>
    </main>
  );
}

export default App;
