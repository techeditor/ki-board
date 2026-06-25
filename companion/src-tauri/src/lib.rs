//! Kiro Keyboard Companion — Tauri 2.0 desktop app
//!
//! MVP features:
//! - Auto-discover ki-board USB CDC serial port (VID 0x303A, PID 0x1001)
//! - Maintain persistent serial connection with heartbeat
//! - HTTP server on 127.0.0.1:47218/hook to receive Kiro hook events
//! - Forward hook events to board via serial JSONL
//! - Expose device status to frontend via Tauri commands
//! - System tray with connection indicator

mod hook_server;
mod serial_transport;
mod terminal;

use serial_transport::{find_board_port, open_port, send_line, SharedPort};
use std::io::BufRead;
use std::sync::{Arc, Mutex};
use std::time::Duration;
use tauri::{
    menu::{Menu, MenuItem},
    tray::TrayIconBuilder,
    Emitter, Manager,
};
use tokio::sync::mpsc;

/// Application state shared across Tauri commands and background tasks.
struct AppState {
    port: SharedPort,
    port_name: Mutex<Option<String>>,
    connected: Mutex<bool>,
}

// --- Tauri Commands ---

#[tauri::command]
fn get_device_status(state: tauri::State<'_, Arc<AppState>>) -> serde_json::Value {
    let connected = *state.connected.lock().unwrap();
    let port_name = state.port_name.lock().unwrap().clone();
    serde_json::json!({
        "connected": connected,
        "port": port_name,
    })
}

#[tauri::command]
fn send_to_board(state: tauri::State<'_, Arc<AppState>>, message: String) -> Result<(), String> {
    send_line(&state.port, &message)
}

#[tauri::command]
fn launch_agents(app_handle: tauri::AppHandle) -> Result<(), String> {
    // Determine project root directory
    let exe_dir = std::env::current_exe()
        .ok()
        .and_then(|p| p.parent().map(|p| p.to_path_buf()))
        .unwrap_or_default();

    // In dev mode, exe is in target/debug, project root is ../../
    // In production, exe could be anywhere — use cwd or exe's grandparent
    let project_dir = std::env::current_dir().unwrap_or(exe_dir);
    let project_str = project_dir.to_string_lossy().to_string();

    std::thread::spawn(move || {
        if let Err(e) = terminal::launch_agents(&project_str) {
            tracing::error!("Failed to launch agents: {}", e);
        }
    });
    Ok(())
}

#[tauri::command]
fn focus_pane(direction: String) -> Result<(), String> {
    terminal::focus_pane(&direction)
}

// --- Background tasks ---

/// Serial connection manager: auto-discovers, connects, reads lines, reconnects.
async fn serial_manager(
    state: Arc<AppState>,
    app_handle: tauri::AppHandle,
) {
    loop {
        // Try to find and connect to the board
        if let Some(port_name) = find_board_port() {
            match open_port(&port_name) {
                Ok(port) => {
                    tracing::info!("Connected to board on {}", port_name);

                    // Store a clone for writing
                    let write_port = port.try_clone().ok();
                    *state.port.lock().unwrap() = write_port;
                    *state.port_name.lock().unwrap() = Some(port_name.clone());
                    *state.connected.lock().unwrap() = true;

                    // Emit connection event to frontend
                    let _ = app_handle.emit("board-status", serde_json::json!({
                        "connected": true,
                        "port": &port_name,
                    }));

                    // Send hello handshake
                    let hello = r#"{"type":"hello","protocol":1,"client":"companion","version":"0.1.0"}"#;
                    let _ = send_line(&state.port, hello);

                    // Read loop — forward board messages to frontend
                    let reader = std::io::BufReader::new(port);
                    for line in reader.lines() {
                        match line {
                            Ok(l) if !l.is_empty() => {
                                let _ = app_handle.emit("board-message", &l);
                            }
                            Err(e) => {
                                // Timeout is normal (non-blocking read), only break on real errors
                                if e.kind() == std::io::ErrorKind::TimedOut {
                                    continue;
                                }
                                break; // actual disconnect
                            }
                            _ => {}
                        }
                    }

                    // Disconnected
                    tracing::warn!("Board disconnected from {}", port_name);
                    *state.port.lock().unwrap() = None;
                    *state.port_name.lock().unwrap() = None;
                    *state.connected.lock().unwrap() = false;

                    let _ = app_handle.emit("board-status", serde_json::json!({
                        "connected": false,
                        "port": serde_json::Value::Null,
                    }));
                }
                Err(e) => {
                    tracing::debug!("Cannot open port: {}", e);
                }
            }
        }

        // Wait before retry
        tokio::time::sleep(Duration::from_secs(2)).await;
    }
}

/// Hook forwarder: receives hook payloads from HTTP server and sends to board.
async fn hook_forwarder(state: Arc<AppState>, mut rx: mpsc::UnboundedReceiver<String>) {
    while let Some(line) = rx.recv().await {
        if let Err(e) = send_line(&state.port, &line) {
            tracing::warn!("Failed to forward hook to board: {}", e);
        }
    }
}

/// Periodic heartbeat ping to keep companion-online status on board.
async fn heartbeat_task(state: Arc<AppState>) {
    loop {
        tokio::time::sleep(Duration::from_secs(5)).await;
        if *state.connected.lock().unwrap() {
            let _ = send_line(&state.port, r#"{"type":"ping","protocol":1}"#);
        }
    }
}

// --- Entry point ---

#[cfg_attr(mobile, tauri::mobile_entry_point)]
pub fn run() {
    tracing_subscriber::fmt::init();

    let state = Arc::new(AppState {
        port: Arc::new(Mutex::new(None)),
        port_name: Mutex::new(None),
        connected: Mutex::new(false),
    });

    let state_for_tauri = state.clone();

    tauri::Builder::default()
        .plugin(tauri_plugin_opener::init())
        .manage(state_for_tauri.clone())
        .invoke_handler(tauri::generate_handler![get_device_status, send_to_board, launch_agents, focus_pane])
        .setup(move |app| {
            // --- System tray ---
            let quit_item = MenuItem::with_id(app, "quit", "Quit", true, None::<&str>)?;
            let show_item = MenuItem::with_id(app, "show", "Show Window", true, None::<&str>)?;
            let menu = Menu::with_items(app, &[&show_item, &quit_item])?;

            let _tray = TrayIconBuilder::new()
                .menu(&menu)
                .tooltip("Kiro Keyboard Companion")
                .on_menu_event(|app, event| match event.id.as_ref() {
                    "quit" => {
                        app.exit(0);
                    }
                    "show" => {
                        if let Some(window) = app.get_webview_window("main") {
                            let _ = window.show();
                            let _ = window.set_focus();
                        }
                    }
                    _ => {}
                })
                .build(app)?;

            // --- Spawn background tasks ---
            let app_handle = app.handle().clone();
            let state_serial = state.clone();
            let state_hook = state.clone();
            let state_hb = state.clone();

            // Channel: hook server → serial writer
            let (tx_hook, rx_hook) = mpsc::unbounded_channel::<String>();

            tauri::async_runtime::spawn(serial_manager(state_serial, app_handle));
            tauri::async_runtime::spawn(hook_forwarder(state_hook, rx_hook));
            tauri::async_runtime::spawn(hook_server::run_hook_server(tx_hook));
            tauri::async_runtime::spawn(heartbeat_task(state_hb));

            Ok(())
        })
        .run(tauri::generate_context!())
        .expect("error while running tauri application");
}
