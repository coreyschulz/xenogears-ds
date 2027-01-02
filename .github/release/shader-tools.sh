#!/bin/bash
# shader-tools.sh <folder>: puts dxc and spirv-cross of the Vulkan SDK for macOS into <folder>/bin and <folder>/lib.
set -euo pipefail
VERSION=1.4.370.0
SHA256=9129b49478ec1712354b67b48bc862875cde6616eb8477a994c41b3d8aac8348
TOOLS=$1
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

if [[ ! -x $TOOLS/bin/dxc ]]; then
	curl -fsSL --retry 3 -o "$WORK/sdk.zip" "https://sdk.lunarg.com/sdk/download/$VERSION/mac/vulkansdk-macos-$VERSION.zip"
	echo "$SHA256  $WORK/sdk.zip" | shasum -a 256 -c -
	ditto -x -k "$WORK/sdk.zip" "$WORK/installer"
	installer=$(find "$WORK/installer" -path '*.app/Contents/MacOS/*' -type f -perm -u+x | head -1)
	"$installer" --root "$WORK/sdk" --accept-licenses --default-answer --confirm-command install
	mkdir -p "$TOOLS/bin" "$TOOLS/lib"
	cp "$WORK/sdk/macOS/lib/libdxcompiler.dylib" "$TOOLS/lib/"
	cp "$WORK/sdk/macOS/bin/spirv-cross" "$TOOLS/bin/"
	cp -L "$WORK/sdk/macOS/bin/dxc" "$TOOLS/bin/dxc"
fi
"$TOOLS/bin/dxc" --version
"$TOOLS/bin/spirv-cross" --revision
