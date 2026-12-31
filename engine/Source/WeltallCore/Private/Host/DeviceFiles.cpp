#include "Host/DeviceFiles.h"

#include "Foundation/PathText.h"
#include "Foundation/ZipArchive.h"
#include "Host/PlayerMods.h"
#include "Host/SettingsKeeper.h"

#include <algorithm>
#include <ctime>
#include <system_error>
#include <utility>

namespace Weltall
{
	namespace
	{
		bool IsModTransfer(EDeviceTransfer Kind)
		{
			return Kind == EDeviceTransfer::ModZip || Kind == EDeviceTransfer::ModFolder;
		}

		/** Today, as a file's name has it. */
		std::string Today()
		{
			const std::time_t Now = std::time(nullptr);
			std::tm Local{};
#if defined(_WIN32)
			localtime_s(&Local, &Now);
#else
			localtime_r(&Now, &Local);
#endif
			char Text[16] = "";
			std::strftime(Text, sizeof(Text), "%Y-%m-%d", &Local);
			return Text;
		}

		std::string Dated(const std::string& Title, const char* What)
		{
			return Title + " " + What + " " + Today() + ".zip";
		}
	}

	FDeviceFiles::FDeviceFiles(IFilePicker& InPicker, FFolders InFolders, std::string InTitle, FReportLine InReport)
		: Picker(InPicker), Folders(std::move(InFolders)), Title(std::move(InTitle)), Report(std::move(InReport))
	{
		Worker.Start([this]() { ListAfterChange(); });
	}

	FTransferStatus FDeviceFiles::Status() const
	{
		const std::lock_guard Lock(Access);
		return Current;
	}

	std::vector<FModItem> FDeviceFiles::Mods() const
	{
		const std::lock_guard Lock(Access);
		return Listed;
	}

	bool FDeviceFiles::Start(EDeviceTransfer Kind, const std::filesystem::path& File)
	{
		std::filesystem::path Path;
		std::string Name;
		switch (Kind)
		{
		case EDeviceTransfer::Discs:
		case EDeviceTransfer::DiscFolder:
			return false;
		case EDeviceTransfer::BackUp:
			Path = Folders.Saves;
			Name = Dated(Title, "saves");
			break;
		case EDeviceTransfer::Restore:
			Path = Folders.Saves;
			break;
		case EDeviceTransfer::Log:
			Path = Folders.Logs;
			Name = Dated(Title, "logs");
			break;
		case EDeviceTransfer::ImportFile:
			Path = Folders.Import;
			break;
		case EDeviceTransfer::CardImage:
			Path = File;
			Name = PathText(File.filename());
			break;
		case EDeviceTransfer::ModZip:
		case EDeviceTransfer::ModFolder:
			// Emptied, then filled, by what copies.
			Path = IncomingModFolder(Folders.Root);
			break;
		}
		{
			const std::lock_guard Lock(Access);
			if (Current.Running())
			{
				return false;
			}
			const uint64 Revision = Current.Revision;
			Current = {};
			Current.Kind = Kind;
			Current.State = ETransferState::Picking;
			Current.Name = Name;
			Current.Revision = Revision + 1;
			bBegun = true;
			bUntoldEnd = false;
			Linked.reset();
		}
		if (Kind == EDeviceTransfer::ImportFile)
		{
			std::error_code Ignored;
			std::filesystem::remove_all(Path, Ignored);
		}
		Picker.Open(Kind, Path, Name);
		return true;
	}

	bool FDeviceFiles::TakeUntoldEnd()
	{
		const std::lock_guard Lock(Access);
		return std::exchange(bUntoldEnd, false);
	}

	void FDeviceFiles::Tell(FTransferNews News)
	{
		const bool bModCopied = IsModTransfer(News.Kind) && News.State == ETransferState::Done;
		std::optional<FAddedMod> New;
		if (bModCopied)
		{
			{
				const std::lock_guard Lock(Access);
				New = std::exchange(Linked, std::nullopt);
			}
			if (!New)
			{
				New = AddCopied(News);
			}
		}
		else if (News.State == ETransferState::Failed)
		{
			Report(EReport::Warning, "A file transfer failed (" + std::to_string(static_cast<int>(News.Failure)) + ") at " + News.Name + ": " + News.Detail);
			if (IsModTransfer(News.Kind))
			{
				// What was copied until then may be all the room the device had left.
				std::error_code Ignored;
				std::filesystem::remove_all(IncomingModFolder(Folders.Root), Ignored);
			}
		}
		else if (News.State == ETransferState::Done)
		{
			Report(EReport::Note, "A file transfer copied " + std::to_string(News.Files) + " files, " + std::to_string(News.Copied) + " bytes");
		}
		{
			const std::lock_guard Lock(Access);
			Current.Kind = News.Kind;
			Current.State = News.State;
			Current.Failure = News.Failure;
			Current.File = News.File;
			Current.Files = News.Files;
			Current.Copied = News.Copied;
			Current.Total = News.Total;
			Current.Added = New;
			bUntoldEnd = !bBegun && (News.State == ETransferState::Done || News.State == ETransferState::Failed);
			if (News.Kind == EDeviceTransfer::ImportFile && News.State == ETransferState::Done)
			{
				Current.Picked = Folders.Import / TextPath(News.Name);
			}
			Current.Name = std::move(News.Name);
			++Current.Revision;
			if (New)
			{
				Added.push_back(New->Content);
			}
		}
		if (bModCopied)
		{
			ListAfterChange();
		}
	}

	std::optional<FAddedMod> FDeviceFiles::AddCopied(FTransferNews& News)
	{
		FModAddition Addition = AddMod(IncomingModFolder(Folders.Root), Folders.Root, News.Name);
		if (!Addition.Added)
		{
			News.State = ETransferState::Failed;
			News.Failure = Addition.Failure == EModAddFailure::NotAMod ? ETransferFailure::NotAMod : ETransferFailure::Unwritable;
			Report(EReport::Warning, "Nothing was added from " + News.Name + ": " + Addition.Detail);
			return std::nullopt;
		}
		Report(EReport::Note, "Added from " + News.Name + ": " + Addition.Added->Name + ", " + std::to_string(Addition.Added->Files) + " files" +
			(Addition.Added->bOnRestart ? ", in use from the next start" : ""));
		return std::move(Addition.Added);
	}

	bool FDeviceFiles::LinkPack(std::unique_ptr<IByteSource> Zip, const std::string& Name, const std::string& Address)
	{
		if (!Zip || Zip->Size() < LeastLinkedPackBytes)
		{
			return false;
		}
		const uint64 Bytes = Zip->Size();
		const auto Archive = FZipArchive::Open(std::move(Zip));
		if (!Archive)
		{
			Report(EReport::Note, Name + " is not read where it is: " + Archive.Error().Message);
			return false;
		}
		FModAddition Addition = Weltall::LinkPack(**Archive, {Address, Bytes}, Folders.Root, Name);
		if (!Addition.Added)
		{
			Report(EReport::Note, Name + " is not read where it is: " + Addition.Detail);
			return false;
		}
		Report(EReport::Note, "Added " + Name + ", read where it is: " + std::to_string(Addition.Added->Files) + " files, " + std::to_string(Bytes) + " bytes");
		const std::lock_guard Lock(Access);
		Linked = std::move(Addition.Added);
		return true;
	}

	EModRemoval FDeviceFiles::RemoveMod(const std::filesystem::path& Path)
	{
		if (Status().Running())
		{
			return EModRemoval::Failed;
		}
		const EModRemoval Removal = Weltall::RemoveMod(Folders.Root, Path);
		Report(EReport::Note, "Removing " + PathText(Path) + ": " +
			(Removal == EModRemoval::Removed ? "removed" : Removal == EModRemoval::OnRestart ? "removed from the next start" : "failed"));
		if (Removal == EModRemoval::Removed && !Path.empty() && *Path.begin() == "Assets")
		{
			const std::lock_guard Lock(Access);
			bReload = true;
		}
		Worker.Start([this]() { ListAfterChange(); });
		return Removal;
	}

	void FDeviceFiles::ListAfterChange()
	{
		uint64 Listing = 0;
		{
			const std::lock_guard Lock(Access);
			Listing = ++Listings;
		}
		Picker.Keep(LinkedPackAddresses(Folders.Root));
		std::vector<FModItem> Found = ListMods(Folders.Root, [this](const std::string& Address) { return Picker.Read(Address); });
		{
			const std::lock_guard Lock(Access);
			if (Listing > ListedBy)
			{
				Listed = std::move(Found);
				ListedBy = Listing;
				++Current.Revision;
			}
		}
		DeleteRemovedMods(Folders.Root);
	}

	void FDeviceFiles::Follow(FPlayerMods& PlayerMods, FSettingsKeeper& Settings, const std::function<void()>& Reload)
	{
		std::vector<EAddedContent> New;
		bool bAgain = false;
		{
			const std::lock_guard Lock(Access);
			New.swap(Added);
			bAgain = std::exchange(bReload, false);
		}
		if (New.empty() && !bAgain)
		{
			return;
		}
		const auto Has = [&New](EAddedContent Content) { return std::ranges::find(New, Content) != New.end(); };
		const bool bWorks = Has(EAddedContent::PerfectWorks);
		const bool bPack = Has(EAddedContent::Textures) || Has(EAddedContent::Music) || Has(EAddedContent::Folders);
		if (bWorks || Has(EAddedContent::Folders))
		{
			PlayerMods.FindAgain();
		}
		FPlayerSettings Changed = Settings.Settings();
		const bool bUsed = Changed.bExternalAssets;
		if ((bWorks && !Changed.PerfectWorks.bEnabled) || (bPack && !bUsed))
		{
			Changed.PerfectWorks.bEnabled = Changed.PerfectWorks.bEnabled || bWorks;
			Changed.bExternalAssets = bUsed || bPack;
			Settings.Change(Changed);
		}
		// Those just switched on were found with it.
		if (bUsed && (bPack || bAgain))
		{
			Reload();
		}
	}
}
