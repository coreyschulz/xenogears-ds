#!/bin/bash
# The version of the next release, and whether there is anything to release.
#   version.sh next               prints last, name, code and release as lines for $GITHUB_OUTPUT
#   version.sh set <name> <code>  writes the version where the builds and the guide read it
#   version.sh changed <a> <b>    succeeds if what players get differs between two commits
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
PROPERTIES=android/gradle.properties

property() { sed -n "s/^$1=//p"; }

# The guides and the tests are in no download.
changed() {
	! git diff --quiet "$1" "$2" -- android engine ':!*.md' ':!engine/Tests' ':!engine/Source/WeltallSdl/Tests'
}

case "$1" in
next)
	last=$(git tag --list 'v*' --sort=-v:refname | grep -E '^v[0-9]+\.[0-9]+\.[0-9]+$' | head -1)
	# One higher in its last number, unless the merged change names a higher version itself.
	name=$(echo "${last#v}" | awk -F. '{ print $1 "." $2 "." $3 + 1 }')
	named=$(property appVersionName < "$PROPERTIES")
	[[ $named =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "appVersionName is $named, not three numbers" >&2; exit 1; }
	name=$(printf '%s\n' "$name" "$named" | sort -V | tail -1)
	# Android installs an update only over an app with a lower code.
	code=$(($(git show "$last:$PROPERTIES" | property appVersionCode) + 1))
	coded=$(property appVersionCode < "$PROPERTIES")
	if ((coded > code)); then code=$coded; fi
	if changed "$last" HEAD; then release=true; else release=false; fi
	printf '%s\n' "last=$last" "name=$name" "code=$code" "release=$release"
	;;
set)
	NAME=$2 CODE=$3 perl -pi -e 's/^(appVersionName=).*/$1$ENV{NAME}/; s/^(appVersionCode=).*/$1$ENV{CODE}/' "$PROPERTIES"
	NAME=$2 perl -pi -e 's/XenogearsDS-\d+\.\d+\.\d+-release\.apk/XenogearsDS-$ENV{NAME}-release.apk/' android/README.md
	;;
changed)
	changed "$2" "$3"
	;;
*)
	echo "version.sh next | set <name> <code> | changed <a> <b>" >&2
	exit 2
	;;
esac
