# Start 4 Kiro agents in Windows Terminal (2x2 grid layout)
# Layout: planner(top-left) reviewer(top-right) coder(bottom-left) runner(bottom-right)

$ProjectDir = (Resolve-Path "$PSScriptRoot\..").Path

Write-Host "Starting 4 Kiro agents in Windows Terminal..." -ForegroundColor Cyan

# Change to project root so wt inherits the working directory
Set-Location $ProjectDir

cmd /c "wt.exe new-tab --title planner kiro-cli chat --agent planner --trust-all-tools ; split-pane --vertical --size 0.5 --title reviewer kiro-cli chat --agent reviewer --trust-all-tools ; move-focus left ; split-pane --horizontal --size 0.5 --title coder kiro-cli chat --agent coder --trust-all-tools ; move-focus right ; split-pane --horizontal --size 0.5 --title runner kiro-cli chat --agent runner --trust-all-tools"

Write-Host "Done. Use ki-board right key (Alt+Right) to switch between agents." -ForegroundColor Green
