# The Android app

The game for a device with two displays, such as the AYN Thor: SDL's activity with the engine's SDL frontend on the first display, the second screen on the other one. It runs on Android 10 and later, on 64-bit ARM with Vulkan. With one display it is the engine as it is on a computer.

The app holds nothing of the game. The player chooses the folder their own disc images are in, and the app reads them there.

## Building

One command, from this folder, in a fresh clone:

```sh
./gradlew assembleRelease
```

The APK is `app/build/outputs/apk/release/XenogearsDS-<version>-release.apk`. `./gradlew assembleDebug` makes one that a debugger and `adb shell run-as` can get into. Both hold the same optimised native build.

What has to be there:

| What | Which | Found by |
|---|---|---|
| JDK | 17 to 23 | `JAVA_HOME` |
| Android SDK | `platforms;android-35`, `build-tools;35.0.0`, `ndk;28.2.13676358` | `ANDROID_HOME`, or `sdk.dir` in `android/local.properties` |
| CMake and Ninja | CMake 3.25 or later | the `PATH`, or `cmake.dir` in `android/local.properties`, or the SDK's own package |
| `dxc` and `spirv-cross` | those of the Vulkan SDK 1.3 or later | `VULKAN_SDK`, or the `PATH` |
| Network | the first build only | Gradle, its Android plugin, SDL 3.4.20 |

On a Mac, for example, with Homebrew's tools and the Vulkan SDK:

```sh
export JAVA_HOME=/opt/homebrew/opt/openjdk@17/libexec/openjdk.jdk/Contents/Home
export ANDROID_HOME=~/Library/Android/sdk
export VULKAN_SDK=~/VulkanSDK/1.4.328.1/macOS
./gradlew assembleRelease
```

SDL is downloaded by CMake, checked against its hash and altered by `engine/Source/WeltallSdl/Kit/Patches`: SDL for Android has one window, and the second screen is another. Gradle's own download is checked against the hash in `gradle/wrapper/gradle-wrapper.properties`.

Options:

| Option | Use |
|---|---|
| `-PnativeJobs=4` | At most four compilers at once |
| `-PnativeOptions="-DNAME=VALUE …"` | More for CMake, `-DFETCHCONTENT_SOURCE_DIR_SDL3=<folder>` say, for a copy of SDL that has the patch applied |
| `-PappVersionCode=2 -PappVersionName=0.2.0` | The version; else that in `gradle.properties` |

## The key

A release is signed with the debug key of the computer that builds it, until there is another. Android installs an update only over an app signed with the same key, and removing the app removes its saves, so make a key of your own before you give the app to anybody:

```sh
keytool -genkeypair -keystore my.keystore -alias xenogearsds -keyalg RSA -keysize 4096 -validity 10000
```

and name it in `android/keystore.properties`, which stays out of the repository:

```properties
storeFile=my.keystore
storePassword=…
keyAlias=xenogearsds
keyPassword=…
```

`storeFile` is taken from this folder. Keep a copy of the key elsewhere.

The APKs in the [releases](https://github.com/coreyschulz/xenogears-ds/releases) have the debug key of the computer that made the first ones, so every later one needs that key as well. [The workflow that makes them](../docs/releasing.md) has it as a secret. The SHA-256 of its certificate is `8ab368f392301a1b63b108085aac0a9d507b123b7335e275ab59b1bb3fb5a2a1` (`apksigner verify --print-certs` shows it). An APK that you build has another key, so neither goes over the other: back up the saves and remove the app first.

## Installing and the first start

```sh
adb install -r app/build/outputs/apk/release/XenogearsDS-0.3.0-release.apk
```

or copy the APK to the device and open it there.

The app asks for the folder with the disc images: BIN with CUE, CHD, ISO, IMG or MDF, of the USA or the Japanese release. Any folder will do, on the device or on a card, but Android does not offer `Download` itself or the top of a storage; make a folder in it. The images are read where they are and may not be moved. If they are, the app asks again. Another folder is chosen in the options (Saves, Disc folder). Where the discs are on a card, Android ends the app when the card is taken out.

The discs may lie anywhere in the folder, among a whole collection too. After 2000 images or 2000 folders the app stops looking, and where it has not found the discs by then it says so: choose the folder in it that has them. A disc that is put there later is found when you start the game or come back to it.

From a computer they can also go into the app's own folder, which the game looks through too. Start the app once first: it makes that folder. The images have to lie in `discs` itself, not in folders of their own, which `adb` cannot make there:

```sh
adb push discs/. /sdcard/Android/data/com.xenogearsds.app/files/Games/
```

## The player's files

All of them are in `/sdcard/Android/data/com.xenogearsds.app/files`:

| Folder | What |
|---|---|
| `Saves` | The memory cards |
| `States` | The save states |
| `Settings` | The options, and `Logs/Weltall.log`, the log of the last run |
| `Games` | Disc images, if the player puts any there |
| `Mods`, `Assets` | Mods, and packs of textures, music and text |

Android keeps other apps out of these folders. The game's options bring files in and out, through the system's own file picker:

| In the options | What it does |
|---|---|
| Saves, Import saves | Copies saves from a memory card's image or a save's file to one of the cards |
| Saves, Export card | Writes a card's image |
| Saves, Back up saves | Writes all of `Saves` to a zip; the save states are not in it |
| Saves, Restore saves | Puts the saves of such a zip in the places they had; the other places stay as they are |
| Saves, Save folder | Keeps `Saves` in sync with a folder the player chooses, which other apps can reach |
| Saves, Save the log | Writes the logs of the last days to a zip |
| Modding, Add zip file or Add folder | Copies a mod or a pack to its place. A zip of 1 GB or more is read where it lies, and has to stay there |
| Modding, a mod in the list below | Removes it, after asking |

A file the player has already is written over only when the new one is packed whole and there is room for it, and a restore puts the saves in their places only when all of them are unpacked: one that fails before that leaves what was there. Only a storage that is lost in the middle of the writing, such as a card pulled out, can spoil the file being written.

### The save folder

It holds what `Saves` does, in the same places (`Card1/No01.sav`, and `Japan/Card1/No01.sav` for the Japanese release), so that a sync app can share it with the `Saves` of this port or of Weltall on a computer. The game plays from its own `Saves` all the while, so a folder that is gone costs nothing but the sync.

The two are compared when the game starts, when the player comes back to it, after each save and with **Sync now**. What both sides had last is noted in `Saves/.SaveFolder.txt`, and by that:

| Since then | What happens |
|---|---|
| Changed on one side | It goes to the other |
| Changed on both | Neither is touched; the game says so, and the Saves page asks which one stays |
| Deleted in the game | Deleted in the folder, unless it was changed there: then it comes back |
| Gone from the folder | Written there again. Nothing is ever deleted from `Saves` because of the folder |
| Damaged in the folder | Left alone, and not copied |

Saves that come in wait while the player has the cards open. Only the saves of the release that is played are synced.

### The pickers

Android may end the app while the picker is open, and starts it again for the answer. The transfer is done all the same: the Saves page tells how one of its own ended when it is next opened, and a mod is in the Modding page's list.

The picker's own buttons (Save, Use this folder) want a finger: the gamepad gets only to the files and folders.

**Android deletes the player's files with the app.** Back up the saves before you remove it, or copy everything to a computer:

```sh
adb pull /sdcard/Android/data/com.xenogearsds.app/files
```

## How it is made

| In `app/src/main/java/com/xenogearsds/app` | |
|---|---|
| `LaunchActivity` | What the home screen starts, on either display. It starts the game on the first and is gone |
| `GameActivity` | SDL's activity, and all the game asks of the system |
| `SecondDisplay` | The window on the other display: one surface, its fingers, its keys |
| `PadInput` | The gamepad, from whichever window has the focus |
| `DiscFolder` | The folder the player chose, and the app's own that stands for it |
| `FileTransfers` | The files brought in and out through the system's pickers |
| `SaveFolder` | The folder the player has their saves kept in sync with: its files listed, read and written |
| `ContentFolder` | Unpacks what the game reads beside itself, after each installation |
| `SetupPage`, `QuietPage`, `Notice` | The app's own pages, drawn by `PixelView`, `PixelCanvas` and `PixelFont` |
| `SystemBars`, `WebFetch` | The system's bars put away, and a page of the web fetched for the game |
| `NativeGame` | What the native side is called by; what it calls are the public methods of `GameActivity` |

The native side of it is `Kit/AndroidHost.cpp`, `Kit/Gpu/SecondWindow.cpp` and `Private/App/AndroidFiles.cpp` in `engine/Source/WeltallSdl`, and `cpp/GivenDiscs.cpp` here. What becomes of a file brought in is decided in the engine's core (`Host/DeviceFiles.cpp`), and which save goes where (`Host/SaveFolder.cpp`).

`org/libsdl/app` is SDL's, unaltered, and must be of the very release `Kit.cmake` names: take it from that archive's `android-project` whenever SDL is updated, and see that the patch still applies.

The letters of the app's pages are `res/raw/letters.txt`, and may be edited there.

## Trying it without the device

An emulator does, with Android 13 for ARM on a computer whose graphics have Vulkan (`-gpu host`), and a second display:

```sh
emulator -avd <name> -gpu host
adb emu multidisplay add 1 1240 1080 320 1611
```

The last number makes the display one that apps may use, with bars of its own. `adb shell input -d <display> tap <x> <y>` touches it; `adb shell dumpsys display` tells its number.
