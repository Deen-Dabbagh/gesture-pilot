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
xcrun clang++ -std=c++17 -fobjc-arc CalibrationStoreTests.mm -framework Foundation -o "$tmp/store-check"
"$tmp/store-check"
app="$PWD/Gesture Pilot.app"
# Resolve the private key through Keychain. Never silently downgrade a signed build.
identities="$(security find-identity -v -p codesigning |
  awk '/"Apple Development: / {print $2}' | sort -u)"
identity="${GESTURE_PILOT_IDENTITY:-$identities}"
if [[ "$identity" == "-" ]]; then
  echo "Using explicitly requested ad hoc signing. Permissions may reset."
  requirement='identifier "com.deendabbagh.gesturepilot.prototype"'
elif [[ "$identity" =~ ^[A-Fa-f0-9]{40}$ ]] && grep -Fxiq "$identity" <<< "$identities"; then
  requirement="identifier \"com.deendabbagh.gesturepilot.prototype\" and anchor apple generic and certificate leaf = H\"$identity\""
else
  echo "Select one valid Apple Development certificate. See README.txt for signing options." >&2
  exit 1
fi
verify_app() {
  codesign --verify --strict -R="$requirement" "$1" || return 1
  if [[ "$identity" == "-" ]]; then
    codesign -dv "$1" 2>&1 | grep -q '^Signature=adhoc'
  fi
}
rebuild=false
if ! verify_app "$app" 2>/dev/null; then rebuild=true; fi
for source in CalibrationStore.hpp EyePractice.inc PilotExtras.inc HandCursor.hpp Overlay.hpp Tracking.hpp Controls.hpp Pilot.mm Gesture.hpp Info.plist; do
  if [[ "$source" -nt "$app/Contents/MacOS/GesturePilot" ]]; then rebuild=true; fi
done
if [[ "$rebuild" == true ]]; then
  echo "Building Gesture Pilot…"
  xcrun clang++ -std=c++17 -fobjc-arc -fblocks -O2 -mmacosx-version-min=12.0 Pilot.mm \
    -framework Cocoa -framework Vision -framework AVFoundation -framework ApplicationServices \
    -framework CoreMedia -framework CoreVideo -framework QuartzCore -framework CoreGraphics -o "$tmp/GesturePilot"
  staged="$tmp/Gesture Pilot.app"
  mkdir -p "$staged/Contents/MacOS"
  cp Info.plist "$staged/Contents/"
  mv "$tmp/GesturePilot" "$staged/Contents/MacOS/"
  codesign --force --sign "$identity" "$staged"
  verify_app "$staged"
  # Only replace the installed bundle after signing and verification succeed.
  backup="$PWD/.GesturePilot.previous.$$"
  if [[ -e "$app" ]]; then mv "$app" "$backup"; fi
  if ! mv "$staged" "$app"; then
    if [[ -e "$backup" ]]; then mv "$backup" "$app"; fi
    exit 1
  fi
  if [[ -e "$backup" ]]; then mv "$backup" "$tmp/previous.app"; fi
fi
verify_app "$app"
if [[ "${1:-}" != "--build-only" ]]; then open "$app"; fi
