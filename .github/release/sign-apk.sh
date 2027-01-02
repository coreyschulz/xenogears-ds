#!/bin/bash
# sign-apk.sh <built apk> <keystore> <out apk> <version name> <version code>: signs the app with the releases' key, in place of the key
# it was built with, and checks that it goes over the app players have.
set -euo pipefail
BUILT=$1 KEYSTORE=$2 OUT=$3 NAME=$4 CODE=$5
# The certificate of every release so far (android/README.md). With another one players could not update without losing their saves.
CERTIFICATE=8ab368f392301a1b63b108085aac0a9d507b123b7335e275ab59b1bb3fb5a2a1
TOOLS="$ANDROID_HOME/build-tools/35.0.0"

# It is a debug keystore, whose password is the same everywhere: the file itself is what is secret.
"$TOOLS/apksigner" sign --ks "$KEYSTORE" --ks-key-alias androiddebugkey --ks-pass pass:android --key-pass pass:android \
	--v1-signing-enabled false --v2-signing-enabled true --v3-signing-enabled false --v4-signing-enabled false --out "$OUT" "$BUILT"

certificates=$("$TOOLS/apksigner" verify --print-certs "$OUT" | sed -n 's/.*certificate SHA-256 digest: //p')
[[ $certificates == "$CERTIFICATE" ]] || { echo "Signed with another key: $certificates" >&2; exit 1; }
"$TOOLS/zipalign" -c -P 16 4 "$OUT" || { echo "The libraries are not aligned to 16 KiB" >&2; exit 1; }
package=$("$TOOLS/aapt2" dump badging "$OUT" | sed -n 1p)
[[ $package == "package: name='com.xenogearsds.app' versionCode='$CODE' versionName='$NAME' "* ]] || { echo "Not version $NAME ($CODE): $package" >&2; exit 1; }
echo "$OUT: $NAME ($CODE), signed with the releases' key"
