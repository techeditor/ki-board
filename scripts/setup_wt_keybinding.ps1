<#
.SYNOPSIS
    Windows Terminal keybinding setup for Kiro Keyboard

.DESCRIPTION
    Injects keybindings into Windows Terminal settings.json:
    - Alt+]      : moveFocus nextInOrder (cycle panes, required for ki-board right key)
    - Alt+1 ~ 9  : focusPane by index (direct jump to specific pane)

    Operations:
      -Install  Inject all hotkeys (default if no flag given)
      -Remove   Remove all injected hotkeys, restore original config

.EXAMPLE
    .\setup_wt_keybinding.ps1
    .\setup_wt_keybinding.ps1 -Install
    .\setup_wt_keybinding.ps1 -Remove

.NOTES
    - Auto-detects Store / Preview / Portable Windows Terminal paths
    - Backs up settings.json to settings.json.bak before modification
    - Injected entries are tagged with "__kiro_kb" for safe removal
    - Idempotent: re-running -Install won't create duplicates
#>

param(
    [switch]$Install,
    [switch]$Remove,
    [switch]$Help
)

# --- Config ---
$MARKER_KEY = "__kiro_kb"

# Build hotkey list
$HOTKEYS = @()

# Alt+] : cycle through panes in creation order (for ki-board right key)
$HOTKEYS += @{
    command = @{ action = "moveFocus"; direction = "nextInOrder" }
    keys    = "alt+]"
    $MARKER_KEY = $true
}

# Alt+1 ~ Alt+9 : direct jump to pane by index
for ($i = 0; $i -lt 9; $i++) {
    $HOTKEYS += @{
        command = @{ action = "focusPane"; id = $i }
        keys    = "alt+$($i + 1)"
        $MARKER_KEY = $true
    }
}

# --- Functions ---

function Find-WTSettingsPath {
    $candidates = @(
        (Join-Path $env:LOCALAPPDATA "Packages\Microsoft.WindowsTerminal_8wekyb3d8bbwe\LocalState\settings.json"),
        (Join-Path $env:LOCALAPPDATA "Packages\Microsoft.WindowsTerminalPreview_8wekyb3d8bbwe\LocalState\settings.json"),
        (Join-Path $env:LOCALAPPDATA "Microsoft\Windows Terminal\settings.json")
    )
    foreach ($path in $candidates) {
        if (Test-Path $path) { return $path }
    }
    return $null
}

function Backup-Settings([string]$path) {
    Copy-Item -Path $path -Destination "$path.bak" -Force
    Write-Host "[OK] Backed up to: $path.bak" -ForegroundColor Green
}

function Read-SettingsJson([string]$path) {
    $raw = Get-Content -Path $path -Raw -Encoding UTF8
    $cleaned = $raw -replace '(?m)^\s*//.*$', '' -replace '(?<=,)\s*//[^\n]*', ''
    try {
        return $cleaned | ConvertFrom-Json
    }
    catch {
        Write-Host "[ERROR] Failed to parse settings.json: $_" -ForegroundColor Red
        Write-Host "        Check JSON syntax or restore from .bak" -ForegroundColor Yellow
        exit 1
    }
}

function Save-SettingsJson([string]$path, $obj) {
    $jsonStr = $obj | ConvertTo-Json -Depth 20
    [System.IO.File]::WriteAllText($path, $jsonStr, [System.Text.UTF8Encoding]::new($false))
    Write-Host "[OK] Saved: $path" -ForegroundColor Green
}

function Install-Hotkeys([string]$path) {
    $settings = Read-SettingsJson $path

    if (-not $settings.PSObject.Properties['actions']) {
        $settings | Add-Member -NotePropertyName 'actions' -NotePropertyValue @()
    }

    # Remove existing tagged entries (idempotent re-install)
    $existing = @($settings.actions | Where-Object { -not ($_.PSObject.Properties[$MARKER_KEY]) })
    $settings.actions = $existing + $HOTKEYS

    Save-SettingsJson $path $settings
    Write-Host ""
    Write-Host "[DONE] Injected keybindings:" -ForegroundColor Cyan
    Write-Host "  Alt+]      Cycle panes (nextInOrder) - for ki-board right key"
    Write-Host "  Alt+1 ~ 9  Direct jump to pane by index"
    Write-Host ""
    Write-Host "Restart Windows Terminal for changes to take effect." -ForegroundColor Yellow
}

function Remove-Hotkeys([string]$path) {
    $settings = Read-SettingsJson $path

    if (-not $settings.PSObject.Properties['actions']) {
        Write-Host "[INFO] No actions array, nothing to clean" -ForegroundColor Yellow
        return
    }

    $before = $settings.actions.Count
    $cleaned = @($settings.actions | Where-Object { -not ($_.PSObject.Properties[$MARKER_KEY]) })
    $removed = $before - $cleaned.Count

    if ($removed -eq 0) {
        Write-Host "[INFO] No injected hotkeys found, already clean" -ForegroundColor Yellow
        return
    }

    $settings.actions = $cleaned
    Save-SettingsJson $path $settings
    Write-Host "[DONE] Removed $removed keybindings, config restored" -ForegroundColor Cyan
}

# --- Main ---

if ($Help) {
    Write-Host ""
    Write-Host "Kiro Keyboard - Windows Terminal Keybinding Setup" -ForegroundColor Cyan
    Write-Host "=================================================" -ForegroundColor Cyan
    Write-Host ""
    Write-Host "Usage:"
    Write-Host "  .\setup_wt_keybinding.ps1            Install all hotkeys (default)"
    Write-Host "  .\setup_wt_keybinding.ps1 -Install   Same as above"
    Write-Host "  .\setup_wt_keybinding.ps1 -Remove    Remove hotkeys, restore config"
    Write-Host "  .\setup_wt_keybinding.ps1 -Help      Show this help"
    Write-Host ""
    Write-Host "Hotkeys installed:"
    Write-Host "  Alt+]      Cycle panes in creation order (ki-board right key)"
    Write-Host "  Alt+1      Focus pane #0 (first created)"
    Write-Host "  Alt+2      Focus pane #1"
    Write-Host "  ...        up to Alt+9 for pane #8"
    Write-Host ""
    exit 0
}

$settingsPath = Find-WTSettingsPath
if (-not $settingsPath) {
    Write-Host "[ERROR] Windows Terminal settings.json not found" -ForegroundColor Red
    Write-Host "  Checked:" -ForegroundColor Yellow
    Write-Host "    Store:    %LOCALAPPDATA%\Packages\Microsoft.WindowsTerminal_*\LocalState\"
    Write-Host "    Preview:  %LOCALAPPDATA%\Packages\Microsoft.WindowsTerminalPreview_*\LocalState\"
    Write-Host "    Portable: %LOCALAPPDATA%\Microsoft\Windows Terminal\"
    exit 1
}

Write-Host "[INFO] Found: $settingsPath" -ForegroundColor Gray
Backup-Settings $settingsPath

if ($Remove) {
    Remove-Hotkeys $settingsPath
} else {
    # Default action is Install
    Install-Hotkeys $settingsPath
}
