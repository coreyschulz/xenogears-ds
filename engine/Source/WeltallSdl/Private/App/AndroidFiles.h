#pragma once

#include <SDL3/SDL_platform_defines.h>

#if defined(SDL_PLATFORM_ANDROID)
#include "Host/DeviceFiles.h"

namespace Weltall::Sdl
{
	/** A file the player picked before, opened again by its address. */
	TResult<std::unique_ptr<IByteSource>> OpenPickedFile(const std::string& Address);

	/** The player's files through Android's own pickers, with what the activity does of it (FileTransfers.java). */
	class FAndroidFiles final : private IFilePicker
	{
	public:
		/** Title is the program's, which the files written are called by. */
		FAndroidFiles(FDeviceFiles::FFolders Folders, const char* Title);
		/** The activity tells nothing any more. */
		~FAndroidFiles() override;
		FAndroidFiles(const FAndroidFiles&) = delete;
		FAndroidFiles& operator=(const FAndroidFiles&) = delete;

		FDeviceFiles& Transfers() { return Files; }

	private:
		void Open(EDeviceTransfer Kind, const std::filesystem::path& Path, const std::string& Name) override;
		TResult<std::unique_ptr<IByteSource>> Read(const std::string& Address) override { return OpenPickedFile(Address); }
		void Keep(const std::vector<std::string>& Addresses) override;

		FDeviceFiles Files;
	};
}
#endif
