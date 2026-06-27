//! HTTP server that receives Kiro hook events on 127.0.0.1:47218/hook
//! and forwards them to the board via serial + emits to frontend.

use axum::{extract::State, http::StatusCode, routing::post, Json, Router};
use serde_json::Value;
use std::sync::Arc;
use tauri::Emitter;
use tokio::sync::mpsc;

/// Channel sender for forwarding hook payloads to the serial writer task.
pub type HookSender = mpsc::UnboundedSender<String>;

struct HookState {
    tx: HookSender,
    app_handle: tauri::AppHandle,
}

/// Start the hook HTTP server. Returns when the server shuts down.
pub async fn run_hook_server(tx: HookSender, app_handle: tauri::AppHandle) {
    let state = Arc::new(HookState { tx, app_handle });

    let app = Router::new()
        .route("/hook", post(handle_hook))
        .with_state(state);

    let listener = tokio::net::TcpListener::bind("127.0.0.1:47218")
        .await
        .expect("[HOOK] Failed to bind 127.0.0.1:47218");

    tracing::info!("Hook server listening on http://127.0.0.1:47218/hook");
    axum::serve(listener, app).await.ok();
}

async fn handle_hook(
    State(state): State<Arc<HookState>>,
    Json(payload): Json<Value>,
) -> StatusCode {
    let line = serde_json::to_string(&payload).unwrap_or_default();

    // Emit agent_state to frontend for immediate UI update
    if payload.get("type").and_then(|v| v.as_str()) == Some("agent_state") {
        let _ = state.app_handle.emit("agent-state", &payload);
    }

    // Forward to board via serial
    if state.tx.send(line).is_ok() {
        StatusCode::OK
    } else {
        StatusCode::INTERNAL_SERVER_ERROR
    }
}
