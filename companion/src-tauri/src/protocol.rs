//! Protocol message types and parsing for board ↔ companion communication.

use serde::{Deserialize, Serialize};

pub const PROTOCOL_VERSION: u8 = 1;
pub const COMPANION_VERSION: &str = "0.1.0";

// --- Outgoing (Companion → Board) ---

pub fn hello_payload() -> String {
    format!(
        r#"{{"type":"hello","protocol":{},"client":"companion","version":"{}"}}"#,
        PROTOCOL_VERSION, COMPANION_VERSION
    )
}

pub fn ping_payload() -> String {
    format!(r#"{{"type":"ping","protocol":{}}}"#, PROTOCOL_VERSION)
}

// --- Incoming (Board → Companion) ---

/// Parsed board message variants
#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(tag = "type")]
pub enum BoardMessage {
    #[serde(rename = "hello_ack")]
    HelloAck {
        protocol: Option<u8>,
        fw: Option<String>,
        capabilities: Option<Vec<String>>,
    },
    #[serde(rename = "pong")]
    Pong {
        protocol: Option<u8>,
    },
    #[serde(rename = "button_event")]
    ButtonEvent {
        key: String,
        action: String,
        held_ms: Option<u64>,
        selected_agent: Option<u8>,
        companion_online: Option<bool>,
        voice_recording: Option<bool>,
        voice_editing: Option<bool>,
        voice_intent: Option<String>,
    },
    #[serde(rename = "pair_ack")]
    PairAck {
        ok: bool,
        token: Option<String>,
        reason: Option<String>,
    },
    #[serde(rename = "auth_ack")]
    AuthAck {
        ok: bool,
    },
    #[serde(rename = "unpair_ack")]
    UnpairAck {
        ok: bool,
    },
    #[serde(rename = "agent_state")]
    AgentState {
        agent_name: String,
        state: String,
        session_id: Option<String>,
        cwd: Option<String>,
    },
    #[serde(other)]
    Unknown,
}

/// A single agent slot state (mirrors the board's AgentSlot)
#[derive(Debug, Clone, Serialize, Deserialize, Default)]
pub struct AgentSlot {
    pub name: String,
    pub state: String,  // "idle", "running", "error"
    pub cwd: String,
    pub occupied: bool,
}

/// All 4 agent slots
pub const AGENT_COUNT: usize = 4;

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct AgentSlots {
    pub slots: [AgentSlot; AGENT_COUNT],
    pub selected: u8,
}

/// Device info extracted from hello_ack
#[derive(Debug, Clone, Serialize, Deserialize, Default)]
pub struct DeviceInfo {
    pub firmware_version: String,
    pub protocol: u8,
    pub capabilities: Vec<String>,
    pub connected_since: Option<u64>, // timestamp ms
}

/// Board state derived from button_events
#[derive(Debug, Clone, Serialize, Deserialize, Default)]
pub struct BoardState {
    pub selected_agent: u8,
    pub voice_recording: bool,
    pub voice_editing: bool,
    pub last_button: String,
    pub last_action: String,
    pub last_intent: String,
}

/// Try to parse a JSONL line from the board into a typed message.
pub fn parse_board_message(line: &str) -> Option<BoardMessage> {
    serde_json::from_str(line).ok()
}
