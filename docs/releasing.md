# Releasing

What is merged into `main` is released by itself. `.github/workflows/release.yml` builds and tests it, signs the APK with the releases' key, and publishes the APK. Nothing is asked in between, so **whatever should be tried on a device has to be tried before it is merged**.

Every pull request is built and tested the same way, without the key and without publishing.

## What makes a release

A change to `android` or `engine`. Guides (`.md`) and the engine's tests alone do not, and neither does anything else in the repository. To hold a change back, leave it unmerged, or put `[skip ci]` into the message of the merge: it then goes out with the next release.

If several changes are merged while a release is being built, the next one has them all.

## The version

The last number goes up by one: 0.3.0, 0.3.1. For any other step, set `appVersionName` in `android/gradle.properties` in the pull request, to `0.4.0` say. The workflow raises `appVersionCode`, commits the version to `main` and tags it.

## The notes

`.github/release/notes.md`, with what was merged put into it. A pull request is listed by its title, unless its description has a section for the players, which is then used as it stands:

```markdown
## Release notes

**Deathblow guide.** When you attack on foot, the lower screen can now also list …
```

It ends at the next heading of the same size (`##`). The notes can still be edited on GitHub after the release.

## The Mac app

It is not released any more; the last one is in 0.3.0. [README.md](../README.md#on-a-computer) tells how to build it.

## When it fails

Nothing is public until everything is built, tested, signed and uploaded. Run the failed jobs again on GitHub, or fix it with another merge. **Run workflow**, on the Actions page, releases what is on `main` and not yet released.

## The key

It is the secret `RELEASE_KEYSTORE_BASE64` of the environment `release`, which only workflows on `main` can read: the keystore [android/README.md](../android/README.md#the-key) tells of, in Base64. Only the last job gets it, and that one builds nothing. An APK signed with any other key is not published.

GitHub does not give a secret back, so this is no backup. To set it again:

```sh
base64 -i ~/.android/debug.keystore | gh secret set RELEASE_KEYSTORE_BASE64 --env release
```

The workflow pushes the version to `main` itself. If `main` is ever protected, GitHub Actions has to be allowed to do so.
