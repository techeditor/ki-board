//! HTTP server that receives Kiro hook events on 127.0.0.1:47218/hook
//! and forwards them to the board via serial.

use axum::{extract::State, http::StatusCode, routing::post, Json, Router};
use serde_json::Value;
use std::sync::Arc;
use tokio::sync::mpsc;

/// Channel sender for forwarding hook payloads to the serial writer task.
pub type HookSender = mpsc::UnboundedSender<String>;

/// Start the hook HTTP server. Returns when the server shuts down.
pub async fn run_hook_server(tx: HookSender) {
    let app = Router::new()
        .route("/hook", post(handle_hook))
        .with_state(Arc::new(tx));

    let listener = tokio::net::TcpListener::bind("127.0.0.1:47218")
        .await
        .expect("[HOOK] Failed to bind 127.0.0.1:47218");

    tracing::info!("Hook server listening on http://127.0.0.1:47218/hook");
    axum::serve(listener, app).await.ok();
}

async fn handle_hook(
    State(tx): State<Arc<HookSender>>,
    Json(payload): Json<Value>,
) -> StatusCode {
    let line = serde_json::to_string(&payload).unwrap_or_default();
    if tx.send(line).is_ok() {
        StatusCode::OK
    } else {
        StatusCode::INTERNAL_SERVER_ERROR
    }
}
