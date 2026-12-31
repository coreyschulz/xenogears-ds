#pragma once

#include <filesystem>

namespace SdlKit
{
	/** The folder the program's own content is in: the program's, its application bundle's resources, or on Android where the app unpacks it. */
	std::filesystem::path ContentFolder();

	/** The folder the player sees the program in, and what they put beside it: on iOS and Android, which show them none, the app's documents and its shared files. */
	std::filesystem::path ProgramFolder();

	/** The folder the user's own files of any program are under: the local application data on Windows, elsewhere the home. */
	std::filesystem::path UserFolder();
}
