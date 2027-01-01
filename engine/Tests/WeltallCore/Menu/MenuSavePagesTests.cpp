#include "Menu/MenuSavePages.h"
#include "Game/GameState.h"
#include "Game/SaveStore.h"
#include "Game/SaveWrite.h"
#include "Media/GameFileIndex.h"
#include "Media/PsxExecutable.h"
#include "Menu/MenuFileBrowser.h"
#include "Menu/MenuResources.h"
#include "Menu/MenuSaveCards.h"
#include "Menu/OptionsText.h"
#include "Support/GameDiscs.h"
#include "Support/GameText.h"
#include "Support/MenuWords.h"
#include "Support/OptionsRows.h"

#include <catch_amalgamated.hpp>

#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <tuple>
#include <utility>

using namespace Weltall;

// The options screen's saves pages: browsing for a card image, its saves copied into a card, a card written out.
namespace
{
	/** A folder of the test's own under the system's temporary folder, empty at the start and gone at the end. */
	struct FScratchFolder
	{
		std::filesystem::path Path;

		explicit FScratchFolder(const char* Name) : Path(std::filesystem::temp_directory_path() / Name)
		{
			std::error_code Error;
			std::filesystem::remove_all(Path, Error);
			std::filesystem::create_directories(Path);
		}

		~FScratchFolder()
		{
			std::error_code Error;
			std::filesystem::remove_all(Path, Error);
		}
	};

	void Touch(const std::filesystem::path& File, std::string_view Bytes = "x")
	{
		std::ofstream(File, std::ios::binary) << Bytes;
	}

	std::vector<std::string> Names(const FFileBrowser& Browser)
	{
		std::vector<std::string> Listed;
		for (const FBrowserEntry& Entry : Browser.Entries())
		{
			Listed.push_back(Entry.Name);
		}
		return Listed;
	}

	namespace Text = OptionsText::Saves;

	int32 RowNamed(const std::vector<FSettingsRow>& Rows, std::string_view Label)
	{
		for (std::size_t Row = 0; Row < Rows.size(); ++Row)
		{
			if (Rows[Row].Label == Label)
			{
				return static_cast<int32>(Row);
			}
		}
		return -1;
	}

	/** The computer's folder dialog as the test plays it: each opening counted, the dialog's end and choice set by the test. */
	class FFakeDiscFolder final : public IMenuDiscFolder
	{
	public:
		bool bDialog = true;
		bool bOpen = false;
		int32 Opened = 0;
		std::string Chosen;

		bool CanChoose() const override { return bDialog; }
		bool Choose() override
		{
			if (!bDialog || bOpen)
			{
				return false;
			}
			bOpen = true;
			++Opened;
			return true;
		}
		bool IsChoosing() const override { return bOpen; }
		std::string Folder() const override { return Chosen; }
	};

	/** The folder the saves are kept in step with, as the test plays it. */
	class FFakeSaveFolder final : public IMenuSaveFolder
	{
	public:
		FSaveFolderStatus Shown;
		int32 Opened = 0;
		int32 Synced = 0;
		int32 Stopped = 0;
		std::vector<std::pair<int32, bool>> Resolved;

		FSaveFolderStatus Status() const override { return Shown; }
		bool Choose() override
		{
			if (Shown.bChoosing)
			{
				return false;
			}
			++Opened;
			Shown.bChoosing = true;
			++Shown.Revision;
			return true;
		}
		bool Sync() override
		{
			++Synced;
			return true;
		}
		bool Stop() override
		{
			++Stopped;
			return true;
		}
		bool Resolve(int32 Slot, bool bKeepFolders) override
		{
			Resolved.emplace_back(Slot, bKeepFolders);
			Shown.Conflicts.erase(Shown.Conflicts.begin());
			++Shown.Revision;
			return true;
		}
	};

	/** The device's file picker as the test plays it: each transfer started is recorded, its status set by the test. */
	class FFakeDeviceFiles final : public IMenuDeviceFiles
	{
	public:
		FTransferStatus Shown;
		std::vector<std::pair<EDeviceTransfer, std::filesystem::path>> Started;
		bool bUntoldEnd = false;

		FTransferStatus Status() const override { return Shown; }
		bool TakeUntoldEnd() override { return std::exchange(bUntoldEnd, false); }

		bool Start(EDeviceTransfer Kind, const std::filesystem::path& File = {}) override
		{
			if (Shown.Running())
			{
				return false;
			}
			Started.emplace_back(Kind, File);
			Shown = {};
			Shown.Kind = Kind;
			Shown.State = ETransferState::Picking;
			Shown.Revision = Started.size() * 100;
			return true;
		}

		void Set(ETransferState State, std::string Name = {}, int32 File = 0, int32 Files = 0, uint64 Copied = 0, uint64 Total = 0)
		{
			Shown.State = State;
			Shown.Name = std::move(Name);
			Shown.File = File;
			Shown.Files = Files;
			Shown.Copied = Copied;
			Shown.Total = Total;
			++Shown.Revision;
		}
	};

	namespace DeviceRow
	{
		enum : int32 { Import, Export, Heading, AddDiscs, AddDiscFolder, BackUp, Restore, SaveLog };
	}
}

TEST_CASE("The file browser lists a folder's folders, then the card images and saves in it, by name", "[Menu]")
{
	FScratchFolder Scratch("WeltallFileBrowser");
	std::filesystem::create_directories(Scratch.Path / "b");
	std::filesystem::create_directories(Scratch.Path / "A");
	std::filesystem::create_directories(Scratch.Path / ".hidden");
	Touch(Scratch.Path / "zz.MCR");
	Touch(Scratch.Path / "notes.txt");
	Touch(Scratch.Path / "Slot.mcs");
	Touch(Scratch.Path / "b" / "epsxe.mcd");

	FFileBrowser Browser(Scratch.Path / "no such folder" / "deeper");
	CHECK(Browser.Folder() == Scratch.Path);
	CHECK(Browser.FolderName() == "WeltallFileBrowser");
	CHECK(Names(Browser) == std::vector<std::string>{"..", "A", "b", "Slot.mcs", "zz.MCR"});

	// Into b, a file picked there, and back up.
	CHECK_FALSE(Browser.Open(2));
	CHECK(Browser.Folder() == Scratch.Path / "b");
	CHECK(Names(Browser) == std::vector<std::string>{"..", "epsxe.mcd"});
	const std::optional<std::filesystem::path> Picked = Browser.Open(1);
	REQUIRE(Picked);
	CHECK(*Picked == Scratch.Path / "b" / "epsxe.mcd");
	CHECK_FALSE(Browser.Open(0));
	CHECK(Browser.Folder() == Scratch.Path);
	CHECK(Browser.Up());
	CHECK(Browser.Folder() == Scratch.Path.parent_path());

	CHECK(FFileBrowser::DisplayName(std::filesystem::path(u8"Caérd{1}")) == "Caérd?1?");
	CHECK(FFileBrowser::DisplayName("Xenogears_Perfect_Works_Edition_0.11.4") == "Xenogears Perfect Works Edition 0.11.4");
	CHECK(FFileBrowser::IsOffered("card.Gme"));
	CHECK_FALSE(FFileBrowser::IsOffered("card.zip"));
}

TEST_CASE("A card written out is read back by browsing to it, its saves copied into a card at their numbers", "[Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FMesResident Resident = Testing::LoadMesResident(*Disc);
	const auto Executable = ReadBootExecutable(*Disc);
	REQUIRE(Executable);
	const auto Index = FGameFileIndex::Read(*Executable);
	REQUIRE(Index);
	const auto Resources = FMenuResources::Load(Disc->Image(), *Index, *Executable);
	REQUIRE(Resources);
	auto NewGame = LoadNewGameState(Disc->Image(), *Index, Resident.NameTables);
	REQUIRE(NewGame);

	FScratchFolder Scratch("WeltallSavePages");
	FSaveStore Store(Scratch.Path / "Saves");
	const FOriginalSave Third = WriteOriginalSave(*NewGame, 2, 0, Resident.NameTables, Resident.Font.LeadByte());
	const FOriginalSave Last = WriteOriginalSave(*NewGame, 14, 0, Resident.NameTables, Resident.Font.LeadByte());
	constexpr int32 SecondCard = FSaveStore::SlotsPerStore;
	REQUIRE_FALSE(Store.Write(SecondCard + 2, Third));
	REQUIRE_FALSE(Store.Write(SecondCard + 14, Last));
	std::filesystem::create_directories(Scratch.Path / "Saves" / "Cards");
	Touch(Scratch.Path / "Saves" / "Cards" / "broken.mcr", "not a card");

	FMenuSavePages Pages(Store, *Resources);
	CHECK(Pages.Title() == OptionsText::Titles::Saves);
	Testing::CheckOptionsRowsFit(Pages.Rows(), Resident.Font);
	// Export: Right to Card 2, Confirm.
	REQUIRE(Pages.Step(1, 1));
	CHECK(Pages.Rows()[1].Value == "Card 2");
	REQUIRE(Pages.Activate(1));
	CHECK(Pages.Rows()[1].Help == OptionsText::Fill(Text::Exported, {"Card 2"}));
	Testing::CheckOptionsRowsFit(Pages.Rows(), Resident.Font);
	CHECK(std::filesystem::file_size(Scratch.Path / "Saves" / "Cards" / "Card 2.mcr") == 0x20000);
	Pages.CursorMoved();
	CHECK(Pages.Rows()[1].Help == OptionsText::Fill(Text::Export.Help));

	// Import: browsing opens where the last import was picked from.
	Store.KeepImportFolder(Scratch.Path / "Saves" / "Cards");
	REQUIRE(Pages.Activate(0));
	REQUIRE(Pages.Page() == ESavesPage::Browse);
	CHECK(Pages.Title() == "Cards");
	std::vector<FSettingsRow> Rows = Pages.Rows();
	Testing::CheckOptionsRowsFit(Rows, Resident.Font);
	const int32 Broken = RowNamed(Rows, "broken.mcr");
	REQUIRE(Broken >= 0);
	REQUIRE(Pages.Activate(Broken));
	CHECK(Pages.Page() == ESavesPage::Browse);
	CHECK(Pages.Rows()[static_cast<std::size_t>(Broken)].Help == OptionsText::Fill(Text::NotACard));
	Testing::CheckOptionsRowsFit(Pages.Rows(), Resident.Font);
	REQUIRE(Pages.Activate(RowNamed(Rows, "Card 2.mcr")));
	REQUIRE(Pages.Page() == ESavesPage::Import);

	// Into the first card with room for both, at their own numbers.
	Rows = Pages.Rows();
	CHECK(Rows[0].Value == "Card 1");
	CHECK(Rows[1].Label == OptionsText::Fill(Text::Copy.Label, {OptionsText::Fill(Text::ManySaves, {"2"})}));
	CHECK(Rows[2].Label == "No.03");
	CHECK(Rows[3].Label == "No.15");
	Testing::CheckOptionsRowsFit(Rows, Resident.Font);
	REQUIRE(Pages.Activate(1));
	CHECK(Pages.Rows()[1].Help == OptionsText::Fill(Text::Copied, {OptionsText::Fill(Text::ManySaves, {"2"}), "Card 1"}));
	Testing::CheckOptionsRowsFit(Pages.Rows(), Resident.Font);
	for (const auto& [Slot, Save] : {std::pair{2, &Third}, std::pair{14, &Last}})
	{
		const auto Copied = Store.ReadBytes(Slot);
		REQUIRE(Copied);
		REQUIRE(*Copied);
		CHECK(std::equal((*Copied)->begin(), (*Copied)->end(), Save->Data().begin(), Save->Data().end()));
	}

	// Into Card 2, where both numbers hold saves: a second Confirm replaces them.
	REQUIRE(Pages.Step(0, 1));
	CHECK(Pages.Rows()[1].Value == OptionsText::Fill(Text::Overwrites, {"2"}));
	CHECK(Pages.Rows()[1].Help == OptionsText::Fill(Text::OverwriteHelp, {"Card 2", "No.03 No.15"}));
	Testing::CheckOptionsRowsFit(Pages.Rows(), Resident.Font);
	REQUIRE_FALSE(Store.Remove(SecondCard + 2));
	REQUIRE(Pages.Activate(1));
	CHECK(Pages.Rows()[1].Value == OptionsText::Fill(Text::Overwrites, {"1"}));
	CHECK(Pages.Rows()[1].Help == OptionsText::Fill(Text::OverwriteAsked, {"Card 2", "No.15"}));
	CHECK(Pages.IsAsking());
	Testing::CheckOptionsRowsFit(Pages.Rows(), Resident.Font);
	const auto Untouched = Store.ReadBytes(SecondCard + 2);
	REQUIRE(Untouched);
	CHECK_FALSE(*Untouched);
	REQUIRE(Pages.Activate(1));
	const auto Replaced = Store.ReadBytes(SecondCard + 2);
	REQUIRE(Replaced);
	CHECK(*Replaced);

	// Back to the folder, then to the saves page; no further.
	REQUIRE(Pages.Back());
	CHECK(Pages.Page() == ESavesPage::Browse);
	REQUIRE(Pages.Back());
	CHECK(Pages.Page() == ESavesPage::Saves);
	CHECK_FALSE(Pages.Back());
}

TEST_CASE("Where files go through the device's picker, the Saves page adds discs, backs up, restores and saves the log, each told on its row", "[Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FMesResident Resident = Testing::LoadMesResident(*Disc);
	const auto Executable = ReadBootExecutable(*Disc);
	REQUIRE(Executable);
	const auto Index = FGameFileIndex::Read(*Executable);
	REQUIRE(Index);
	const auto Resources = FMenuResources::Load(Disc->Image(), *Index, *Executable);
	REQUIRE(Resources);
	auto NewGame = LoadNewGameState(Disc->Image(), *Index, Resident.NameTables);
	REQUIRE(NewGame);

	FScratchFolder Scratch("WeltallDeviceSaves");
	FSaveStore Store(Scratch.Path / "Saves");
	REQUIRE_FALSE(Store.Write(4, WriteOriginalSave(*NewGame, 4, 0, Resident.NameTables, Resident.Font.LeadByte())));

	// The computer's own folders: the two rows alone.
	CHECK(FMenuSavePages(Store, *Resources).Rows().size() == 2);

	FFakeDeviceFiles Files;
	FMenuSavePages Pages(Store, *Resources, &Files);
	std::vector<FSettingsRow> Rows = Pages.Rows();
	REQUIRE(Rows.size() == 8);
	CHECK(Rows[DeviceRow::Import].Help == OptionsText::Fill(Text::Import.Help));
	CHECK(Rows[DeviceRow::Export].Help == OptionsText::Fill(Text::ExportPickedHelp));
	CHECK(Rows[DeviceRow::Heading].bHeading);
	CHECK(Rows[DeviceRow::Heading].Label == Text::DeviceHeading);
	CHECK(Rows[DeviceRow::AddDiscs].Label == Text::AddDiscs.Label);
	CHECK(Rows[DeviceRow::AddDiscFolder].Label == Text::AddDiscFolder.Label);
	CHECK(Rows[DeviceRow::SaveLog].Label == Text::SaveLog.Label);
	Testing::CheckOptionsRowsFit(Rows, Resident.Font);
	CHECK_FALSE(Pages.Refresh());

	// Disc images: picked, copied a file at a time, then told until another transfer starts.
	REQUIRE(Pages.Activate(DeviceRow::AddDiscs));
	REQUIRE(Files.Started.back().first == EDeviceTransfer::Discs);
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows()[DeviceRow::AddDiscs].Help == OptionsText::Fill(Text::Picking));
	Files.Set(ETransferState::Copying, "Xenogears (USA) (Disc 1).bin", 1, 2, 45, 100);
	CHECK(Pages.Refresh());
	CHECK_FALSE(Pages.Refresh());
	CHECK(Pages.Rows()[DeviceRow::AddDiscs].Help == OptionsText::Fill(Text::Copying, {"1", "2", "Xenogears (USA) (Disc 1).bin", "45"}));
	Testing::CheckOptionsRowsFit(Pages.Rows(), Resident.Font);
	// One transfer at a time.
	CHECK_FALSE(Pages.Activate(DeviceRow::SaveLog));
	Files.Set(ETransferState::Done, "Xenogears (USA) (Disc 1).cue", 2, 2, 100, 100);
	CHECK(Pages.Refresh());
	Pages.CursorMoved();
	CHECK(Pages.Rows()[DeviceRow::AddDiscs].Help == OptionsText::Fill(Text::DiscsCopied, {"2 files"}));
	CHECK(Pages.Rows()[DeviceRow::BackUp].Help == OptionsText::Fill(Text::BackUp.Help));

	// A folder of disc images: its disc files counted, then copied; a folder with none is told so.
	REQUIRE(Pages.Activate(DeviceRow::AddDiscFolder));
	REQUIRE(Files.Started.back().first == EDeviceTransfer::DiscFolder);
	Files.Set(ETransferState::Copying, "Xenogears", 3, 0);
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows()[DeviceRow::AddDiscFolder].Help == OptionsText::Fill(Text::ScanningDiscs, {"Xenogears", "3"}));
	CHECK(Pages.Rows()[DeviceRow::AddDiscs].Help == OptionsText::Fill(Text::AddDiscs.Help));
	Files.Set(ETransferState::Copying, "Xenogears (USA) (Disc 2).bin", 4, 4, 50, 100);
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows()[DeviceRow::AddDiscFolder].Help == OptionsText::Fill(Text::Copying, {"4", "4", "Xenogears (USA) (Disc 2).bin", "50"}));
	Files.Set(ETransferState::Done, "Xenogears", 4, 4, 100, 100);
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows()[DeviceRow::AddDiscFolder].Help == OptionsText::Fill(Text::DiscsCopied, {"4 files"}));
	REQUIRE(Pages.Activate(DeviceRow::AddDiscFolder));
	Files.Shown.Failure = ETransferFailure::NoDiscImages;
	Files.Set(ETransferState::Failed, "Photos");
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows()[DeviceRow::AddDiscFolder].Help == OptionsText::Fill(Text::Failures[static_cast<std::size_t>(ETransferFailure::NoDiscImages) - 1]));
	Testing::CheckOptionsRowsFit(Pages.Rows(), Resident.Font);

	// A backup.
	REQUIRE(Pages.Activate(DeviceRow::BackUp));
	CHECK(Pages.Rows()[DeviceRow::AddDiscs].Help == OptionsText::Fill(Text::AddDiscs.Help));
	Files.Set(ETransferState::Done, "Weltall saves 2026-10-26.zip", 23, 23, 2000, 2000);
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows()[DeviceRow::BackUp].Help == OptionsText::Fill(Text::BackedUp, {"23 files"}));

	// A restore asks a second Confirm first, which moving away forgets; a file that holds no saves is told so.
	REQUIRE(Pages.Activate(DeviceRow::Restore));
	CHECK(Files.Started.size() == 4);
	CHECK(Pages.Rows()[DeviceRow::Restore].Help == OptionsText::Fill(Text::RestoreAsked));
	CHECK(Pages.IsAsking());
	Testing::CheckOptionsRowsFit(Pages.Rows(), Resident.Font);
	Pages.CursorMoved();
	CHECK_FALSE(Pages.IsAsking());
	CHECK(Pages.Rows()[DeviceRow::Restore].Help == OptionsText::Fill(Text::Restore.Help));
	REQUIRE(Pages.Activate(DeviceRow::Restore));
	REQUIRE(Pages.Activate(DeviceRow::Restore));
	CHECK_FALSE(Pages.IsAsking());
	REQUIRE(Files.Started.back().first == EDeviceTransfer::Restore);
	Files.Shown.Failure = ETransferFailure::NotABackup;
	Files.Set(ETransferState::Failed, "photo.jpg");
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows()[DeviceRow::Restore].Help == OptionsText::Fill(Text::Failures[static_cast<std::size_t>(ETransferFailure::NotABackup) - 1]));

	// The log; a picker closed with nothing picked tells nothing.
	REQUIRE(Pages.Activate(DeviceRow::SaveLog));
	Files.Set(ETransferState::Cancelled);
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows()[DeviceRow::SaveLog].Help == OptionsText::Fill(Text::SaveLog.Help));
	REQUIRE(Pages.Activate(DeviceRow::SaveLog));
	Files.Set(ETransferState::Done, "Weltall.log", 1, 1, 10, 10);
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows()[DeviceRow::SaveLog].Help == OptionsText::Fill(Text::LogSaved));

	// A backup that found nothing to back up says so, in the import's words.
	REQUIRE(Pages.Activate(DeviceRow::BackUp));
	Files.Shown.Failure = ETransferFailure::NoSaves;
	Files.Set(ETransferState::Failed, "Weltall saves 2026-10-26.zip");
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows()[DeviceRow::BackUp].Help == OptionsText::Fill(Text::NothingToBackUp));

	// The Modding page's transfers are not told here, running or done; while one runs, no card's image is made for another.
	REQUIRE(Files.Start(EDeviceTransfer::ModZip));
	Files.Set(ETransferState::Copying, "Perfect ART Works 1.8.zip", 1, 0, 5, 10);
	CHECK(Pages.Refresh());
	CHECK_FALSE(Pages.Activate(DeviceRow::Export));
	CHECK_FALSE(std::filesystem::exists(Scratch.Path / "Saves" / "Cards"));
	std::vector<FSettingsRow> Unchanged = Pages.Rows();
	CHECK(Unchanged[DeviceRow::Import].Help == OptionsText::Fill(Text::Import.Help));
	CHECK(Unchanged[DeviceRow::SaveLog].Help == OptionsText::Fill(Text::SaveLog.Help));
	Files.Set(ETransferState::Done, "Perfect ART Works 1.8.zip", 1, 0, 10, 10);
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows()[DeviceRow::Import].Help == OptionsText::Fill(Text::Import.Help));

	// A card exported is written into the Cards folder, then copied out where the player picks.
	REQUIRE(Pages.Activate(DeviceRow::Export));
	REQUIRE(Files.Started.back().first == EDeviceTransfer::CardImage);
	const std::filesystem::path Card = Files.Started.back().second;
	CHECK(Card == Scratch.Path / "Saves" / "Cards" / "Card 1.mcr");
	CHECK(std::filesystem::file_size(Card) == 0x20000);
	Files.Set(ETransferState::Done, "Card 1.mcr", 1, 1, 0x20000, 0x20000);
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows()[DeviceRow::Export].Help == OptionsText::Fill(Text::CardSaved, {"Card 1.mcr"}));

	// A file to import: one that is no card is told on the row; a card image opens its saves, Cancel going back to the page.
	const std::filesystem::path Picked = Scratch.Path / "Import" / "notes.txt";
	std::filesystem::create_directories(Picked.parent_path());
	Touch(Picked, "not a card");
	REQUIRE(Pages.Activate(DeviceRow::Import));
	REQUIRE(Files.Started.back().first == EDeviceTransfer::ImportFile);
	Files.Shown.Picked = Picked;
	Files.Set(ETransferState::Done, "notes.txt", 1, 1, 10, 10);
	CHECK(Pages.Refresh());
	CHECK(Pages.Page() == ESavesPage::Saves);
	CHECK(Pages.Rows()[DeviceRow::Import].Help == OptionsText::Fill(Text::NotACard));
	REQUIRE(Pages.Activate(DeviceRow::Import));
	Files.Shown.Picked = Card;
	const uint32 Views = Pages.View();
	Files.Set(ETransferState::Done, "Card 1.mcr", 1, 1, 0x20000, 0x20000);
	CHECK(Pages.Refresh());
	CHECK(Pages.View() != Views);
	REQUIRE(Pages.Page() == ESavesPage::Import);
	CHECK(Pages.Rows()[2].Label == "No.05");
	REQUIRE(Pages.Back());
	CHECK(Pages.Page() == ESavesPage::Saves);
	CHECK_FALSE(Pages.Back());
}

TEST_CASE("What a transfer begun in an earlier run came to is told on the Saves page as it is next shown, and its file to import offered", "[Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FMesResident Resident = Testing::LoadMesResident(*Disc);
	const auto Executable = ReadBootExecutable(*Disc);
	REQUIRE(Executable);
	const auto Index = FGameFileIndex::Read(*Executable);
	REQUIRE(Index);
	const auto Resources = FMenuResources::Load(Disc->Image(), *Index, *Executable);
	REQUIRE(Resources);
	auto NewGame = LoadNewGameState(Disc->Image(), *Index, Resident.NameTables);
	REQUIRE(NewGame);
	FScratchFolder Scratch("WeltallLateTransfers");
	FSaveStore Store(Scratch.Path / "Saves");
	REQUIRE_FALSE(Store.Write(4, WriteOriginalSave(*NewGame, 4, 0, Resident.NameTables, Resident.Font.LeadByte())));

	// The pages are made anew each time the options open. An end that was told is not told again.
	FFakeDeviceFiles Files;
	Files.Shown.Kind = EDeviceTransfer::BackUp;
	Files.Set(ETransferState::Done, "saves.zip", 2, 2, 10, 10);
	const auto CheckNothingTold = [&]()
	{
		FMenuSavePages Pages(Store, *Resources, &Files);
		CHECK(Pages.Refresh());
		CHECK_FALSE(Pages.TakeLateRow());
		CHECK(Pages.Rows()[DeviceRow::BackUp].Help == OptionsText::Fill(Text::BackUp.Help));
	};
	CheckNothingTold();
	Files.bUntoldEnd = true;
	{
		FMenuSavePages Pages(Store, *Resources, &Files);
		CHECK(Pages.Refresh());
		CHECK(Pages.TakeLateRow() == DeviceRow::BackUp);
		CHECK_FALSE(Pages.TakeLateRow());
		CHECK(Pages.Rows()[DeviceRow::BackUp].Help == OptionsText::Fill(Text::BackedUp, {"2 files"}));
	}
	CheckNothingTold();

	// A mod's end is not this page's to take.
	Files.Shown.Kind = EDeviceTransfer::ModZip;
	Files.bUntoldEnd = true;
	CheckNothingTold();
	CHECK(Files.bUntoldEnd);

	// A card image's saves are offered at once; what is none is told of on its row.
	const auto Card = Store.WriteCardImage(0, *ExportStoreCard(Store, 0, *Resources));
	REQUIRE(Card);
	Files.Shown.Kind = EDeviceTransfer::ImportFile;
	Files.Shown.Picked = *Card;
	{
		FMenuSavePages Pages(Store, *Resources, &Files);
		CHECK(Pages.Refresh());
		REQUIRE(Pages.Page() == ESavesPage::Import);
		CHECK_FALSE(Pages.TakeLateRow());
		CHECK(Pages.Rows()[2].Label == "No.05");
	}
	Files.Shown.Picked = Scratch.Path / "notes.txt";
	Touch(Files.Shown.Picked, "not a card");
	Files.bUntoldEnd = true;
	{
		FMenuSavePages Pages(Store, *Resources, &Files);
		CHECK(Pages.Refresh());
		CHECK(Pages.Page() == ESavesPage::Saves);
		CHECK(Pages.TakeLateRow() == DeviceRow::Import);
		CHECK(Pages.Rows()[DeviceRow::Import].Help == OptionsText::Fill(Text::NotACard));
	}
}

TEST_CASE("On a computer, the Saves page's Disc folder row opens the folder dialog and shows the folder chosen", "[Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const auto Executable = ReadBootExecutable(*Disc);
	REQUIRE(Executable);
	const auto Index = FGameFileIndex::Read(*Executable);
	REQUIRE(Index);
	const auto Resources = FMenuResources::Load(Disc->Image(), *Index, *Executable);
	REQUIRE(Resources);
	FScratchFolder Scratch("WeltallDiscFolderRow");
	FSaveStore Store(Scratch.Path / "Saves");

	FFakeDiscFolder Dialog;
	FMenuSavePages Pages(Store, *Resources, nullptr, &Dialog);
	std::vector<FSettingsRow> Rows = Pages.Rows();
	REQUIRE(Rows.size() == 3);
	const int32 Row = RowNamed(Rows, Text::DiscFolder.Label);
	REQUIRE(Row == 2);
	CHECK(Rows[2].Value == Text::NoDiscFolder);
	CHECK(Rows[2].Help == OptionsText::Fill(Text::DiscFolder.Help));
	CHECK_FALSE(Pages.Refresh());

	CHECK(Pages.Activate(Row));
	CHECK(Dialog.Opened == 1);
	CHECK_FALSE(Pages.Activate(Row));
	CHECK(Dialog.Opened == 1);
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows()[2].Help == OptionsText::Fill(Text::ChoosingDiscFolder));

	Dialog.bOpen = false;
	Dialog.Chosen = "D:/Games/PS1_Discs/Xenogears";
	CHECK(Pages.Refresh());
	Rows = Pages.Rows();
	CHECK(Rows[2].Value == "Xenogears");
	CHECK(Rows[2].Help == std::array<std::string, 3>{"D:/Games/PS1 Discs/Xenogears", "", ""});
	CHECK_FALSE(Pages.Refresh());
#ifdef _WIN32
	// The font has no backslash: Windows' own separators are shown as slashes.
	Dialog.Chosen = "D:\\Games\\Xenogears\\";
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows()[2].Value == "Xenogears");
	CHECK(Pages.Rows()[2].Help[0] == "D:/Games/Xenogears/");
#endif

	// Without a dialog, the row says what to do instead.
	Dialog.bDialog = false;
	CHECK(Pages.Rows()[2].Help == OptionsText::Fill(Text::NoFolderDialog));
	CHECK_FALSE(Pages.Activate(Row));

	// Where only the device's picker brings discs in, the row is not there.
	FFakeDeviceFiles Files;
	CHECK(RowNamed(FMenuSavePages(Store, *Resources, &Files).Rows(), Text::DiscFolder.Label) == -1);
}

TEST_CASE("A device that reads discs from the player's folder has its row beside the picker's, and none that copies discs in", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FMesResident Resident = Testing::LoadMesResident(*Disc);
	const auto Executable = ReadBootExecutable(*Disc);
	REQUIRE(Executable);
	const auto Index = FGameFileIndex::Read(*Executable);
	REQUIRE(Index);
	const auto Resources = FMenuResources::Load(Disc->Image(), *Index, *Executable);
	REQUIRE(Resources);
	FScratchFolder Scratch("WeltallDeviceDiscFolder");
	FSaveStore Store(Scratch.Path / "Saves");

	FFakeDiscFolder Dialog;
	FFakeDeviceFiles Files;
	FMenuSavePages Pages(Store, *Resources, &Files, &Dialog);
	std::vector<std::string> Labels;
	for (const FSettingsRow& Row : Pages.Rows())
	{
		Labels.push_back(Row.Label);
	}
	const std::vector<std::string> Expected{std::string(Text::Import.Label), std::string(Text::Export.Label), std::string(Text::DiscFolder.Label),
		std::string(Text::DeviceHeading), std::string(Text::BackUp.Label), std::string(Text::Restore.Label), std::string(Text::SaveLog.Label)};
	REQUIRE(Labels == Expected);
	CHECK(Pages.Rows()[2].Help == OptionsText::Fill(Text::OnlyDiscFolder));
	CHECK(Pages.Rows()[3].bHeading);
	Testing::CheckOptionsRowsFit(Pages.Rows(), Resident.Font);

	// The folder's dialog and the transfers are followed side by side.
	CHECK_FALSE(Pages.Refresh());
	REQUIRE(Pages.Activate(2));
	CHECK(Dialog.Opened == 1);
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows()[2].Help == OptionsText::Fill(Text::ChoosingDiscFolder));
	CHECK_FALSE(Pages.Activate(3));
	REQUIRE(Pages.Activate(4));
	REQUIRE(Files.Started.back().first == EDeviceTransfer::BackUp);
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows()[4].Help == OptionsText::Fill(Text::Picking));
	Dialog.bOpen = false;
	Dialog.Chosen = "Xenogears";
	Files.Set(ETransferState::Done, "saves.zip", 1, 3, 10, 10);
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows()[2].Value == "Xenogears");
	CHECK(Pages.Rows()[4].Help == OptionsText::Fill(Text::BackedUp, {"3 files"}));
	CHECK_FALSE(Pages.Refresh());

	// Restoring asks first; then the log.
	REQUIRE(Pages.Activate(5));
	CHECK(Files.Started.size() == 1);
	CHECK(Pages.Rows()[5].Help == OptionsText::Fill(Text::RestoreAsked));
	REQUIRE(Pages.Activate(5));
	CHECK(Files.Started.back().first == EDeviceTransfer::Restore);
	Files.Set(ETransferState::Cancelled, "", 0, 0, 0, 0);
	REQUIRE(Pages.Activate(6));
	CHECK(Files.Started.back().first == EDeviceTransfer::Log);
	CHECK_FALSE(Pages.Activate(7));
	CHECK_FALSE(Pages.Activate(-1));
}

TEST_CASE("The Saves page chooses the folder the saves are synced with, shows how that stands, and asks which of two saves stays", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FMesResident Resident = Testing::LoadMesResident(*Disc);
	const auto Executable = ReadBootExecutable(*Disc);
	REQUIRE(Executable);
	const auto Index = FGameFileIndex::Read(*Executable);
	REQUIRE(Index);
	const auto Resources = FMenuResources::Load(Disc->Image(), *Index, *Executable);
	REQUIRE(Resources);
	FScratchFolder Scratch("WeltallSaveFolderRows");
	FSaveStore Store(Scratch.Path / "Saves");

	FFakeDeviceFiles Files;
	FFakeDiscFolder Discs;
	FFakeSaveFolder Folder;
	FMenuSavePages Pages(Store, *Resources, &Files, &Discs, &Folder);
	const auto RowOf = [&](std::string_view Label) -> FSettingsRow
	{
		const std::vector<FSettingsRow> Rows = Pages.Rows();
		Testing::CheckOptionsRowsFit(Rows, Resident.Font);
		const int32 Row = RowNamed(Rows, Label);
		return Row >= 0 ? Rows[static_cast<std::size_t>(Row)] : FSettingsRow{};
	};
	const auto Confirm = [&](std::string_view Label) { return Pages.Activate(RowNamed(Pages.Rows(), Label)); };

	// None chosen: the one row.
	CHECK(Pages.Rows().size() == 8);
	CHECK(RowOf(Text::SaveFolder.Label).Value == Text::NoDiscFolder);
	CHECK(RowOf(Text::SaveFolder.Label).Help == OptionsText::Fill(Text::SaveFolder.Help));
	CHECK_FALSE(Pages.Refresh());
	REQUIRE(Confirm(Text::SaveFolder.Label));
	CHECK(Folder.Opened == 1);
	CHECK(Pages.Refresh());
	CHECK(RowOf(Text::SaveFolder.Label).Help == OptionsText::Fill(Text::ChoosingDiscFolder));
	CHECK_FALSE(Confirm(Text::SaveFolder.Label));

	// Chosen: how it stands, and the rows to sync and to stop.
	Folder.Shown.bChoosing = false;
	Folder.Shown.Folder = "Internal storage/Xenogears";
	Folder.Shown.State = ESaveFolderState::Syncing;
	++Folder.Shown.Revision;
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows().size() == 10);
	CHECK(RowOf(Text::SaveFolder.Label).Value == "Xenogears");
	CHECK(RowOf(Text::SaveFolder.Label).Help[0] == "Internal storage/Xenogears");
	CHECK(RowOf(Text::SyncNow.Label).Value == Text::Syncing);
	for (const auto& [State, Value, Help] : {std::tuple{ESaveFolderState::Synced, Text::Synced, Text::SyncNow.Help},
			 std::tuple{ESaveFolderState::Unreachable, Text::NotSynced, Text::FolderUnreachable},
			 std::tuple{ESaveFolderState::Unwritable, Text::NotSynced, Text::FolderUnwritable}, std::tuple{ESaveFolderState::Damaged, Text::NotSynced, Text::FolderDamaged}})
	{
		Folder.Shown.State = State;
		++Folder.Shown.Revision;
		CHECK(Pages.Refresh());
		CHECK(RowOf(Text::SyncNow.Label).Value == Value);
		CHECK(RowOf(Text::SyncNow.Label).Help == OptionsText::Fill(Help));
	}
	REQUIRE(Confirm(Text::SyncNow.Label));
	CHECK(Folder.Synced == 1);
	REQUIRE(Confirm(Text::StopSync.Label));
	CHECK(Folder.Stopped == 1);

	// Two saves changed on both sides, asked about one after the other, each with a second Confirm.
	constexpr uint32 Hour = 60 * 60 * 60;
	Folder.Shown.State = ESaveFolderState::Synced;
	Folder.Shown.Conflicts = {{17, 2 * Hour, 3 * Hour}, {119, Hour, Hour}};
	++Folder.Shown.Revision;
	CHECK(Pages.Refresh());
	CHECK(Pages.Rows().size() == 11);
	CHECK(RowOf(Text::SyncNow.Label).Value == Text::NotSynced);
	CHECK(RowOf(Text::Conflict.Label).Value == Text::KeepDevices);
	CHECK(RowOf(Text::Conflict.Label).Help == OptionsText::Fill(Text::Conflict.Help, {"Card 2", "No.03", "2:00:00", "3:00:00"}));
	REQUIRE(Confirm(Text::Conflict.Label));
	CHECK(Pages.IsAsking());
	CHECK(Folder.Resolved.empty());
	CHECK(RowOf(Text::Conflict.Label).Help == OptionsText::Fill(Text::ConflictAsked, {"Card 2", "No.03"}));
	// The other side chosen, or the row left, it is asked anew.
	REQUIRE(Pages.Step(RowNamed(Pages.Rows(), Text::Conflict.Label), 1));
	CHECK_FALSE(Pages.IsAsking());
	CHECK(RowOf(Text::Conflict.Label).Value == Text::KeepFolders);
	REQUIRE(Confirm(Text::Conflict.Label));
	Pages.CursorMoved();
	CHECK_FALSE(Pages.IsAsking());
	REQUIRE(Confirm(Text::Conflict.Label));
	REQUIRE(Confirm(Text::Conflict.Label));
	REQUIRE(Folder.Resolved == std::vector<std::pair<int32, bool>>{{17, true}});
	CHECK(Pages.Refresh());
	CHECK(RowOf(Text::Conflict.Label).Value == Text::KeepDevices);
	CHECK(RowOf(Text::Conflict.Label).Help == OptionsText::Fill(Text::Conflict.Help, {"Card 8", "No.15", "1:00:00", "1:00:00"}));
	REQUIRE(Confirm(Text::Conflict.Label));
	REQUIRE(Confirm(Text::Conflict.Label));
	CHECK(Folder.Resolved.back() == std::pair<int32, bool>{119, false});
	CHECK(Pages.Refresh());
	CHECK(RowNamed(Pages.Rows(), Text::Conflict.Label) == -1);
}

TEST_CASE("Everything the saves pages tell is in the game's font and fits the help", "[Menu][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	Testing::InEachMenuLanguage([&](const FMesFont& Font)
	{
		const std::string Card = OptionsText::Fill(Text::Card, {"4"});
		std::vector<FSettingsRow> Told;
		for (const OptionsText::FHelp& Lines : {Text::Unreadable, Text::NotACard, Text::NoSaves, Text::NothingToBackUp, Text::CopyFailed, Text::DamagedCard, Text::WriteFailed})
		{
			Told.push_back({"", "", OptionsText::Fill(Lines)});
		}
		Told.push_back({"", "", OptionsText::Fill(Text::Copied, {OptionsText::Counted(Text::OneSave, Text::ManySaves, 15), Card})});
		Told.push_back({"", "", OptionsText::Fill(Text::Exported, {Card})});
		Told.push_back({"", "", OptionsText::Fill(Text::SaveHelp, {"No.15", "99:59:59"})});
		Told.push_back({OptionsText::Fill(Text::Copy.Label, {OptionsText::Counted(Text::OneSave, Text::ManySaves, 15)}), OptionsText::Fill(Text::Overwrites, {"15"}),
			OptionsText::Fill(Text::OverwriteHelp, {Card, "No.01 No.02 No.03 No.04 +11"})});
		Told.push_back({std::string(Text::NoFolders), std::string(Text::Drive), OptionsText::Fill(Text::OverwriteAsked, {Card, "No.01 No.02 No.03 No.04 +11"})});

		// The device's transfers, a name as long as the page shows one.
		const std::string Name = "Xenogears (USA undub) (Disc..";
		for (const OptionsText::FHelp& Lines : Text::Failures)
		{
			Told.push_back({"", "", OptionsText::Fill(Lines, {Name})});
		}
		for (const OptionsText::FHelp& Lines : {Text::Import.Help, Text::ExportPickedHelp, Text::RestoreAsked, Text::Picking, Text::LogSaved, Text::OnlyDiscFolder})
		{
			Told.push_back({"", "", OptionsText::Fill(Lines)});
		}
		Told.push_back({"", "", OptionsText::Fill(Text::Copying, {"12", "12", Name, "100"})});
		Told.push_back({"", "", OptionsText::Fill(Text::ScanningDiscs, {Name, "1234"})});
		Told.push_back({std::string(Text::AddDiscFolder.Label), "", OptionsText::Fill(Text::AddDiscFolder.Help)});
		Told.push_back({"", "", OptionsText::Fill(Text::DiscsCopied, {OptionsText::Counted(Text::OneFile, Text::ManyFiles, 12)})});
		Told.push_back({"", "", OptionsText::Fill(Text::BackedUp, {OptionsText::Counted(Text::OneFile, Text::ManyFiles, 128)})});
		Told.push_back({"", "", OptionsText::Fill(Text::Restored, {OptionsText::Counted(Text::OneFile, Text::ManyFiles, 128)})});
		Told.push_back({"", "", OptionsText::Fill(Text::CardSaved, {"Card 8.mcr"})});
		Told.push_back({std::string(Text::DiscFolder.Label), "Xenogears 12", OptionsText::Fill(Text::DiscFolder.Help)});
		Told.push_back({std::string(Text::DiscFolder.Label), std::string(Text::NoDiscFolder), OptionsText::Fill(Text::ChoosingDiscFolder)});
		Told.push_back({"", "", OptionsText::Fill(Text::NoFolderDialog)});
		Told.push_back({std::string(Text::SaveFolder.Label), "Xenogears 12", OptionsText::Fill(Text::SaveFolder.Help)});
		for (const OptionsText::FWords& Value : {Text::Synced, Text::Syncing, Text::NotSynced})
		{
			Told.push_back({std::string(Text::SyncNow.Label), std::string(Value), OptionsText::Fill(Text::SyncNow.Help)});
		}
		Told.push_back({std::string(Text::StopSync.Label), "", OptionsText::Fill(Text::StopSync.Help)});
		Told.push_back({std::string(Text::Conflict.Label), std::string(Text::KeepDevices), OptionsText::Fill(Text::Conflict.Help, {Card, "No.15", "99:59:59", "99:59:59"})});
		Told.push_back({std::string(Text::Conflict.Label), std::string(Text::KeepFolders), OptionsText::Fill(Text::ConflictAsked, {Card, "No.15"})});
		for (const OptionsText::FHelp& Lines : {Text::FolderUnreachable, Text::FolderUnwritable, Text::FolderDamaged})
		{
			Told.push_back({"", "", OptionsText::Fill(Lines)});
		}
		Testing::CheckOptionsRowsFit(Told, Font);
	});
}

TEST_CASE("What can be done with a row of the saves' pages is what does something there", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const FMesResident Resident = Testing::LoadMesResident(*Disc);
	const auto Executable = ReadBootExecutable(*Disc);
	REQUIRE(Executable);
	const auto Index = FGameFileIndex::Read(*Executable);
	REQUIRE(Index);
	const auto Resources = FMenuResources::Load(Disc->Image(), *Index, *Executable);
	REQUIRE(Resources);
	auto NewGame = LoadNewGameState(Disc->Image(), *Index, Resident.NameTables);
	REQUIRE(NewGame);
	FScratchFolder Scratch("WeltallSaveDeeds");
	FSaveStore Store(Scratch.Path / "Saves");
	REQUIRE_FALSE(Store.Write(4, WriteOriginalSave(*NewGame, 4, 0, Resident.NameTables, Resident.Font.LeadByte())));

	FFakeDeviceFiles Files;
	FFakeDiscFolder Folder;
	const auto Check = [](const std::function<std::unique_ptr<FMenuSavePages>()>& Open)
	{
		const std::vector<FSettingsRow> Rows = Open()->Rows();
		for (int32 Row = 0; Row < static_cast<int32>(Rows.size()); ++Row)
		{
			const std::string& Label = Rows[static_cast<std::size_t>(Row)].Label;
			INFO(Open()->Title() << ": " << Label);
			Testing::CheckRowDeeds(Open()->Deeds(Row), [&](int32 Direction) { return Open()->Step(Row, Direction); },
				[&]
				{
					// The saves are restored at the second Confirm, the first only asks.
					const auto Shown = Open();
					return Shown->Activate(Row) && ((Label != Text::Restore.Label && Label != Text::Conflict.Label) || Shown->Activate(Row));
				});
		}
	};
	SECTION("On a computer")
	{
		const auto Pages = [&] { return std::make_unique<FMenuSavePages>(Store, *Resources); };
		Check(Pages);
		REQUIRE(Pages()->Activate(1));
		Store.KeepImportFolder(Scratch.Path / "Saves" / "Cards");
		const auto Browsing = [&]
		{
			auto Shown = Pages();
			REQUIRE(Shown->Activate(0));
			return Shown;
		};
		Check(Browsing);
		Check([&]
			{
				auto Shown = Browsing();
				REQUIRE(Shown->Activate(RowNamed(Shown->Rows(), "Card 1.mcr")));
				REQUIRE(Shown->Page() == ESavesPage::Import);
				return Shown;
			});
	}
	SECTION("Through a device's picker, while a transfer goes and while none does")
	{
		const bool bBusy = GENERATE(false, true);
		Check([&]
			{
				Files.Shown = {};
				Files.Shown.State = bBusy ? ETransferState::Copying : ETransferState::Idle;
				return std::make_unique<FMenuSavePages>(Store, *Resources, &Files);
			});
	}
	SECTION("With a dialog for the disc folder, open or not, or without")
	{
		Folder.bDialog = GENERATE(false, true);
		const bool bOpen = GENERATE(false, true);
		Check([&]
			{
				Folder.bOpen = bOpen;
				return std::make_unique<FMenuSavePages>(Store, *Resources, nullptr, &Folder);
			});
	}
	SECTION("With a folder the saves are synced with, chosen or not, and the picker open for it or not")
	{
		const bool bChosen = GENERATE(false, true);
		const bool bOpen = GENERATE(false, true);
		FFakeSaveFolder Synced;
		Check([&]
			{
				Synced.Shown = {};
				Synced.Shown.bChoosing = bOpen;
				if (bChosen)
				{
					Synced.Shown.State = ESaveFolderState::Synced;
					Synced.Shown.Folder = "Sync";
					Synced.Shown.Conflicts = {{1, 60, 120}};
				}
				return std::make_unique<FMenuSavePages>(Store, *Resources, &Files, &Folder, &Synced);
			});
	}
}
