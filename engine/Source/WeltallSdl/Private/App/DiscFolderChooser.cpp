#include "App/DiscFolderChooser.h"

#include "Foundation/PathText.h"
#include "Host/GameDiscs.h"
#include "Host/SettingsKeeper.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_platform_defines.h>
#include <SDL3/SDL_system.h>

namespace Weltall::Sdl
{
	FDiscFolderChooser::FDiscFolderChooser(SDL_Window* InWindow, const FGameDiscs& InDiscs, FSettingsKeeper& InSettings)
		: Window(InWindow), Discs(InDiscs), Settings(InSettings)
	{
	}

	bool FDiscFolderChooser::CanChoose() const
	{
		return SdlKit::FFolderDialog::IsAvailable();
	}

	bool FDiscFolderChooser::Choose()
	{
		return CanChoose() && Dialog.Open(Window, PathText(Discs.Chosen().empty() ? Discs.Games() : Discs.Chosen()));
	}

	bool FDiscFolderChooser::IsChoosing() const
	{
		return Dialog.IsOpen();
	}

	std::string FDiscFolderChooser::Folder() const
	{
#if defined(SDL_PLATFORM_ANDROID)
		// A folder of the app's own stands for the player's, whose path it has below a number (DiscFolder.java).
		const char* const Internal = SDL_GetAndroidInternalStoragePath();
		const std::filesystem::path Within = Discs.Chosen().lexically_relative(std::filesystem::path(Internal ? Internal : "") / "Discs");
		if (!Within.empty() && *Within.begin() != "..")
		{
			return PathText(Within.lexically_relative(*Within.begin()));
		}
#endif
		return PathText(Discs.Chosen());
	}

	bool FDiscFolderChooser::Follow()
	{
		const std::optional<std::string> Chosen = Dialog.TakeChosen();
		if (Chosen)
		{
			SDL_Log("Disc folder chosen: %s", Chosen->c_str());
			Settings.KeepDiscFolder(*Chosen);
		}
		return Chosen.has_value();
	}
}
