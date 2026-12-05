#!/bin/sh
# Run a Ghidra headless post-script on one binary.
#   study/ghidra/run.sh <binary> <script.py> [script args...]
# Env: GHIDRA_HOME (dir containing support/analyzeHeadless), JAVA_HOME (JDK 25),
#      GHIDRA_PROJ (project dir, default generated/ghidra-projects). The project is reused if it
#      already holds the binary (no re-analysis), otherwise the binary is imported.
# Example: study/ghidra/run.sh "games/Raw_Comparison/SEGA RALLY 2.exe" Stats.py generated/stats.json
set -e
BIN="$1"; SCRIPT="$2"; shift 2
: "${GHIDRA_HOME:?set GHIDRA_HOME}"
PROJ="${GHIDRA_PROJ:-generated/ghidra-projects}"; mkdir -p "$PROJ"
NAME=$(basename "$BIN" | tr ' ' '_')
HERE=$(dirname "$0")
if [ -d "$PROJ/P_$NAME.rep" ]; then
  "$GHIDRA_HOME/support/analyzeHeadless" "$PROJ" "P_$NAME" -process -noanalysis -readOnly \
    -scriptPath "$HERE" -postScript "$SCRIPT" "$@"
else
  "$GHIDRA_HOME/support/analyzeHeadless" "$PROJ" "P_$NAME" -import "$BIN" \
    -scriptPath "$HERE" -postScript "$SCRIPT" "$@"
fi
