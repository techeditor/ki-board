//! Windows Terminal integration — launch agents in 2x2 grid and switch panes.
//! Uses a single wt.exe invocation with semicolons, matching the official docs.

use std::process::Command;

/// Launch 4 Kiro CLI agents in a 2x2 Windows Terminal layout.
/// Uses a single wt.exe call with all pane commands chained by semicolons.
///
/// Based on: https://stackoverflow.com/questions/61878143
/// Correct approach: `wt new-tab ... ; split-pane ... ; move-focus ... ; split-pane ...`
///
/// Layout:
/// ```text
/// ┌──────────┬──────────┐
/// │ planner  │ reviewer │
/// ├──────────┼──────────┤
/// │  coder   │  runner  │
/// └──────────┴──────────┘
/// ```
pub fn launch_agents(project_dir: &str) -> Result<(), String> {
    tracing::info!("Launching 4 agents, project_dir={}", project_dir);

    // wt.exe uses `;` as action separator in its OWN argument parsing.
    // We must NOT use cmd /c (which interprets `;` as its own separator).
    // Instead, call wt.exe directly and pass all args as a single raw command line.
    // WT internal tree traversal (nextInOrder) is depth-first.
    // To get cycle: top-left -> top-right -> bottom-left -> bottom-right
    // we split horizontally first (top/bottom), then split each row vertically.
    //
    // Layout:
    //   top-left(planner)   top-right(coder)
    //   bottom-left(runner) bottom-right(reviewer)
    let args = [
        "new-tab", "--title", "planner", "kiro-cli", "chat", "--agent", "planner", "--trust-all-tools",
        ";",
        "split-pane", "--horizontal", "--size", "0.5", "--title", "runner", "kiro-cli", "chat", "--agent", "runner", "--trust-all-tools",
        ";",
        "move-focus", "up",
        ";",
        "split-pane", "--vertical", "--size", "0.5", "--title", "coder", "kiro-cli", "chat", "--agent", "coder", "--trust-all-tools",
        ";",
        "move-focus", "down",
        ";",
        "split-pane", "--vertical", "--size", "0.5", "--title", "reviewer", "kiro-cli", "chat", "--agent", "reviewer", "--trust-all-tools",
    ];

    Command::new("wt.exe")
        .args(&args)
        .current_dir(project_dir)
        .spawn()
        .map_err(|e| format!("Failed to launch wt.exe: {}", e))?;

    tracing::info!("wt.exe launched with 4 panes");
    Ok(())
}

/// Move focus to a specific direction in Windows Terminal.
/// Valid: down, first, left, right, up, previous, nextInOrder, previousInOrder
pub fn focus_pane(direction: &str) -> Result<(), String> {
    Command::new("wt.exe")
        .args(["-w", "0", "move-focus", direction])
        .status()
        .map_err(|e| format!("wt.exe move-focus failed: {}", e))?;
    Ok(())
}

/// Focus a specific pane by its index (0-based creation order).
/// Requires Alt+1~9 keybindings installed via setup_wt_keybinding.ps1.
pub fn focus_pane_by_id(id: u32) -> Result<(), String> {
    Command::new("wt.exe")
        .args(["-w", "0", "focus-pane", "--target", &id.to_string()])
        .status()
        .map_err(|e| format!("wt.exe focus-pane failed: {}", e))?;
    Ok(())
}
