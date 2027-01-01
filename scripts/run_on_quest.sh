#!/usr/bin/env bash
# Installs VERN on a connected Quest, starts it and shows its log.
# Usage: scripts/run_on_quest.sh [path/to/VERN.apk]
set -euo pipefail
cd "$(dirname "$0")/.."
APK="${1:-app/build/outputs/apk/release/app-release.apk}"
[ -f "$APK" ] || { echo "APK not found: $APK (build it first, or pass its path)"; exit 1; }
adb install -r "$APK"
adb logcat -c
adb shell am start -n com.vern.game/android.app.NativeActivity
echo "Put the headset on. Log follows; press Ctrl+C to stop watching."
adb logcat -s VERN OpenXR-Loader AndroidRuntime DEBUG
