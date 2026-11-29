#!/bin/bash
# Builds Zone Studios.app and puts it in ~/Applications
set -e
cd "$(dirname "$0")"
LOG="$PWD/build.log"
echo "Building Zone Studios... (log: $LOG)"
{
  cmake -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
  cmake --build build --config Release -j"$(sysctl -n hw.ncpu)"
} > "$LOG" 2>&1 || { echo "BUILD FAILED - last lines:"; tail -40 "$LOG"; exit 1; }

APP=$(find build -name "Zone Studios.app" -maxdepth 4 -type d | head -1)
[ -n "$APP" ] || { echo "App not found after build"; exit 1; }
codesign --force --deep --sign "${ZS_SIGN_ID:--}" "$APP" >> "$LOG" 2>&1
mkdir -p "$HOME/Applications"
rm -rf "$HOME/Applications/Zone Studios.app"
cp -R "$APP" "$HOME/Applications/"
xattr -dr com.apple.quarantine "$HOME/Applications/Zone Studios.app" 2>/dev/null || true
echo "DONE: Zone Studios is in ~/Applications. Opening it..."
open "$HOME/Applications/Zone Studios.app"
