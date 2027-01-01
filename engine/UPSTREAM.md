# Where this folder comes from

This is [Weltall](https://github.com/Roman215/Weltall), a reimplementation of the game's engine in C++20, by Roman215 and under the MIT License (`LICENSE`):

| | |
|---|---|
| Version | 1.1.4 |
| Commit | `83d6cb2a64cb195dc561796b895df7974172131b` |

`README.md` (but for the note at its top), `Docs` and `ThirdPartyNotices.md` are Weltall's own and speak of Weltall: of its Unreal Engine version too, which is not here. What this port adds to it is below. Please report problems of the port here, not there.

## Left out

- The Unreal Engine frontend: `Source/Weltall`, `Source/WeltallEditor`, their targets, `Weltall.uproject`, and what is Unreal's in `Config` and `Build`. `Config/DefaultGame.ini` stays, because the version is read from it.
- `Scripts`, which package that version and Weltall's releases.

The port uses the core, `Source/WeltallCore`, and the SDL frontend, `Source/WeltallSdl`.

## Added

| Where | What |
|---|---|
| `Source/WeltallCore/{Public,Private}/SecondScreen` | The second screen: its pages, what they draw with, and its fingers. `FSecondScreen` is the way in |
| `…/Menu/MenuNameEntry`, `MenuNameTouch.cpp` | What Enter Name shows, for a display that sets it out in its own way, and what a finger types there |
| `…/Menu/MenuTouch.h`, `MenuTouching.cpp`, `MenuMainTouch.cpp` | The game's own menus under a finger |
| `…/Battle/BattlePanelFigures`, `BattleTouch`, `BattlePendingTouch`, `BattleOffer` | What a battle shows and asks, copied for a page to draw, and the choices a finger hands it |
| `…/Display/ListLight` | A menu's or a battle's drawing dimmed as a whole, as the pages are |
| `…/Host/DeviceFiles`, `…/Foundation/GivenFiles` | Files that a device hands over through its own file picker: discs, saves, mods |
| `…/Host/SaveFolder`, `…/Menu/MenuSaveFolder.h` | The saves kept in sync with a folder of the player's, on a device that has the game's own out of reach |
| `Source/WeltallSdl/Kit/Gpu/SecondWindow` | The second display, or on a computer the second window |
| `Source/WeltallSdl/Kit/AndroidHost`, `WebFetchAndroid.cpp`, `Private/App/AndroidFiles` | The native side of the app in `../android` |
| `Source/WeltallSdl/Kit/Patches` | SDL for Android has one window; the patch gives it another. CMake applies it to the SDL it downloads |
| `Tests/WeltallCore/SecondScreen` and other new files in `Tests` | The tests of all this |

## Changed

With the second screen off or not there, the game looks, sounds and plays as Weltall does. What is changed in Weltall's files serves one of these:

- **Parts of the picture that can be left out** of the first screen, because the second shows them: `Display/*Display`, `Battle/Show/BattleShowHud*`, `Menu/MenuPrimitive.h` (`EMenuPart`), `Menu/MenuDrawing.cpp`.
- **Menus on the other screen**: `Display/MenuDisplay`, `Display/GameDisplay`, `Field/FieldRuntimeScreens.cpp`, `Field/FieldScreenLayer.cpp`, `Game/*Program.cpp`. The first screen keeps its picture, and keeps it lit.
- **Menus under a finger**: a few lines in most `Menu/Menu*.cpp`, which say where the things on a screen are and take what a finger chose, as they take a button.
- **Battles under a finger**: `Battle/BattleRuntime` takes a choice where it takes a button; `Game/BattleGameProgram`, `Game/GameLoop` and `Game/GameRun` hand it on. `Battle/BattleTurnMachine` tells when a turn's blows have been shown, so that no figure on the second screen runs ahead of the first.
- **Questions under a finger**: `Field/FieldMessages` takes an answer as it takes a button's, and `Text/MessageLog` tells what was said in which window.
- **Settings**: the rows *Second screen* (`Menu/MenuSettingsPages.cpp`, `Menu/OptionsText.h`, all seven translations in `Menu/Languages`) and their keys (`Game/PlayerSettings.cpp`).
- **Files**: Alcohol images, `.mdf` with `.mds` (`Media/GameLibrary.cpp`); images in a folder that a device hands over (`Media/CdImage.cpp`); the player's folder is `Xenogears DS`, so that the port and Weltall do not write into each other's saves (`Host/PlayerFolders.cpp`).
- **The save folder**: its rows on the Saves page (`Menu/MenuSavePages`, `Menu/OptionsText.h`, the translations); `Game/SaveStore` tells when a save changed, and the File screen whether it is open (`Menu/MenuPrimitive.h`).
- **A handheld**: its own buttons' names (`Input/ButtonGlyphs.cpp`), its gamepad in the player's hands from the start (`Host/PlayerControls`), typing with the keyboard the system shows (`Menu/MenuAchievementsPage`), and no choice where the system leaves none, such as playing on in the background (`Presentation/DisplayOptions.h`, `Media/VoiceLanguage.h`).
- **The SDL frontend**: two windows, Android, the program's name and version. RetroAchievements is told of Weltall, as before, and beside it of this port (`Achievements/Achievements.cpp`).
- **Faults of the engine** that were met on the way: the reverb's sum where it is louder than 32 bits hold, which came out as a crackle (`Sound/SpuReverb.cpp`); two places that looked into an empty array (`Battle/Show/BattleClutAnimation.cpp`, `Field/FieldSceneFrame.cpp`); and at the end of the game the question whether to go on without a save, which came up a few pixels small once the files had been left (`Menu/MenuMainDisc.cpp`). Weltall may want them too.

## Taking over a newer Weltall

1. Clone Weltall and check out the commit above. The changes are what `diff -ru` shows between that clone and this folder.
2. Merge three ways, from that commit, the new one and this folder: `git merge-file <here> <old> <new>` for each file changed on both sides.
3. New commands or screens of the game's menus work with buttons on the second screen at once. For fingers they need their places named, as in the other screens (`MenuTouch.h`).
4. SDL's version is in `Source/WeltallSdl/Kit/Kit.cmake`. If it is a new one, see that the patch still applies, and take the Java files in `../android/app/src/main/java/org/libsdl/app` from the same release.
5. Run the tests with your discs in `Games`. `Tests/WeltallCore/SecondScreen` plays both screens.
6. Change the version and commit at the top of this page.
