#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
if [[ "$(uname -s)" != Darwin ]]; then echo "This launcher needs macOS."; exit 1; fi
if ! xcrun --find clang++ >/dev/null 2>&1; then
  echo "Install Apple Command Line Tools with xcode-select --install and rerun this script."
  exit 1
fi
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
echo "Checking gesture recognition…"
xcrun clang++ -std=c++17 tests.cpp -o "$tmp/check"
"$tmp/check"
app="$PWD/Gesture Pilot.app"
if [[ ! -x "$app/Contents/MacOS/GesturePilot" || PilotExtras.inc -nt "$app" || Controls.hpp -nt "$app" || Pilot.mm -nt "$app" || Gesture.hpp -nt "$app" || Info.plist -nt "$app" ]]; then
  echo "Building Gesture Pilot…"
  xcrun clang++ -std=c++17 -fobjc-arc -fblocks -O2 -mmacosx-version-min=12.0 Pilot.mm \
    -framework Cocoa -framework Vision -framework AVFoundation -framework ApplicationServices \
    -framework CoreMedia -framework CoreVideo -framework QuartzCore -framework CoreGraphics -o "$tmp/GesturePilot"
  mkdir -p "$app/Contents/MacOS"
  cp Info.plist "$app/Contents/"
  cp "$tmp/GesturePilot" "$app/Contents/MacOS/"
  codesign --force --sign - "$app"
fi
codesign --verify "$app"
open "$app"
