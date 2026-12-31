#include "App/PlayerFiles.h"

#include "Kit/ProgramFolders.h"
#include "Mods/DeviceMods.h"

#include <SDL3/SDL_platform_defines.h>

namespace Weltall::Sdl
{
	namespace
	{
		FPlayerProfile FindProfile()
		{
			const std::filesystem::path Program = SdlKit::ProgramFolder();
#if defined(SDL_PLATFORM_IOS) || defined(SDL_PLATFORM_ANDROID)
			// Where the player reaches their saves and the log: through the Files app, or from a computer.
			return {Program / "Settings", Program / "Saves"};
#else
			return ProfileOfProgram(Program, SdlKit::UserFolder(), LogReport);
#endif
		}

		/** Games, beside which the mods lie: once the changes to them that waited for this start are made. */
		const std::filesystem::path& WithModsChanged(const std::filesystem::path& Games)
		{
#if defined(SDL_PLATFORM_ANDROID)
			FinishModChanges(Games.parent_path());
#endif
			return Games;
		}
	}

	FPlayerFiles::FPlayerFiles(const std::filesystem::path& Games)
		: Profile(FindProfile()),
		Log(Profile.Settings / "Logs"),
		Content(SdlKit::ContentFolder()),
		Settings(Profile.SettingsFile(), LogReport),
		Discs(Games, SdlKit::ProgramFolder(), Settings.Settings().DiscFolder, LogReport, Settings.Settings().GameLanguage),
		Mods(WithModsChanged(Games), Settings.Settings(), LogReport)
	{
	}

	void FPlayerFiles::OpenSaves()
	{
		const EDiscEdition Edition = Discs.Library().PlayedEdition();
		Saves.emplace(EditionFolder(Profile.Saves, Edition));
		States.emplace(EditionFolder(Profile.States(), Edition));
	}
}
