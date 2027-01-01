#pragma once

#include "Game/GameMenus.h"
#include "Menu/MenuProgram.h"
#include "Menu/MenuTouch.h"
#include "Presentation/DisplayOptions.h"

#include <functional>
#include <optional>

namespace Weltall
{
	class FMenuProgram;
	class IMenuAchievements;
	class IMenuKeys;
	class IMenuTyping;
	class IMenuAssets;
	class IMenuDeviceFiles;
	class IMenuDiscFolder;
	class IMenuSaveFolder;
	class IMenuUpdates;
	struct FPlayerSettings;
	class FPsxExecutable;

	/**
	 * The Menu in the game's loop: each menu the field asks for is the Menu program over the session's
	 * services (its state, random numbers, pad, play clock, text, the kernel's globals and the game's
	 * sound, effect file 0's system effects), its files read from the session's disc as it opens. Each
	 * of its frames is one vertical blank, which the session counts before the menu's code runs. The
	 * menus must outlive the programs they open.
	 */
	class FMenuGameMenus final : public IGameMenus
	{
	public:
		/** The menus of the disc whose kernel is Executable, which must outlive them. */
		explicit FMenuGameMenus(const FPsxExecutable& InExecutable) : Executable(InExecutable) {}

		WELTALLCORE_API TResult<std::unique_ptr<IGameProgram>> Open(FGameSession& Session, const FFieldRequest& Request) override;

		/** The menu running now, whose frames the display draws; null when none is. */
		const FMenuProgram* Running() const { return Current; }

		/** The player has the cards before them in it: it took the saves as they were, and would not see one that came since. */
		WELTALLCORE_API bool ShowsCards() const;

		/**
		 * Told the player's settings as the options screen closes, to keep them for the next session (the session
		 * takes each change at once). None: the menus offer no options screen, the original's Sound in its place.
		 */
		void SetSettingsKept(std::function<void(const FPlayerSettings&)> InKept) { SettingsKept = std::move(InKept); }

		/** Told each change the options screen makes, as it is made, before it is kept: the host's input follows the bindings at once. */
		void SetSettingsFollowed(std::function<void(const FPlayerSettings&)> InFollowed) { SettingsFollowed = std::move(InFollowed); }

		/** The player's keys, which the options screen's Controls page rebinds; none (or no settings kept): no Controls page. It must outlive the menus. */
		void SetKeys(IMenuKeys* InKeys) { Keys = InKeys; }
		void SetAssets(IMenuAssets* InAssets) { Assets = InAssets; }
		/** The device's file picker, for the Saves page; none where the game browses the computer's folders itself. It must outlive the menus. */
		void SetDeviceFiles(IMenuDeviceFiles* InFiles) { DeviceFiles = InFiles; }
		/** The computer's folder dialog for the disc folder, a row of the Saves page; none: no such row. It must outlive the menus. */
		void SetDiscFolder(IMenuDiscFolder* InDiscFolder) { DiscFolder = InDiscFolder; }
		/** The folder the player's saves are kept in step with, rows of the Saves page; none: no such rows. It must outlive the menus. */
		void SetSaveFolder(IMenuSaveFolder* InSaveFolder) { SaveFolder = InSaveFolder; }
		/** Whether a newer version is out, for the Display page and the title; none: no rows for it. It must outlive the menus. */
		void SetUpdates(IMenuUpdates* InUpdates) { NewerVersions = InUpdates; }
		IMenuUpdates* Updates() const { return NewerVersions; }
		/** The game's achievements at RetroAchievements, and the text typed to sign in there: a page of the options screen; none: no such page. They must outlive the menus. */
		void SetAchievements(IMenuAchievements* InAchievements, IMenuTyping* InTyping)
		{
			Achievements = InAchievements;
			Typing = InTyping;
		}
		/** The menus show on a display of their own (IGameMenus::AreElsewhere). */
		void SetElsewhere(bool bInElsewhere) { bElsewhere = bInElsewhere; }
		bool AreElsewhere() const override { return bElsewhere; }
		/** The next menu opened, if it is the Normal Menu, goes to a screen at once; none: it opens as it always does. */
		void Wish(std::optional<FMenuWish> InWish) { Wished = InWish; }
		bool HasWish() const { return Wished.has_value(); }
		/** The fingers on a display that shows the menus, one that is open too; none: they are not touched. It must outlive them. */
		void SetTouch(IMenuTouch* InTouch) { Touch.Now = InTouch; }
		/** The mods the game has found, asked as the options screen's Modding page lists them; none: none found. */
		void SetMods(std::function<FMenuMods()> InMods) { Mods = std::move(InMods); }
		/** Copies the game's example scenes into the Mods folder, over a copy there with its argument; none: the game has none. */
		void SetExampleScenes(std::function<EExampleScenesCopy(bool)> InCopy) { ExampleScenes = std::move(InCopy); }

		/** What the display offers, asked as the options screen opens; none: the screen offers no window sizes. */
		void SetDisplayModes(std::function<FDisplayModes()> InModes) { DisplayModes = std::move(InModes); }

		/** Closes the game, which the title's Exit orb asks for; none: the title has the original's three orbs. */
		void SetQuit(std::function<void()> InQuit) { Quit = std::move(InQuit); }

	private:
		friend class FMenuGameProgram;
		friend class FMenuGameSettings;

		/** The fingers a menu asks about: those there are as it asks, for the display may be switched on and off from the menu itself. */
		struct FTouchNow final : IMenuTouch
		{
			bool IsThere() const override { return Now != nullptr; }
			std::optional<FMenuPoint> TakeTap() override { return Now != nullptr ? Now->TakeTap() : std::nullopt; }
			std::optional<FMenuPull> TakePull() override { return Now != nullptr ? Now->TakePull() : std::nullopt; }
			std::optional<EMenuDeed> TakeDeed() override { return Now != nullptr ? Now->TakeDeed() : std::nullopt; }
			void EndPull() override
			{
				if (Now != nullptr)
				{
					Now->EndPull();
				}
			}
			std::optional<FMenuPoint> TakeLetGo() override { return Now != nullptr ? Now->TakeLetGo() : std::nullopt; }
			std::optional<FMenuPoint> Finger() const override { return Now != nullptr ? Now->Finger() : std::nullopt; }

			IMenuTouch* Now = nullptr;
		};

		const FPsxExecutable& Executable;
		const FMenuProgram* Current = nullptr;
		std::function<void(const FPlayerSettings&)> SettingsKept;
		std::function<void(const FPlayerSettings&)> SettingsFollowed;
		IMenuKeys* Keys = nullptr;
		IMenuAssets* Assets = nullptr;
		IMenuDeviceFiles* DeviceFiles = nullptr;
		IMenuDiscFolder* DiscFolder = nullptr;
		IMenuSaveFolder* SaveFolder = nullptr;
		IMenuUpdates* NewerVersions = nullptr;
		IMenuAchievements* Achievements = nullptr;
		IMenuTyping* Typing = nullptr;
		FTouchNow Touch;
		bool bElsewhere = false;
		std::optional<FMenuWish> Wished;
		std::function<FMenuMods()> Mods;
		std::function<EExampleScenesCopy(bool)> ExampleScenes;
		std::function<FDisplayModes()> DisplayModes;
		std::function<void()> Quit;
	};
}
