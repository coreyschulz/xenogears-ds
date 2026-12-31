#pragma once

#include "Foundation/Report.h"

#include <filesystem>

namespace Weltall
{
	/** Where a player's settings, saves and save states are kept. */
	struct FPlayerProfile
	{
		/** The folder of the settings' file. */
		std::filesystem::path Settings;
		std::filesystem::path Saves;
		/** In the program's own folder, where everything else the program writes belongs then. */
		bool bPortable = false;

		WELTALLCORE_API std::filesystem::path SettingsFile() const;
		/** The save states' folder: beside the saves'. */
		WELTALLCORE_API std::filesystem::path States() const;
		/** The folder of the player's account at RetroAchievements and the pictures fetched from there: beside the settings' file. */
		WELTALLCORE_API std::filesystem::path Achievements() const;
	};

	/**
	 * A desktop user's profile, where the system keeps programs' data. It is this port's own: Weltall's, which a player may
	 * have too, is neither read nor moved. Base is Windows' folder of local application data, and the user's home folder
	 * elsewhere (Linux keeps to XDG's variables where they are set).
	 */
	WELTALLCORE_API FPlayerProfile UserProfile(const std::filesystem::path& Base);

	/**
	 * The profile of a program in the folder Program: its folder Portable where the player made one, which the user's
	 * profile is copied into on first use (PortableProfile.h); the user's own (UserProfile) where there is none, or,
	 * reported, where it could not be copied.
	 */
	WELTALLCORE_API FPlayerProfile ProfileOfProgram(const std::filesystem::path& Program, const std::filesystem::path& Base, const FReportLine& Report);

	/** The folders beside Games that the player fills, whatever the case of their letters (FolderIgnoringCase). */
	WELTALLCORE_API std::filesystem::path ModsFolderBeside(const std::filesystem::path& Games);
	WELTALLCORE_API std::filesystem::path AssetsFolderBeside(const std::filesystem::path& Games);
}
