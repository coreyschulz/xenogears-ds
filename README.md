# Xenogears DS

[<img src="https://raw.githubusercontent.com/ImranR98/Obtainium/main/assets/graphics/badge_obtainium.png" height="80" alt="Get it on Obtainium">](https://apps.obtainium.imranr.dev/redirect?r=obtainium%3A%2F%2Fadd%2Fhttps%3A%2F%2Fgithub.com%2Fcoreyschulz%2Fxenogears-ds)

*Xenogears* (PlayStation, 1998) on two screens. The game plays on the upper one; the lower one is a touch screen of its own, drawn in the game's own look. It is made for the AYN Thor and should run on other Android devices with a second display. On a computer the second screen is a second window.

https://github.com/user-attachments/assets/dcf05eb6-de4a-408b-ac5f-32fcb4954c8c

*The port in a minute. GitHub mutes it at first: turn the sound on for the game's music. The scenes are the port itself, recorded on a Mac; the handheld around them is drawn.*

Nothing is emulated. The port is built on [Weltall](https://github.com/Roman215/Weltall), which is the game's engine written anew, and has all that Weltall has: high resolution, widescreen, a free camera, save states, texture packs and more.

**You need your own discs.** Nothing of the game is in the app, and nothing of it is here but the video above and the screenshots below.

## The second screen

| | What it shows |
|---|---|
| **Walking about** | The map of the place as far as you have seen it, with the people on it, save points, and the ways out with where they lead. The party with HP, gold and play time. A button for each part of the menu |
| **Talking** | What has been said, to read again. The answers to a question, to touch |
| **World map** | The world with the places you know, the party and the ship. A button to enter the place you stand at |
| **Battle** | The party, every command as a button, the Deathblows you can finish from here, your items and Ether with what they do |
| **Menus and shops** | The game's own, to touch. The upper screen goes on showing where you are |
| **Movies** | Nothing, until you touch it: then a button to skip |

| Walking about | Talking | World map |
|:---:|:---:|:---:|
| <img src="docs/screenshots/walking.jpg" width="280" alt="Lahan Village above; below, its map with the party and a button for each part of the menu"> | <img src="docs/screenshots/talking.jpg" width="280" alt="Sigurd asks a question above; below, what was said before and the two answers as buttons"> | <img src="docs/screenshots/world-map.jpg" width="280" alt="The party stands before Dazil above; below, the map of the region with a button to enter the town"> |
| **Battle** | **Battle in Gears** | **Menus** |
| <img src="docs/screenshots/battle.jpg" width="280" alt="Fei faces four Hobgobs above; below, the party, the enemies, the AP, the Deathblows and the attacks as buttons"> | <img src="docs/screenshots/gear-battle.jpg" width="280" alt="Weltall faces Neo Tin Robo above; below, the party's Gears, the enemies, the fuel, the Deathblows and the attacks"> | <img src="docs/screenshots/menu.jpg" width="280" alt="Lahan Village stays in view above; below, the list of items with buttons to go back, sort and confirm"> |

*Both screens as the port draws them, taken on a Mac and set one above the other. A click shows one larger.*

The upper screen is left with the picture: the compass, the small map, the battle's windows and the menus move down.

All of it works with buttons too, and you can go from one to the other at any moment. Maps can be pulled about, and a tap shows them whole or near.

**Options → Display → Second screen**, near the end of that page, has:

- **Use second screen**: off, the game plays on one screen as Weltall does.
- **Declutter main screen**: off, the upper screen keeps what the lower one shows.
- **Enemy details**: shows the enemies' HP, weaknesses and drops in battle. It starts off, because the game does not tell you.
- **Deathblow guide**: when you attack on foot, also lists the Deathblows the character could learn now, greyed out, with their buttons ([picture](docs/screenshots/deathblow-guide.jpg)). Those that still need a higher level, more AP or a later part of the story stay out. It starts off.
- **Dim when idle** and **Touch sounds**.

## What you need

- An Android device with two displays, Android 10 or later, a 64-bit ARM processor and Vulkan.
- Your own disc images of the USA or the Japanese release: BIN with CUE, CHD, IMG, MDF or ISO. An ISO usually leaves out the sound of the movies, so take one of the others if you can. One disc is enough to start.
- No BIOS file.

## Installing it

1. Get the APK from the [releases](https://github.com/coreyschulz/xenogears-ds/releases/latest) and open it on the device, or run `adb install` from a computer. Or [add it to Obtainium](https://apps.obtainium.imranr.dev/redirect?r=obtainium%3A%2F%2Fadd%2Fhttps%3A%2F%2Fgithub.com%2Fcoreyschulz%2Fxenogears-ds), which also tells you of new versions. [android/README.md](android/README.md) tells how to build it yourself.
2. Copy the disc images into a folder on the device or its card, not straight into `Download`: Android does not let apps open that one.
3. Start the app and choose the folder. It is asked for once. The images are read where they are, so leave them there.

The buttons go by their place, as on a PlayStation controller: the bottom one is ×, the right one ○. **Options → Controls** changes any of them.

**Android deletes the saves with the app.** **Options → Saves → Back up saves** puts them all into one file, wherever you like, but not the save states; **Restore saves** brings them back. An update installed over the app keeps them.

## The same saves on a computer

**Options → Saves → Save folder**, on Android, keeps your saves in sync with a folder you choose. Share that folder with your computer through a sync app, and both play the same saves.

1. Make a folder for the saves, not straight in `Download`, and choose it. It gets the folders `Card1` to `Card8`, with a file for each save.
2. Have your sync app keep it the same as the folder `Saves` on the computer: that of this port is in `~/Library/Application Support/Xenogears DS` on a Mac; for Weltall, [its README](engine/README.md#saves-and-settings) tells where it is.
3. Let the sync app finish before you play on the other device. The handheld looks for new saves when the game starts, when you come back to it and when you press **Sync now**, and writes yours to the folder as soon as you save.

| In sync | A save from the computer is here | Changed on both sides |
|---|---|---|
| <img src="docs/screenshots/save-folder.jpg" width="280" alt="The Saves page: the save folder is SaveSync, and it is synced"> | <img src="docs/screenshots/save-arrived.jpg" width="280" alt="Lahan Village, and over it the line: From your save folder: 1 save."> | <img src="docs/screenshots/save-conflict.jpg" width="280" alt="The Saves page asks which version of a save to keep, with the play time of each"> |

Good to know:

- If a save was changed on both sides, neither is touched: **Options → Saves → Save conflict** shows both play times and asks which one to keep.
- A save deleted in the game on the handheld goes from the folder too. One deleted in the folder comes back from the handheld.
- Save states are not synced. The saves of an emulator are of another kind: use **Import saves** and **Export card** for them.

## On a computer

The same program, with a second window that takes the mouse as a finger.

**The Mac app** is in [release 0.3.0](https://github.com/coreyschulz/xenogears-ds/releases/tag/v0.3.0), for macOS 13.3 or later on Apple silicon and Intel. Unzip it, put your disc images into the folder `Games` beside the app, and open the app. Apple has not notarized it, so macOS blocks it the first time: go to **System Settings → Privacy & Security** then, and click **Open Anyway**. Releases after that one are for Android only; build a newer Mac app yourself, as below.

**To build it** you need CMake 3.25, Ninja, a C++20 compiler and the [Vulkan SDK](https://vulkan.lunarg.com/sdk/home). SDL is downloaded as the build is configured. On a Mac, with your version of the Vulkan SDK in the first line:

```sh
export VULKAN_SDK=~/VulkanSDK/1.4.328.1/macOS
cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -S engine/Source/WeltallSdl -B build
ninja -C build WeltallSdl
```

This makes `build/XenogearsDS.app`, for the Mac it is built on. Put a folder `Games` with your disc images beside it, or choose their folder when it asks. The app in release 0.3.0 was configured with `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=13.3` as well, and signed with `codesign --force --deep --sign -`.

Settings and saves are in `~/Library/Application Support/Xenogears DS`.

For Linux and Windows there are presets in `engine/Source/WeltallSdl/CMakePresets.json`. They are Weltall's, and nobody has tried this port with them.

## What has been tried

- **An AYN Thor**, with Android 13 and the discs on its own storage: it installs, finds the discs and plays, with both screens in use. That is only the beginning of the game so far; long sessions and the battery are to be seen.
- A Mac with two windows, and an emulated device with Android 13 and two displays.
- The USA discs. The Japanese release should work, but nobody has played this port with it.
- Nobody has played this port through to the end.

**Something wrong?** Please report it in [this repository's issues](https://github.com/coreyschulz/xenogears-ds/issues), not to Weltall, with the log: **Options → Saves → Save the log** on Android, `~/Library/Application Support/Xenogears DS/Logs/Weltall.log` on a Mac.

## In this repository

| | |
|---|---|
| `engine` | Weltall 1.1.4 with the second screen. [engine/UPSTREAM.md](engine/UPSTREAM.md) lists what is new and what is changed |
| `engine/Source/WeltallCore/Private/SecondScreen` | The second screen's pages |
| `android` | The Android app |
| `.github` | What builds and publishes the releases. [docs/releasing.md](docs/releasing.md) tells how |

The tests need your discs in `engine/Games`, and skip what they cannot find:

```sh
cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -S engine/Tests -B build-tests
ninja -C build-tests WeltallCoreTests
cd engine && ../build-tests/WeltallCoreTests "[SecondScreen]"
```

## Credits and licences

- [Weltall](https://github.com/Roman215/Weltall) by Roman215, MIT License (`engine/LICENSE`). Without it there would be no port.
- [SDL](https://www.libsdl.org), zlib License, and what `engine/ThirdPartyNotices.md` lists.
- To build it only: the [Gradle](https://gradle.org) wrapper in `android`, Apache License 2.0, and `Catch.cmake` with `CatchAddTests.cmake` in `engine/ThirdParty/Catch2`, [BSD 3-Clause License](https://cmake.org/licensing).
- What is new here: MIT License (`LICENSE`).

*Xenogears* belongs to Square Enix. This project has nothing to do with them, and its licences cover none of the game, the video and the screenshots included.
