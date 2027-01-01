#include "App/AndroidFiles.h"

#if defined(SDL_PLATFORM_ANDROID)
#include "Foundation/DescriptorByteSource.h"
#include "Foundation/PathText.h"
#include "Host/LogReport.h"
#include "Kit/AndroidHost.h"

#include <utility>

namespace Weltall::Sdl
{
	TResult<std::unique_ptr<IByteSource>> OpenPickedFile(const std::string& Address)
	{
		const int Descriptor = SdlKit::AndroidHost::OpenPicked(Address);
		if (Descriptor < 0)
		{
			return MakeError("the file was moved or deleted (" + Address + ")");
		}
		auto File = FDescriptorByteSource::Take(Descriptor);
		return File ? TResult<std::unique_ptr<IByteSource>>(std::move(*File)) : File.Error();
	}

	FAndroidFiles::FAndroidFiles(FDeviceFiles::FFolders Folders, const char* Title, std::function<void()> InRestored)
		: Restored(std::move(InRestored)), Files(*this, std::move(Folders), Title, LogReport)
	{
		SdlKit::AndroidHost::FTransferEars Ears;
		Ears.Told = [this](SdlKit::AndroidHost::FTransferTold Told)
		{
			const bool bRestored = static_cast<EDeviceTransfer>(Told.Kind) == EDeviceTransfer::Restore && static_cast<ETransferState>(Told.State) == ETransferState::Done;
			Files.Tell({static_cast<EDeviceTransfer>(Told.Kind), static_cast<ETransferState>(Told.State), static_cast<ETransferFailure>(Told.Failure),
				std::move(Told.Name), Told.File, Told.Files, static_cast<uint64>(Told.Copied), static_cast<uint64>(Told.Total), std::move(Told.Detail)});
			if (bRestored)
			{
				Restored();
			}
		};
		Ears.Link = [this](int Descriptor, const std::string& Name, const std::string& Address)
		{
			auto Zip = FDescriptorByteSource::Take(Descriptor);
			return Zip && Files.LinkPack(std::move(*Zip), Name, Address);
		};
		SdlKit::AndroidHost::SetTransferEars(std::move(Ears));
	}

	FAndroidFiles::~FAndroidFiles()
	{
		SdlKit::AndroidHost::SetTransferEars({});
	}

	void FAndroidFiles::Open(EDeviceTransfer Kind, const std::filesystem::path& Path, const std::string& Name)
	{
		SdlKit::AndroidHost::StartTransfer(static_cast<int>(Kind), PathText(Path), Name);
	}

	void FAndroidFiles::Keep(const std::vector<std::string>& Addresses)
	{
		SdlKit::AndroidHost::KeepPicked(Addresses);
	}

	FAndroidSaveFolder::FAndroidSaveFolder() : Synced(*this, LogReport)
	{
		SdlKit::AndroidHost::SetSaveFolderChosen([this]() { Synced.Chosen(); });
	}

	FAndroidSaveFolder::~FAndroidSaveFolder()
	{
		SdlKit::AndroidHost::SetSaveFolderChosen({});
		// What is under way asks this for files to its end.
		Synced.Finish();
	}

	void FAndroidSaveFolder::Choose()
	{
		SdlKit::AndroidHost::ChooseSaveFolder();
	}

	void FAndroidSaveFolder::Forget()
	{
		SdlKit::AndroidHost::ForgetSaveFolder();
	}

	std::string FAndroidSaveFolder::Id()
	{
		return SdlKit::AndroidHost::SaveFolder().Id;
	}

	std::string FAndroidSaveFolder::Place()
	{
		return SdlKit::AndroidHost::SaveFolder().Place;
	}

	TResult<std::vector<std::string>> FAndroidSaveFolder::List()
	{
		std::optional<std::vector<std::string>> Files = SdlKit::AndroidHost::ListSaveFolder();
		return Files ? TResult<std::vector<std::string>>(std::move(*Files)) : MakeError("it was moved or deleted, or may not be read any more");
	}

	TResult<std::vector<uint8>> FAndroidSaveFolder::Read(const std::string& Path)
	{
		const std::optional<std::string> Bytes = SdlKit::AndroidHost::ReadSaveFolder(Path);
		return Bytes ? TResult<std::vector<uint8>>(std::vector<uint8>(Bytes->begin(), Bytes->end())) : MakeError(Path + " cannot be read");
	}

	std::optional<FError> FAndroidSaveFolder::Write(const std::string& Path, std::span<const uint8> Bytes)
	{
		return SdlKit::AndroidHost::WriteSaveFolder(Path, std::string(Bytes.begin(), Bytes.end())) ? std::nullopt : std::optional(MakeError("the storage refused it"));
	}

	std::optional<FError> FAndroidSaveFolder::Remove(const std::string& Path)
	{
		return SdlKit::AndroidHost::RemoveSaveFolder(Path) ? std::nullopt : std::optional(MakeError("it cannot be removed"));
	}
}
#endif
