# check_sensitive_info.ps1 — Pre-commit sensitive info detection (Windows PowerShell)
# Usage: Run before git commit to scan staged files for secrets/credentials.
# Exit 0 = clean, Exit 1 = sensitive info found (blocks commit).

$ErrorActionPreference = "Stop"

# Patterns to detect (case-insensitive regex)
$Patterns = @(
    # WiFi credentials
    'wifi_password\s*='
    'wifi_ssid\s*='
    'ssid\s*=\s*"[^"]+"'
    # Generic secrets/keys
    'password\s*=\s*"[^"]+"'
    'secret\s*=\s*"[^"]+"'
    'api[_\-]?key\s*=\s*"[^"]+"'
    'token\s*=\s*"[^"]+"'
    'private[_\-]?key'
    # AWS keys
    'AKIA[0-9A-Z]{16}'
    'aws_access_key_id'
    'aws_secret_access_key'
    # Private key file headers
    '-----BEGIN\s*(RSA|EC|DSA|OPENSSH)?\s*PRIVATE KEY-----'
    # Hardcoded IPs (internal networks)
    '192\.168\.\d+\.\d+'
    '10\.\d+\.\d+\.\d+'
    # Bearer tokens
    'Bearer\s+[A-Za-z0-9\-._~+/]+=*'
)

# File extensions to skip (binary/media)
$SkipExtensions = @('.bin', '.elf', '.hex', '.png', '.jpg', '.jpeg', '.gif', '.mp4', '.pdf', '.ico', '.bmp')

# Build combined regex
$CombinedPattern = $Patterns -join '|'

$Found = $false

Write-Host "Scanning staged files for sensitive information..." -ForegroundColor Cyan
Write-Host ""

# Get list of staged files (added/modified, not deleted)
$StagedFiles = git diff --cached --name-only --diff-filter=ACM 2>$null
if (-not $StagedFiles) {
    Write-Host "No staged files to check."
    exit 0
}

foreach ($file in $StagedFiles) {
    # Skip binary/media files by extension
    $ext = [System.IO.Path]::GetExtension($file).ToLower()
    if ($SkipExtensions -contains $ext) {
        continue
    }

    # Skip if file doesn't exist
    if (-not (Test-Path $file)) {
        continue
    }

    # Get file content from staging area
    $content = git show ":$file" 2>$null
    if (-not $content) {
        continue
    }

    # Check each line for matches
    $lineNum = 0
    $matches = @()
    foreach ($line in $content -split "`n") {
        $lineNum++
        if ($line -match $CombinedPattern) {
            $matches += "    Line ${lineNum}: $($line.Trim())"
        }
    }

    if ($matches.Count -gt 0) {
        Write-Host "[!] Potential sensitive info in: $file" -ForegroundColor Red
        # Show up to 5 matches
        $show = [Math]::Min(5, $matches.Count)
        for ($i = 0; $i -lt $show; $i++) {
            Write-Host $matches[$i] -ForegroundColor Yellow
        }
        if ($matches.Count -gt 5) {
            Write-Host "    ... and $($matches.Count - 5) more matches" -ForegroundColor Yellow
        }
        Write-Host ""
        $Found = $true
    }
}

if ($Found) {
    Write-Host "======================================" -ForegroundColor Red
    Write-Host " Sensitive info detected! Commit blocked." -ForegroundColor Red
    Write-Host "======================================" -ForegroundColor Red
    Write-Host ""
    Write-Host "Options:"
    Write-Host "  1. Remove the sensitive data and re-stage"
    Write-Host "  2. Move secrets to .env or NVS (not tracked by git)"
    Write-Host "  3. If false positive, use: git commit --no-verify"
    exit 1
} else {
    Write-Host "No sensitive information detected. OK to commit." -ForegroundColor Green
    exit 0
}
