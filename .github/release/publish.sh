#!/bin/bash
# publish.sh <last tag> <version name> <version code> <files…>: commits the version, tags it and publishes the release.
# Run again after a failure, it goes on from where it stopped.
set -euo pipefail
LAST=$1 NAME=$2 CODE=$3
shift 3
TAG=v$NAME
HERE=$(cd "$(dirname "$0")" && pwd)
NOTES=$(mktemp)
trap 'rm -f "$NOTES"' EXIT

"$HERE/notes.sh" "$LAST" "$NAME" > "$NOTES"
# Everything is uploaded before anything is public.
case $(gh release view "$TAG" --json isDraft --jq .isDraft 2> /dev/null || true) in
true) gh release delete "$TAG" --yes ;;
false) echo "$TAG is out already" >&2; exit 1 ;;
esac
gh release create "$TAG" --draft --title "Xenogears DS $NAME" --notes-file "$NOTES" "$@"

if ! git ls-remote --exit-code origin "refs/tags/$TAG" > /dev/null; then
	git config user.name 'github-actions[bot]'
	git config user.email '41898282+github-actions[bot]@users.noreply.github.com'
	"$HERE/version.sh" set "$NAME" "$CODE"
	# Nothing to commit where the merged change named the version itself.
	git diff --quiet || git commit --quiet --all --message "Version $NAME"
	git tag --annotate "$TAG" --message "Xenogears DS $NAME"
	# What was merged during the build is not in this release; it stays on main and goes into the next one.
	# Main's side comes first in the merge, which is how notes.sh finds it then.
	git fetch --quiet origin main
	git checkout --quiet --detach FETCH_HEAD
	git merge --quiet --no-edit --message "Merge version $NAME" "$TAG^{commit}"
	git push --atomic origin "refs/tags/$TAG" HEAD:refs/heads/main
fi
gh release edit "$TAG" --draft=false --latest
