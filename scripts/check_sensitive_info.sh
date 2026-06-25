#!/bin/bash
# check_sensitive_info.sh — Pre-commit sensitive info detection
# Usage: Run before git commit to scan staged files for secrets/credentials.
# Exit 0 = clean, Exit 1 = sensitive info found (blocks commit).

set -euo pipefail

RED='\033[0;31m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

# Patterns to detect (case-insensitive grep -iE)
PATTERNS=(
    # WiFi credentials
    'wifi_password\s*='
    'wifi_ssid\s*='
    'ssid\s*=\s*"[^"]+"'
    # Generic secrets/keys
    'password\s*=\s*"[^"]+"'
    'secret\s*=\s*"[^"]+"'
    'api[_-]?key\s*=\s*"[^"]+"'
    'token\s*=\s*"[^"]+"'
    'private[_-]?key'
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

# Files to always skip
SKIP_EXTENSIONS=(
    '\.bin$'
    '\.elf$'
    '\.hex$'
    '\.png$'
    '\.jpg$'
    '\.gif$'
    '\.mp4$'
    '\.pdf$'
)

# Build combined pattern
COMBINED_PATTERN=$(IFS='|'; echo "${PATTERNS[*]}")

# Build skip pattern
SKIP_PATTERN=$(IFS='|'; echo "${SKIP_EXTENSIONS[*]}")

FOUND=0

echo "Scanning staged files for sensitive information..."
echo ""

# Get list of staged files (only added/modified, not deleted)
STAGED_FILES=$(git diff --cached --name-only --diff-filter=ACM 2>/dev/null || true)

if [ -z "$STAGED_FILES" ]; then
    echo "No staged files to check."
    exit 0
fi

while IFS= read -r file; do
    # Skip binary/media files
    if echo "$file" | grep -qE "$SKIP_PATTERN"; then
        continue
    fi

    # Skip if file doesn't exist (shouldn't happen with ACM filter, but safe)
    if [ ! -f "$file" ]; then
        continue
    fi

    # Check file content from staging area
    MATCHES=$(git show ":$file" 2>/dev/null | grep -inE "$COMBINED_PATTERN" || true)

    if [ -n "$MATCHES" ]; then
        echo -e "${RED}[!] Potential sensitive info in: $file${NC}"
        echo "$MATCHES" | head -5 | while IFS= read -r line; do
            echo -e "    ${YELLOW}$line${NC}"
        done
        MATCH_COUNT=$(echo "$MATCHES" | wc -l)
        if [ "$MATCH_COUNT" -gt 5 ]; then
            echo "    ... and $((MATCH_COUNT - 5)) more matches"
        fi
        echo ""
        FOUND=1
    fi
done <<< "$STAGED_FILES"

if [ "$FOUND" -eq 1 ]; then
    echo -e "${RED}======================================${NC}"
    echo -e "${RED} Sensitive info detected! Commit blocked.${NC}"
    echo -e "${RED}======================================${NC}"
    echo ""
    echo "Options:"
    echo "  1. Remove the sensitive data and re-stage"
    echo "  2. Move secrets to .env or NVS (not tracked by git)"
    echo "  3. If false positive, use: git commit --no-verify"
    exit 1
else
    echo "No sensitive information detected. OK to commit."
    exit 0
fi
