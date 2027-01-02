*Xenogears* (PlayStation, 1998) on two screens. The game plays on the upper one; the lower one is a touch screen of its own, drawn in the game's own look. It is made for the AYN Thor and should run on other Android devices with a second display. On a Mac the second screen is a second window.

**You need your own discs.** Nothing of the game is in these files. A BIOS file is not needed.

## New in @VERSION@

@NEW@

**To update**, open the new APK over the old app: your saves, settings and disc folder stay. Do not remove the old app first, which would delete the saves.

**Coming from 0.1.0?** 0.2.0 added the [save folder](https://github.com/coreyschulz/xenogears-ds/blob/v@VERSION@/README.md#the-same-saves-on-a-computer), which keeps your saves in sync with a computer. It has not been tried on a real Thor or with a real sync app yet, so **back up your saves before you turn it on**.

## On the lower screen

- **Walking about**: a map that fills in as you go, with people, save points and the ways out. The party. A button for each part of the menu.
- **Talking**: what has been said, to read again, and the answers to touch.
- **World map**: the places you know, and a button to enter the one you stand at.
- **Battle**: every command as a button, the Deathblows you can still finish, your items and Ether with what they do.
- **Menus and shops**: the game's own, to touch, while the upper screen keeps the picture.

All of it works with buttons too.

## Downloads

| | For |
|---|---|
| `XenogearsDS-@VERSION@.apk` | Android 10 or later with two displays, 64-bit ARM and Vulkan |
| `XenogearsDS-@VERSION@-macOS.zip` | macOS 13.3 or later, Apple silicon and Intel |

**Android:** open the APK on the device. Copy your disc images into a folder there, not straight into `Download`. Start the app and choose that folder.

**Mac:** unzip it, put your disc images into the folder `Games`, and open the app. Apple has not notarized it, so macOS blocks it the first time: go to **System Settings → Privacy & Security** then, and click **Open Anyway**. If macOS asks whether the app may read the folder it lies in, allow it, or it cannot find the discs.

Disc images can be BIN with CUE, CHD, IMG, MDF or ISO, of the USA or the Japanese release.

## Good to know

- **Version 0.1.0 runs on a real AYN Thor** (Android 13), where only the beginning of the game has been played so far. Releases are now built and published automatically once a change is merged: the engine's tests have passed, those that need no discs, but this version may not have been tried on a device yet. Nobody has played this port through to the end.
- **Android deletes the saves with the app.** **Options → Saves → Back up saves** puts them all into one file, but not the save states.
- **Something wrong?** Please report it in [this repository's issues](https://github.com/coreyschulz/xenogears-ds/issues), not to Weltall, with the log: **Options → Saves → Save the log** on Android, `~/Library/Application Support/Xenogears DS/Logs/Weltall.log` on a Mac.

The port is built on [Weltall](https://github.com/Roman215/Weltall) 1.1.4 by Roman215, without which it would not exist. Its licence (MIT) and those of everything else inside come with both downloads. *Xenogears* belongs to Square Enix, and this project has nothing to do with them.
