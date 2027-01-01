#pragma once

#include <SDL3/SDL_platform_defines.h>

#if defined(SDL_PLATFORM_ANDROID)
#include "Host/DeviceFiles.h"
#include "Host/SaveFolder.h"

#include <functional>

namespace Weltall::Sdl
{
	/** A file the player picked before, opened again by its address. */
	TResult<std::unique_ptr<IByteSource>> OpenPickedFile(const std::string& Address);

	/** The player's files through Android's own pickers, with what the activity does of it (FileTransfers.java). */
	class FAndroidFiles final : private IFilePicker
	{
	public:
		/** Title is the program's, which the files written are called by. InRestored is told, on another thread, that a backup's saves are in their places. */
		FAndroidFiles(FDeviceFiles::FFolders Folders, const char* Title, std::function<void()> InRestored);
		/** The activity tells nothing any more. */
		~FAndroidFiles() override;
		FAndroidFiles(const FAndroidFiles&) = delete;
		FAndroidFiles& operator=(const FAndroidFiles&) = delete;

		FDeviceFiles& Transfers() { return Files; }

	private:
		void Open(EDeviceTransfer Kind, const std::filesystem::path& Path, const std::string& Name) override;
		TResult<std::unique_ptr<IByteSource>> Read(const std::string& Address) override { return OpenPickedFile(Address); }
		void Keep(const std::vector<std::string>& Addresses) override;

		const std::function<void()> Restored;
		FDeviceFiles Files;
	};

	/** The player's save folder through Android's storage, kept in step with the saves here (SaveFolder.java). */
	class FAndroidSaveFolder final : private ISaveFolderStorage
	{
	public:
		FAndroidSaveFolder();
		/** The activity tells nothing any more. */
		~FAndroidSaveFolder() override;
		FAndroidSaveFolder(const FAndroidSaveFolder&) = delete;
		FAndroidSaveFolder& operator=(const FAndroidSaveFolder&) = delete;

		FSaveFolderSync& Sync() { return Synced; }

	private:
		void Choose() override;
		void Forget() override;
		std::string Id() override;
		std::string Place() override;
		TResult<std::vector<std::string>> List() override;
		TResult<std::vector<uint8>> Read(const std::string& Path) override;
		std::optional<FError> Write(const std::string& Path, std::span<const uint8> Bytes) override;
		std::optional<FError> Remove(const std::string& Path) override;

		FSaveFolderSync Synced;
	};
}
#endif
