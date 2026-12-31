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

	FAndroidFiles::FAndroidFiles(FDeviceFiles::FFolders Folders, const char* Title) : Files(*this, std::move(Folders), Title, LogReport)
	{
		SdlKit::AndroidHost::FTransferEars Ears;
		Ears.Told = [this](SdlKit::AndroidHost::FTransferTold Told)
		{
			Files.Tell({static_cast<EDeviceTransfer>(Told.Kind), static_cast<ETransferState>(Told.State), static_cast<ETransferFailure>(Told.Failure),
				std::move(Told.Name), Told.File, Told.Files, static_cast<uint64>(Told.Copied), static_cast<uint64>(Told.Total), std::move(Told.Detail)});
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
}
#endif
