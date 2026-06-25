//! USB CDC Serial transport — auto-discovers the ki-board by VID/PID,
//! maintains a persistent connection, and provides send/receive JSONL.

use serialport::{SerialPort, SerialPortType};
use std::io::Write;
use std::sync::{Arc, Mutex};
use std::time::Duration;

/// VID:PID for ESP32-S3 native USB CDC
const BOARD_VID: u16 = 0x303A;
const BOARD_PID: u16 = 0x1001;

/// Find the ki-board CDC serial port by VID/PID.
pub fn find_board_port() -> Option<String> {
    let ports = serialport::available_ports().ok()?;
    for port in ports {
        if let SerialPortType::UsbPort(usb) = &port.port_type {
            if usb.vid == BOARD_VID && usb.pid == BOARD_PID {
                return Some(port.port_name.clone());
            }
        }
    }
    None
}

/// Shared serial port handle (thread-safe).
pub type SharedPort = Arc<Mutex<Option<Box<dyn SerialPort>>>>;

/// Open the board serial port. Returns a shared handle.
/// NOTE: DTR/RTS must be disabled to prevent triggering ESP32-S3 reset.
pub fn open_port(port_name: &str) -> Result<Box<dyn SerialPort>, String> {
    let mut port = serialport::new(port_name, 115200)
        .timeout(Duration::from_millis(1000))
        .open()
        .map_err(|e| format!("Failed to open {}: {}", port_name, e))?;

    // Disable DTR and RTS to prevent board reset
    port.write_data_terminal_ready(false)
        .map_err(|e| format!("Failed to set DTR: {}", e))?;
    port.write_request_to_send(false)
        .map_err(|e| format!("Failed to set RTS: {}", e))?;

    Ok(port)
}

/// Send a JSONL line to the board (appends \n).
pub fn send_line(port: &SharedPort, line: &str) -> Result<(), String> {
    let mut guard = port.lock().map_err(|e| e.to_string())?;
    if let Some(ref mut p) = *guard {
        let msg = format!("{}\n", line);
        p.write_all(msg.as_bytes())
            .map_err(|e| format!("Write error: {}", e))?;
        p.flush().map_err(|e| format!("Flush error: {}", e))?;
        Ok(())
    } else {
        Err("Port not open".into())
    }
}
