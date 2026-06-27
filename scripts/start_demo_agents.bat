@echo off
REM Start 4 Kiro agents in Windows Terminal (2x2 grid layout)
REM Layout:   planner(top-left)  coder(top-right)
REM           runner(bottom-left) reviewer(bottom-right)
REM Cycle:    planner -> coder -> runner -> reviewer
REM
REM Strategy: split top row first (horizontal splits), then split each into top/bottom.
REM This makes WT's tree traversal go left-to-right, top-to-bottom.

cd /d "%~dp0.."

wt.exe new-tab --title planner kiro-cli chat --agent planner --trust-all-tools ; split-pane --horizontal --size 0.5 --title runner kiro-cli chat --agent runner --trust-all-tools ; move-focus up ; split-pane --vertical --size 0.5 --title coder kiro-cli chat --agent coder --trust-all-tools ; move-focus down ; split-pane --vertical --size 0.5 --title reviewer kiro-cli chat --agent reviewer --trust-all-tools
