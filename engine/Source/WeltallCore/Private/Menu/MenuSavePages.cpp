#include "Menu/MenuSavePages.h"

#include "Game/SaveStore.h"
#include "Menu/MenuResources.h"
#include "Menu/MenuSaveCards.h"
#include "Menu/OptionsText.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

namespace Weltall
{
	namespace
	{
		namespace Text = OptionsText::Saves;

		/** The rows the Saves page may have; those it has are SavesRows, the first two always at their numbers. */
		namespace SavesRow
		{
			enum : int32 { Import, Export, DiscFolder, Conflict, SaveFolder, SyncNow, StopSync, DeviceHeading, AddDiscs, AddDiscFolder, BackUp, Restore, SaveLog };
		}

		/** The Saves page's row of a transfer; none for the Modding page's. */
		std::optional<int32> TransferRow(EDeviceTransfer Kind)
		{
			switch (Kind)
			{
			case EDeviceTransfer::Discs: return SavesRow::AddDiscs;
			case EDeviceTransfer::DiscFolder: return SavesRow::AddDiscFolder;
			case EDeviceTransfer::BackUp: return SavesRow::BackUp;
			case EDeviceTransfer::Restore: return SavesRow::Restore;
			case EDeviceTransfer::Log: return SavesRow::SaveLog;
			case EDeviceTransfer::ImportFile: return SavesRow::Import;
			case EDeviceTransfer::CardImage: return SavesRow::Export;
			case EDeviceTransfer::ModZip:
			case EDeviceTransfer::ModFolder:
				return std::nullopt;
			}
			return std::nullopt;
		}

		namespace ImportRow
		{
			enum : int32 { Into, Copy, FirstSave };
		}

		/** A name shown in a row before its value, and a help line: in the font's 8-pixel letters. */
		constexpr int32 RowLetters = 25;
		constexpr int32 LineLetters = 30;
		constexpr int32 TitleLetters = 22;
		/** A row's value: the disc folder's name. */
		constexpr int32 ValueLetters = 12;
		constexpr uint32 VblanksPerSecond = 60;

		std::string CardName(int32 Store)
		{
			return OptionsText::Fill(Text::Card, {std::to_string(Store + 1)});
		}

		/** A row as the screen shows it: the words' label and help, and its value. */
		FSettingsRow RowOfWords(const OptionsText::FRow& Words, std::string Value = {})
		{
			return {std::string(Words.Label), std::move(Value), OptionsText::Fill(Words.Help)};
		}

		std::string PlayTime(uint32 Vblanks)
		{
			const uint32 Seconds = Vblanks / VblanksPerSecond;
			char Text[40];
			std::snprintf(Text, sizeof Text, "%u:%02u:%02u", Seconds / 3600, Seconds / 60 % 60, Seconds % 60);
			return Text;
		}

		std::string NumberInCard(int32 Slot)
		{
			char Text[16];
			std::snprintf(Text, sizeof Text, "No.%02d", Slot + 1);
			return Text;
		}

		std::string SaveNumber(const FOriginalSave& Save)
		{
			return NumberInCard(Save.CardSlot());
		}

		std::string SaveCount(int32 Count)
		{
			return OptionsText::Counted(Text::OneSave, Text::ManySaves, Count);
		}

		std::string FileCount(int32 Count)
		{
			return OptionsText::Counted(Text::OneFile, Text::ManyFiles, Count);
		}

		/** What a transfer's row tells while it runs, and at its end; nothing once cancelled. */
		std::optional<std::array<std::string, 3>> TransferLines(const FTransferStatus& Status)
		{
			const std::string Name = OptionsText::Shorten(FFileBrowser::DisplayName(Status.Name), LineLetters);
			switch (Status.State)
			{
			case ETransferState::Picking:
				return OptionsText::Fill(Text::Picking);
			case ETransferState::Copying:
				if (Status.Kind == EDeviceTransfer::DiscFolder && Status.Files == 0)
				{
					// The folder's disc images are counted before any is copied.
					return OptionsText::Fill(Text::ScanningDiscs, {Name, std::to_string(Status.File)});
				}
				return OptionsText::Fill(Text::Copying, {std::to_string(std::max(Status.File, 1)), std::to_string(std::max(Status.Files, 1)), Name, std::to_string(Status.Percent())});
			case ETransferState::Done:
				switch (Status.Kind)
				{
				case EDeviceTransfer::Discs:
				case EDeviceTransfer::DiscFolder:
					return OptionsText::Fill(Text::DiscsCopied, {FileCount(Status.Files)});
				case EDeviceTransfer::BackUp: return OptionsText::Fill(Text::BackedUp, {FileCount(Status.Files)});
				case EDeviceTransfer::Restore: return OptionsText::Fill(Text::Restored, {FileCount(Status.Files)});
				case EDeviceTransfer::Log: return OptionsText::Fill(Text::LogSaved);
				case EDeviceTransfer::CardImage: return OptionsText::Fill(Text::CardSaved, {Name});
				case EDeviceTransfer::ImportFile:
				case EDeviceTransfer::ModZip:
				case EDeviceTransfer::ModFolder:
					return std::nullopt;
				}
				return std::nullopt;
			case ETransferState::Failed:
			{
				if (Status.Failure == ETransferFailure::NoSaves)
				{
					return OptionsText::Fill(Text::NothingToBackUp);
				}
				const std::size_t Failure = static_cast<std::size_t>(Status.Failure);
				if (Failure == 0 || Failure > Text::Failures.size() || Text::Failures[Failure - 1].IsEmpty())
				{
					return std::nullopt;
				}
				return OptionsText::Fill(Text::Failures[Failure - 1], {Name});
			}
			case ETransferState::Idle:
			case ETransferState::Cancelled:
				return std::nullopt;
			}
			return std::nullopt;
		}

		/** The user's home: where browsing starts the first time. */
		std::filesystem::path Home()
		{
#ifdef _WIN32
			wchar_t* Value = nullptr;
			std::size_t Length = 0;
			if (_wdupenv_s(&Value, &Length, L"USERPROFILE") == 0 && Value != nullptr)
			{
				const std::filesystem::path Folder(Value);
				std::free(Value);
				return Folder;
			}
#else
			if (const char* Value = std::getenv("HOME"))
			{
				return Value;
			}
#endif
			std::error_code Error;
			return std::filesystem::current_path(Error);
		}

		std::optional<std::vector<uint8>> ReadFile(const std::filesystem::path& Path)
		{
			std::ifstream File(Path, std::ios::binary);
			if (!File)
			{
				return std::nullopt;
			}
			return std::vector<uint8>((std::istreambuf_iterator<char>(File)), std::istreambuf_iterator<char>());
		}
	}

	FMenuSavePages::FMenuSavePages(FSaveStore& InSaves, const FMenuResources& InResources, IMenuDeviceFiles* InFiles, IMenuDiscFolder* InDiscFolder,
		IMenuSaveFolder* InSaveFolder)
		: Saves(InSaves), Resources(InResources), Files(InFiles), DiscFolder(InDiscFolder), SaveFolder(InSaveFolder)
	{
		if (DiscFolder != nullptr)
		{
			ShownDiscFolder = DiscFolder->Folder();
			bShownChoosing = DiscFolder->IsChoosing();
		}
		if (SaveFolder != nullptr)
		{
			ShownSaveFolder = SaveFolder->Status();
		}
	}

	std::string FMenuSavePages::Title() const
	{
		switch (Shown)
		{
		case ESavesPage::Saves:
			return std::string(OptionsText::Titles::Saves);
		case ESavesPage::Browse:
			return OptionsText::Shorten(Browser->FolderName(), TitleLetters);
		case ESavesPage::Import:
			return std::string(OptionsText::Titles::Import);
		}
		return {};
	}

	std::vector<int32> FMenuSavePages::SavesRows() const
	{
		std::vector<int32> Rows{SavesRow::Import, SavesRow::Export};
		if (DiscFolder != nullptr)
		{
			Rows.push_back(SavesRow::DiscFolder);
		}
		if (SaveFolder != nullptr)
		{
			if (!ShownSaveFolder.Conflicts.empty())
			{
				Rows.push_back(SavesRow::Conflict);
			}
			Rows.push_back(SavesRow::SaveFolder);
			if (ShownSaveFolder.State != ESaveFolderState::None)
			{
				Rows.insert(Rows.end(), {SavesRow::SyncNow, SavesRow::StopSync});
			}
		}
		if (Files != nullptr)
		{
			Rows.push_back(SavesRow::DeviceHeading);
			if (DiscFolder == nullptr)
			{
				Rows.insert(Rows.end(), {SavesRow::AddDiscs, SavesRow::AddDiscFolder});
			}
			Rows.insert(Rows.end(), {SavesRow::BackUp, SavesRow::Restore, SavesRow::SaveLog});
		}
		return Rows;
	}

	std::optional<int32> FMenuSavePages::RowOfTransfer(EDeviceTransfer Kind) const
	{
		const std::vector<int32> Here = SavesRows();
		const std::optional<int32> Row = TransferRow(Kind);
		const auto Found = Row ? std::find(Here.begin(), Here.end(), *Row) : Here.end();
		return Found == Here.end() ? std::nullopt : std::optional(static_cast<int32>(Found - Here.begin()));
	}

	FSettingsRow FMenuSavePages::SavesRowOf(int32 Kind) const
	{
		switch (Kind)
		{
		case SavesRow::Import:
			return RowOfWords(Text::Import);
		case SavesRow::Export:
		{
			FSettingsRow Export = RowOfWords(Text::Export, CardName(ExportStore));
			if (Files != nullptr)
			{
				Export.Help = OptionsText::Fill(Text::ExportPickedHelp);
			}
			return Export;
		}
		case SavesRow::DiscFolder:
			return DiscFolderRow();
		case SavesRow::Conflict:
		case SavesRow::SaveFolder:
		case SavesRow::SyncNow:
		case SavesRow::StopSync:
			return SaveFolderRowOf(Kind);
		case SavesRow::DeviceHeading:
		{
			FSettingsRow Heading;
			Heading.Label = std::string(Text::DeviceHeading);
			Heading.bHeading = true;
			return Heading;
		}
		case SavesRow::AddDiscs:
			return RowOfWords(Text::AddDiscs);
		case SavesRow::AddDiscFolder:
			return RowOfWords(Text::AddDiscFolder);
		case SavesRow::BackUp:
			return RowOfWords(Text::BackUp);
		case SavesRow::Restore:
		{
			FSettingsRow Restore = RowOfWords(Text::Restore);
			if (bRestoreAsked)
			{
				Restore.Help = OptionsText::Fill(Text::RestoreAsked);
			}
			return Restore;
		}
		default:
			return RowOfWords(Text::SaveLog);
		}
	}

	std::vector<FSettingsRow> FMenuSavePages::Rows() const
	{
		std::vector<FSettingsRow> Rows;
		switch (Shown)
		{
		case ESavesPage::Saves:
			for (const int32 Kind : SavesRows())
			{
				Rows.push_back(SavesRowOf(Kind));
			}
			if (Files != nullptr)
			{
				TellTransfer(Rows);
			}
			break;
		case ESavesPage::Browse:
			for (const FBrowserEntry& Entry : Browser->Entries())
			{
				switch (Entry.Kind)
				{
				case FBrowserEntry::EKind::Up:
					Rows.push_back(RowOfWords(Text::Up));
					break;
				case FBrowserEntry::EKind::Folder:
					Rows.push_back({OptionsText::Shorten(Entry.Name, RowLetters), std::string(Browser->Folder().empty() ? Text::Drive : Text::Folder), OptionsText::BreakName(Entry.Name)});
					break;
				case FBrowserEntry::EKind::File:
					Rows.push_back({OptionsText::Shorten(Entry.Name, RowLetters), "", OptionsText::BreakName(Entry.Name)});
					break;
				}
			}
			if (Rows.empty())
			{
				Rows.push_back({std::string(Text::NoFolders), "", {"", "", ""}});
			}
			break;
		case ESavesPage::Import:
		{
			Rows.push_back(RowOfWords(Text::Into, CardName(IntoStore)));
			const int32 Replacing = Replaced(IntoStore);
			FSettingsRow Copy = RowOfWords(Text::Copy);
			Copy.Label = OptionsText::Fill(Text::Copy.Label, {SaveCount(static_cast<int32>(Picked.size()))});
			if (Replacing > 0)
			{
				Copy.Value = OptionsText::Fill(Text::Overwrites, {std::to_string(Replacing)});
				Copy.Help = OptionsText::Fill(Text::OverwriteHelp, {CardName(IntoStore), ReplacedNumbers(IntoStore)});
			}
			if (bReplaceAsked)
			{
				Copy.Help = OptionsText::Fill(Text::OverwriteAsked, {CardName(IntoStore), ReplacedNumbers(IntoStore)});
			}
			Rows.push_back(std::move(Copy));
			for (const FOriginalSave& Save : Picked)
			{
				Rows.push_back({SaveNumber(Save), PlayTime(Save.PlayTime()), OptionsText::Fill(Text::SaveHelp, {SaveNumber(Save), PlayTime(Save.PlayTime())})});
			}
			break;
		}
		}
		if (ToldRow >= 0 && ToldRow < static_cast<int32>(Rows.size()))
		{
			Rows[static_cast<std::size_t>(ToldRow)].Help = Told;
		}
		return Rows;
	}

	bool FMenuSavePages::Step(int32 Row, int32 Direction)
	{
		if (Shown == ESavesPage::Saves)
		{
			const std::vector<int32> Here = SavesRows();
			if (Row >= 0 && Row < static_cast<int32>(Here.size()) && Here[static_cast<std::size_t>(Row)] == SavesRow::Conflict)
			{
				bKeepFolders = !bKeepFolders;
				bConflictAsked = false;
				return true;
			}
		}
		int32* Store = nullptr;
		if (Shown == ESavesPage::Saves && Row == SavesRow::Export)
		{
			Store = &ExportStore;
		}
		else if (Shown == ESavesPage::Import && Row == ImportRow::Into)
		{
			Store = &IntoStore;
		}
		if (Store == nullptr)
		{
			return false;
		}
		*Store = (*Store + Direction + FSaveStore::StoreCount) % FSaveStore::StoreCount;
		bReplaceAsked = false;
		ToldRow = -1;
		return true;
	}

	bool FMenuSavePages::Activate(int32 Row)
	{
		switch (Shown)
		{
		case ESavesPage::Saves:
		{
			const std::vector<int32> Here = SavesRows();
			if (Row < 0 || Row >= static_cast<int32>(Here.size()))
			{
				return false;
			}
			switch (Here[static_cast<std::size_t>(Row)])
			{
			case SavesRow::Import:
				if (Files != nullptr)
				{
					return StartTransfer(EDeviceTransfer::ImportFile);
				}
				Browse();
				return true;
			case SavesRow::Export:
				return Export();
			case SavesRow::DiscFolder:
				return DiscFolder->Choose();
			case SavesRow::Conflict:
				if (!bConflictAsked)
				{
					bConflictAsked = true;
					return true;
				}
				bConflictAsked = false;
				SaveFolder->Resolve(ShownSaveFolder.Conflicts.front().Slot, bKeepFolders);
				return true;
			case SavesRow::SaveFolder:
				return SaveFolder->Choose();
			case SavesRow::SyncNow:
				return SaveFolder->Sync();
			case SavesRow::StopSync:
				return SaveFolder->Stop();
			case SavesRow::AddDiscs:
				return StartTransfer(EDeviceTransfer::Discs);
			case SavesRow::AddDiscFolder:
				return StartTransfer(EDeviceTransfer::DiscFolder);
			case SavesRow::BackUp:
				return StartTransfer(EDeviceTransfer::BackUp);
			case SavesRow::Restore:
				if (!bRestoreAsked)
				{
					bRestoreAsked = true;
					return true;
				}
				bRestoreAsked = false;
				return StartTransfer(EDeviceTransfer::Restore);
			case SavesRow::SaveLog:
				return StartTransfer(EDeviceTransfer::Log);
			default:
				return false;
			}
		}
		case ESavesPage::Browse:
			if (Row < 0 || Row >= static_cast<int32>(Browser->Entries().size()))
			{
				return false;
			}
			if (const std::optional<std::filesystem::path> File = Browser->Open(Row))
			{
				if (Pick(*File, Row))
				{
					Saves.KeepImportFolder(Browser->Folder());
				}
			}
			else
			{
				++Views;
			}
			return true;
		case ESavesPage::Import:
			if (Row != ImportRow::Copy)
			{
				return false;
			}
			if (Replaced(IntoStore) > 0 && !bReplaceAsked)
			{
				bReplaceAsked = true;
				return true;
			}
			Import();
			return true;
		}
		return false;
	}

	FMenuDeeds FMenuSavePages::Deeds(int32 Row) const
	{
		switch (Shown)
		{
		case ESavesPage::Saves:
		{
			const std::vector<int32> Here = SavesRows();
			const int32 Kind = Row >= 0 && Row < static_cast<int32>(Here.size()) ? Here[static_cast<std::size_t>(Row)] : SavesRow::DeviceHeading;
			if (Kind == SavesRow::DeviceHeading || Kind == SavesRow::DiscFolder)
			{
				return RowDeeds(false, false, Kind == SavesRow::DiscFolder && DiscFolder->CanChoose() && !DiscFolder->IsChoosing());
			}
			switch (Kind)
			{
			case SavesRow::Conflict:
				return RowDeeds(true, true, true);
			case SavesRow::SaveFolder:
				return RowDeeds(false, false, !ShownSaveFolder.bChoosing);
			case SavesRow::SyncNow:
			case SavesRow::StopSync:
				return RowDeeds(false, false, true);
			default:
				break;
			}
			// Through the device's picker one transfer goes at a time.
			const bool bExport = Kind == SavesRow::Export;
			return RowDeeds(bExport, bExport, Files == nullptr || !Files->Status().Running());
		}
		case ESavesPage::Browse:
			return RowDeeds(false, false, Row >= 0 && Row < static_cast<int32>(Browser->Entries().size()));
		case ESavesPage::Import:
			return RowDeeds(Row == ImportRow::Into, Row == ImportRow::Into, Row == ImportRow::Copy);
		}
		return 0;
	}

	bool FMenuSavePages::Back()
	{
		ToldRow = -1;
		bReplaceAsked = false;
		bRestoreAsked = false;
		bConflictAsked = false;
		switch (Shown)
		{
		case ESavesPage::Saves:
			return false;
		case ESavesPage::Browse:
			Shown = ESavesPage::Saves;
			++Views;
			return true;
		case ESavesPage::Import:
			// The file picked through the device's picker was never browsed to.
			Shown = Browser ? ESavesPage::Browse : ESavesPage::Saves;
			++Views;
			return true;
		}
		return false;
	}

	void FMenuSavePages::CursorMoved()
	{
		ToldRow = -1;
		bReplaceAsked = false;
		bRestoreAsked = false;
		bConflictAsked = false;
	}

	bool FMenuSavePages::Refresh()
	{
		bool bFolderChanged = false;
		if (DiscFolder != nullptr)
		{
			std::string Folder = DiscFolder->Folder();
			const bool bChoosing = DiscFolder->IsChoosing();
			bFolderChanged = Folder != ShownDiscFolder || bChoosing != bShownChoosing;
			ShownDiscFolder = std::move(Folder);
			bShownChoosing = bChoosing;
		}
		if (SaveFolder != nullptr)
		{
			if (FSaveFolderStatus Now = SaveFolder->Status(); Now.Revision != ShownSaveFolder.Revision)
			{
				const int32 Was = ShownSaveFolder.Conflicts.empty() ? -1 : ShownSaveFolder.Conflicts.front().Slot;
				if ((Now.Conflicts.empty() ? -1 : Now.Conflicts.front().Slot) != Was)
				{
					// What was asked was of another save.
					bConflictAsked = false;
					bKeepFolders = false;
				}
				ShownSaveFolder = std::move(Now);
				bFolderChanged = true;
			}
		}
		if (Files == nullptr)
		{
			return bFolderChanged;
		}
		const FTransferStatus Status = Files->Status();
		if (Status.Revision == SeenRevision)
		{
			return bFolderChanged;
		}
		SeenRevision = Status.Revision;
		if (Status.Running())
		{
			Followed = Status.Kind;
			return true;
		}
		if (const std::optional<int32> Row = RowOfTransfer(Status.Kind); Row && Files->TakeUntoldEnd())
		{
			Followed = Status.Kind;
			LateRow = Row;
		}
		if (Followed == EDeviceTransfer::ImportFile && Status.Kind == EDeviceTransfer::ImportFile && Status.State == ETransferState::Done)
		{
			Followed.reset();
			if (Shown == ESavesPage::Saves && Pick(Status.Picked, SavesRow::Import))
			{
				LateRow.reset();
			}
		}
		return true;
	}

	std::optional<int32> FMenuSavePages::TakeLateRow()
	{
		return std::exchange(LateRow, std::nullopt);
	}

	bool FMenuSavePages::StartTransfer(EDeviceTransfer Kind, const std::filesystem::path& File)
	{
		if (Files == nullptr || !Files->Start(Kind, File))
		{
			return false;
		}
		Followed = Kind;
		ToldRow = -1;
		return true;
	}

	void FMenuSavePages::TellTransfer(std::vector<FSettingsRow>& Rows) const
	{
		const FTransferStatus Status = Files->Status();
		const std::optional<int32> Row = RowOfTransfer(Status.Kind);
		if (!Row || (!Status.Running() && Followed != Status.Kind))
		{
			return;
		}
		if (std::optional<std::array<std::string, 3>> Lines = TransferLines(Status))
		{
			Rows[static_cast<std::size_t>(*Row)].Help = std::move(*Lines);
		}
	}

	void FMenuSavePages::Browse()
	{
		Browser.emplace(Saves.ImportFolder().value_or(Home()));
		Shown = ESavesPage::Browse;
		++Views;
		ToldRow = -1;
	}

	bool FMenuSavePages::Pick(const std::filesystem::path& File, int32 Row)
	{
		const std::optional<std::vector<uint8>> Bytes = ReadFile(File);
		if (!Bytes)
		{
			Tell(Row, OptionsText::Fill(Text::Unreadable));
			return false;
		}
		TResult<std::vector<FOriginalSave>> Read = ReadCardImageSaves(*Bytes, Resources.IsJapanese());
		if (!Read)
		{
			Tell(Row, OptionsText::Fill(Text::NotACard));
			return false;
		}
		if (Read->empty())
		{
			Tell(Row, OptionsText::Fill(Text::NoSaves));
			return false;
		}
		Picked = std::move(*Read);
		// The first card with room for every save at its number, else the first.
		IntoStore = 0;
		for (int32 Store = 0; Store < FSaveStore::StoreCount; ++Store)
		{
			if (Replaced(Store) == 0)
			{
				IntoStore = Store;
				break;
			}
		}
		bReplaceAsked = false;
		ToldRow = -1;
		Shown = ESavesPage::Import;
		++Views;
		return true;
	}

	void FMenuSavePages::Import()
	{
		bReplaceAsked = false;
		for (const FOriginalSave& Save : Picked)
		{
			if (Saves.Copy(IntoStore * FSaveStore::SlotsPerStore + Save.CardSlot(), Save.Data()))
			{
				Tell(ImportRow::Copy, OptionsText::Fill(Text::CopyFailed));
				return;
			}
		}
		Tell(ImportRow::Copy, OptionsText::Fill(Text::Copied, {SaveCount(static_cast<int32>(Picked.size())), CardName(IntoStore)}));
	}

	bool FMenuSavePages::Export()
	{
		if (Files != nullptr && Files->Status().Running())
		{
			return false;
		}
		TResult<std::vector<uint8>> Image = ExportStoreCard(Saves, ExportStore, Resources);
		if (!Image)
		{
			Tell(SavesRow::Export, OptionsText::Fill(Text::DamagedCard));
			return true;
		}
		const TResult<std::filesystem::path> Written = Saves.WriteCardImage(ExportStore, *Image);
		if (!Written)
		{
			Tell(SavesRow::Export, OptionsText::Fill(Text::WriteFailed));
			return true;
		}
		if (Files != nullptr)
		{
			// Saved where the player chooses, the Cards folder being out of their reach.
			return StartTransfer(EDeviceTransfer::CardImage, *Written);
		}
		Tell(SavesRow::Export, OptionsText::Fill(Text::Exported, {FFileBrowser::DisplayName(Written->stem())}));
		return true;
	}

	bool FMenuSavePages::HoldsSave(int32 Store, const FOriginalSave& Save) const
	{
		// A slot whose file cannot even be read counts as holding a save: it is never replaced unasked.
		const TResult<std::optional<std::vector<uint8>>> There = Saves.ReadBytes(Store * FSaveStore::SlotsPerStore + Save.CardSlot());
		return !There || *There;
	}

	int32 FMenuSavePages::Replaced(int32 Store) const
	{
		int32 Count = 0;
		for (const FOriginalSave& Save : Picked)
		{
			Count += HoldsSave(Store, Save) ? 1 : 0;
		}
		return Count;
	}

	std::string FMenuSavePages::ReplacedNumbers(int32 Store) const
	{
		// Five fit a help line; past five, four and how many more.
		constexpr std::size_t Listed = 5;
		std::vector<std::string> Numbers;
		for (const FOriginalSave& Save : Picked)
		{
			if (HoldsSave(Store, Save))
			{
				Numbers.push_back(SaveNumber(Save));
			}
		}
		std::string Line;
		const std::size_t Named = Numbers.size() <= Listed ? Numbers.size() : Listed - 1;
		for (std::size_t Number = 0; Number < Named; ++Number)
		{
			Line += (Line.empty() ? "" : " ") + Numbers[Number];
		}
		if (Named < Numbers.size())
		{
			Line += " +" + std::to_string(Numbers.size() - Named);
		}
		return Line;
	}

	void FMenuSavePages::ShowFolder(FSettingsRow& Row, const std::string& Shown)
	{
		// The font has no backslash: Windows' folders are shown with the slashes its paths also take.
		const std::filesystem::path Folder(std::u8string(Shown.begin(), Shown.end()));
		const std::filesystem::path Name = Folder.has_filename() ? Folder.filename() : Folder.parent_path().filename();
		const std::string Whole = FFileBrowser::DisplayName(std::filesystem::path(Folder.generic_u8string()));
		Row.Value = OptionsText::Shorten(Name.empty() ? Whole : FFileBrowser::DisplayName(Name), ValueLetters);
		Row.Help = OptionsText::BreakName(Whole);
	}

	FSettingsRow FMenuSavePages::DiscFolderRow() const
	{
		FSettingsRow Row = RowOfWords(Text::DiscFolder, std::string(Text::NoDiscFolder));
		if (Files != nullptr)
		{
			Row.Help = OptionsText::Fill(Text::OnlyDiscFolder);
		}
		if (!ShownDiscFolder.empty())
		{
			ShowFolder(Row, ShownDiscFolder);
		}
		if (!DiscFolder->CanChoose())
		{
			Row.Help = OptionsText::Fill(Text::NoFolderDialog);
		}
		else if (bShownChoosing)
		{
			Row.Help = OptionsText::Fill(Text::ChoosingDiscFolder);
		}
		return Row;
	}

	FSettingsRow FMenuSavePages::SaveFolderRowOf(int32 Kind) const
	{
		switch (Kind)
		{
		case SavesRow::Conflict:
		{
			const FSaveConflict& Conflict = ShownSaveFolder.Conflicts.front();
			const std::string Card = CardName(Conflict.Slot / FSaveStore::SlotsPerStore);
			const std::string Number = NumberInCard(Conflict.Slot % FSaveStore::SlotsPerStore);
			FSettingsRow Row;
			Row.Label = std::string(Text::Conflict.Label);
			Row.Value = std::string(bKeepFolders ? Text::KeepFolders : Text::KeepDevices);
			Row.Help = bConflictAsked ? OptionsText::Fill(Text::ConflictAsked, {Card, Number})
				: OptionsText::Fill(Text::Conflict.Help, {Card, Number, PlayTime(Conflict.HerePlayTime), PlayTime(Conflict.FolderPlayTime)});
			return Row;
		}
		case SavesRow::SaveFolder:
		{
			FSettingsRow Row = RowOfWords(Text::SaveFolder, std::string(Text::NoDiscFolder));
			if (!ShownSaveFolder.Folder.empty())
			{
				ShowFolder(Row, ShownSaveFolder.Folder);
			}
			if (ShownSaveFolder.bChoosing)
			{
				Row.Help = OptionsText::Fill(Text::ChoosingDiscFolder);
			}
			return Row;
		}
		case SavesRow::SyncNow:
		{
			FSettingsRow Row = RowOfWords(Text::SyncNow, std::string(Text::NotSynced));
			switch (ShownSaveFolder.State)
			{
			case ESaveFolderState::None:
				break;
			case ESaveFolderState::Syncing:
				Row.Value = std::string(Text::Syncing);
				break;
			case ESaveFolderState::Synced:
				if (ShownSaveFolder.Conflicts.empty())
				{
					Row.Value = std::string(Text::Synced);
				}
				break;
			case ESaveFolderState::Unreachable:
				Row.Help = OptionsText::Fill(Text::FolderUnreachable);
				break;
			case ESaveFolderState::Unwritable:
				Row.Help = OptionsText::Fill(Text::FolderUnwritable);
				break;
			case ESaveFolderState::Damaged:
				Row.Help = OptionsText::Fill(Text::FolderDamaged);
				break;
			}
			return Row;
		}
		default:
			return RowOfWords(Text::StopSync);
		}
	}

	void FMenuSavePages::Tell(int32 Row, std::array<std::string, 3> Lines)
	{
		ToldRow = Row;
		Told = std::move(Lines);
	}
}
