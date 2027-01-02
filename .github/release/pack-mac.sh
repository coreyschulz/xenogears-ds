#!/bin/bash
# pack-mac.sh <built app> <out zip>: signs the bundle ad hoc and packs it with its folders for the discs and mods, the guide to mods
# and the licences.
set -euo pipefail
APP=$1
OUT=$2
REPO=$(cd "$(dirname "$0")/../.." && pwd)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
FOLDER="$WORK/Xenogears DS"
PACKED="$FOLDER/XenogearsDS.app"

mkdir -p "$FOLDER/Games" "$FOLDER/Mods" "$FOLDER/Assets"
cp -R "$REPO/engine/Docs" "$FOLDER/Docs"
ditto "$APP" "$PACKED"
xattr -cr "$PACKED"
codesign --force --deep --sign - "$PACKED"
codesign --verify --deep --strict --verbose=2 "$PACKED"
plutil -lint "$PACKED/Contents/Info.plist"
lipo "$PACKED/Contents/MacOS/XenogearsDS" -verify_arch arm64 x86_64
cp "$REPO/LICENSE" "$FOLDER/LICENSE.txt"
cp "$REPO/engine/LICENSE" "$FOLDER/LICENSE-Weltall.txt"
cp "$PACKED/Contents/Resources/NOTICES.txt" "$FOLDER/NOTICES.txt"
rm -f "$OUT"
ditto -c -k --norsrc --noextattr --keepParent "$FOLDER" "$OUT"
