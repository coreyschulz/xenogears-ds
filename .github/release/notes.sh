#!/bin/bash
# notes.sh <last tag> <version name>: prints the release's notes, notes.md with what was merged since the last release.
# A pull request is told by its own section "## Release notes", or else by its title.
set -euo pipefail
LAST=$1 NAME=$2
HERE=$(cd "$(dirname "$0")" && pwd)
NEW=$(mktemp)
trap 'rm -f "$NEW"' EXIT
owner=${GITHUB_REPOSITORY%%/*}
told=" "

for commit in $(git rev-list --first-parent --reverse "$LAST..HEAD"); do
	# The version, as publish.sh puts it on main.
	[[ $(git log -1 --format=%an "$commit") == 'github-actions[bot]' ]] && continue
	"$HERE/version.sh" changed "$commit^1" "$commit" || continue
	pull=$(gh api "repos/$GITHUB_REPOSITORY/commits/$commit/pulls" --jq 'map(select(.merged_at)) | first // empty')
	if [[ -z $pull ]]; then
		echo "- $(git log -1 --format=%s "$commit")" >> "$NEW"
		continue
	fi
	number=$(jq -r .number <<< "$pull")
	[[ $told == *" $number "* ]] && continue
	told+="$number "
	section=$(jq -r '.body // ""' <<< "$pull" | tr -d '\r' | awk '
		/^## / { inside = (tolower($0) ~ /^## release notes *$/); next }
		inside && !/Generated with \[Claude Code\]/')
	if [[ $section == *[![:space:]]* ]]; then
		printf '%s\n\n' "$section" >> "$NEW"
	else
		jq -r --arg owner "$owner" '"- \(.title) ([#\(.number)](\(.html_url)))" +
			if .user.login == $owner then "" else ", by [\(.user.login)](\(.user.html_url))" end' <<< "$pull" >> "$NEW"
	fi
done

sed -e "/^@NEW@\$/{
r $NEW
d
}" "$HERE/notes.md" | sed -e "s/@VERSION@/$NAME/g" | cat -s
