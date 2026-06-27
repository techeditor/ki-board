# Start 4 Kiro agents in Windows Terminal (2x2 grid layout)
# Layout:   planner(top-left)  coder(top-right)
#           runner(bottom-left) reviewer(bottom-right)
# Cycle:    planner -> coder -> runner -> reviewer
#
# Strategy: split into top/bottom first, then split each row into left/right.
# This makes WT's tree traversal go: top-left -> top-right -> bottom-left -> bottom-right.

$ProjectDir = (Resolve-Path "$PSScriptRoot\..").Path
Write-Host "Starting 4 Kiro agents in Windows Terminal..." -ForegroundColor Cyan
Set-Location $ProjectDir

cmd /c "wt.exe new-tab --title planner kiro-cli chat --agent planner --trust-all-tools ; split-pane --horizontal --size 0.5 --title runner kiro-cli chat --agent runner --trust-all-tools ; move-focus up ; split-pane --vertical --size 0.5 --title coder kiro-cli chat --agent coder --trust-all-tools ; move-focus down ; split-pane --vertical --size 0.5 --title reviewer kiro-cli chat --agent reviewer --trust-all-tools"

Write-Host "Done. Use ki-board right key (Alt+]) to cycle: planner -> coder -> runner -> reviewer" -ForegroundColor Green
