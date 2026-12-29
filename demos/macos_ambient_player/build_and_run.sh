#!/usr/bin/env bash
# Build & launch the native macOS Floating Beyond-the-Window Ambient Video Player
# Uses real Apple VideoToolbox hardware NV12 -> C99 NEON libfastpalette AmbiL1
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
APP_DIR="$REPO_ROOT/build/FastPaletteAmbient.app"
DEMO_DIR="$REPO_ROOT/demos/macos_ambient_player"

cd "$REPO_ROOT"
if [ ! -f "$REPO_ROOT/build/libfastpalette.a" ]; then
  make all
fi

mkdir -p "$APP_DIR/Contents/MacOS" "$APP_DIR/Contents/Resources"
cp "$REPO_ROOT/docs/assets/halo_reel.mp4" "$APP_DIR/Contents/Resources/halo_reel.mp4"

cat > "$APP_DIR/Contents/Info.plist" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleName</key><string>FastPaletteAmbient</string>
  <key>CFBundleDisplayName</key><string>libfastpalette Ambient Player</string>
  <key>CFBundleIdentifier</key><string>com.libfastpalette.ambientplayer</string>
  <key>CFBundleExecutable</key><string>FastPaletteAmbient</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>0.2.0</string>
  <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
EOF

echo "Compiling native macOS Swift + C99 libfastpalette Ambient Player..."
swiftc -O \
  -import-objc-header "$DEMO_DIR/BridgingHeader.h" \
  -I "$REPO_ROOT/include" \
  "$DEMO_DIR/main.swift" \
  "$REPO_ROOT/build/libfastpalette.a" \
  -framework AppKit -framework AVFoundation -framework CoreVideo -framework QuartzCore -framework UniformTypeIdentifiers \
  -o "$APP_DIR/Contents/MacOS/FastPaletteAmbient"

echo "Built: $APP_DIR"
if [ "${1:-}" != "--build-only" ]; then
  if [ -n "${1:-}" ]; then
    open -a "$APP_DIR" --args "$1"
  else
    open "$APP_DIR"
  fi
fi
