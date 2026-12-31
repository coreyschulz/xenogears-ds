#include "Host/DeviceFiles.h"

#include "Host/PlayerMods.h"
#include "Host/SettingsKeeper.h"
#include "Support/TestFolder.h"
#include "Support/ZipWriter.h"

#include <catch_amalgamated.hpp>

#include <chrono>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

using namespace Weltall;

// The player's files through a device's pickers: what each transfer is asked for with, what its end is taken for, and what
// becomes of a mod it brought. The device is a folder, and its picker one that copies nothing.
namespace
{
	namespace fs = std::filesystem;

	constexpr const char* Texture = "49b52d64-1a585016.png";

	class FNoPicker final : public IFilePicker
	{
	public:
		struct FOpened
		{
			EDeviceTransfer Kind;
			fs::path Path;
			std::string Name;
		};

		void Open(EDeviceTransfer Kind, const fs::path& Path, const std::string& Name) override { Opened.push_back({Kind, Path, Name}); }
		TResult<std::unique_ptr<IByteSource>> Read(const std::string& Address) override { return MakeError("nothing is at " + Address); }
		void Keep(const std::vector<std::string>&) override {}

		std::vector<FOpened> Opened;
	};

	struct FDevice
	{
		FDevice() : Folder("WeltallDeviceFiles")
		{
			Folder.Put("Games/readme.txt", "x");
			Files.emplace(Picker, FDeviceFiles::FFolders{Folder.Path, Folder.Path / "Saves", Folder.Path / "Logs", Folder.Path / "Import"}, "The Game",
				[](EReport, const std::string&) {});
			// Its first listing, of what is there from the start.
			WaitForListing(0);
		}

		/** A listing is made on a thread of its own: this waits for one after Revision. */
		void WaitForListing(uint64 Revision) const
		{
			for (int Tries = 0; Tries < 500 && Files->Status().Revision <= Revision; ++Tries)
			{
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
			}
			REQUIRE(Files->Status().Revision > Revision);
		}

		/** A transfer of a mod to its end: File is all that was picked. */
		void Bring(EDeviceTransfer Kind, const fs::path& File, const std::string& Name)
		{
			REQUIRE(Files->Start(Kind));
			Folder.Put(fs::path(".Adding") / File, "x");
			Files->Tell({.Kind = Kind, .State = ETransferState::Done, .Name = Name, .Files = 1});
		}

		Testing::FTestFolder Folder;
		FNoPicker Picker;
		std::optional<FDeviceFiles> Files;
	};
}

TEST_CASE("A transfer opens the device's picker for its folder, one at a time", "[Host]")
{
	FDevice Device;
	FDeviceFiles& Files = *Device.Files;
	const fs::path& Root = Device.Folder.Path;
	CHECK_FALSE(Files.Status().Running());

	REQUIRE(Files.Start(EDeviceTransfer::BackUp));
	CHECK(Files.Status().State == ETransferState::Picking);
	CHECK(Files.Status().Kind == EDeviceTransfer::BackUp);
	REQUIRE(Device.Picker.Opened.size() == 1);
	CHECK(Device.Picker.Opened.back().Path == Root / "Saves");
	const std::string Name = Device.Picker.Opened.back().Name;
	INFO(Name);
	CHECK(Name.starts_with("The Game saves 20"));
	CHECK(Name.ends_with(".zip"));

	// Nothing else until it is over.
	CHECK_FALSE(Files.Start(EDeviceTransfer::Restore));
	CHECK(Files.RemoveMod("Mods/Any") == EModRemoval::Failed);
	CHECK(Device.Picker.Opened.size() == 1);
	const uint64 Before = Files.Status().Revision;
	Files.Tell({.Kind = EDeviceTransfer::BackUp, .State = ETransferState::Copying, .Name = "Card1/No01.sav", .File = 2, .Files = 4, .Copied = 10, .Total = 40});
	CHECK(Files.Status().Running());
	CHECK(Files.Status().Percent() == 25);
	CHECK(Files.Status().Revision > Before);
	Files.Tell({.Kind = EDeviceTransfer::BackUp, .State = ETransferState::Cancelled});
	CHECK_FALSE(Files.Status().Running());

	REQUIRE(Files.Start(EDeviceTransfer::Restore));
	CHECK(Device.Picker.Opened.back().Path == Root / "Saves");
	Files.Tell({.Kind = EDeviceTransfer::Restore, .State = ETransferState::Failed, .Failure = ETransferFailure::NotABackup, .Name = "a.zip"});
	CHECK(Files.Status().Failure == ETransferFailure::NotABackup);
	CHECK(Files.Status().Name == "a.zip");

	REQUIRE(Files.Start(EDeviceTransfer::Log));
	CHECK(Files.Status().Failure == ETransferFailure::None);
	CHECK(Device.Picker.Opened.back().Path == Root / "Logs");
	CHECK(Device.Picker.Opened.back().Name.starts_with("The Game logs 20"));
	Files.Tell({.Kind = EDeviceTransfer::Log, .State = ETransferState::Done, .Name = "logs.zip", .Files = 1});

	REQUIRE(Files.Start(EDeviceTransfer::CardImage, Root / "Cards" / "card1.mcr"));
	CHECK(Device.Picker.Opened.back().Path == Root / "Cards" / "card1.mcr");
	CHECK(Device.Picker.Opened.back().Name == "card1.mcr");
}

TEST_CASE("The end of a transfer begun in an earlier run of the program is there for a page to tell, once", "[Host]")
{
	FDevice Device;
	FDeviceFiles& Files = *Device.Files;
	CHECK_FALSE(Files.TakeUntoldEnd());
	// The system ended the program while its picker was open, and started this one for the answer.
	Files.Tell({.Kind = EDeviceTransfer::BackUp, .State = ETransferState::Copying, .Name = "Card1/No01.sav", .File = 1, .Files = 2});
	CHECK_FALSE(Files.TakeUntoldEnd());
	Files.Tell({.Kind = EDeviceTransfer::BackUp, .State = ETransferState::Done, .Name = "saves.zip", .Files = 2});
	CHECK(Files.TakeUntoldEnd());
	CHECK_FALSE(Files.TakeUntoldEnd());
	Files.Tell({.Kind = EDeviceTransfer::Restore, .State = ETransferState::Failed, .Failure = ETransferFailure::NotABackup, .Name = "a.zip"});
	CHECK(Files.TakeUntoldEnd());

	// One left with nothing picked has nothing to tell, and one begun here is followed by the page that began it.
	Files.Tell({.Kind = EDeviceTransfer::Restore, .State = ETransferState::Cancelled});
	CHECK_FALSE(Files.TakeUntoldEnd());
	Files.Tell({.Kind = EDeviceTransfer::BackUp, .State = ETransferState::Done, .Name = "saves.zip", .Files = 2});
	REQUIRE(Files.Start(EDeviceTransfer::Log));
	CHECK_FALSE(Files.TakeUntoldEnd());
	Files.Tell({.Kind = EDeviceTransfer::Log, .State = ETransferState::Done, .Name = "logs.zip", .Files = 1});
	CHECK_FALSE(Files.TakeUntoldEnd());
}

TEST_CASE("The discs are not a transfer's where the game reads them from the player's folder", "[Host]")
{
	FDevice Device;
	CHECK_FALSE(Device.Files->Start(EDeviceTransfer::Discs));
	CHECK_FALSE(Device.Files->Start(EDeviceTransfer::DiscFolder));
	CHECK(Device.Picker.Opened.empty());
	CHECK_FALSE(Device.Files->Status().Running());
}

TEST_CASE("A file picked to import is alone in its folder", "[Host]")
{
	FDevice Device;
	Device.Folder.Put("Import/older.mcr", "x");
	REQUIRE(Device.Files->Start(EDeviceTransfer::ImportFile));
	CHECK(Device.Folder.Read("Import/older.mcr") == "(none)");
	Device.Folder.Put("Import/Épée.mcr", "x");
	Device.Files->Tell({.Kind = EDeviceTransfer::ImportFile, .State = ETransferState::Done, .Name = "Épée.mcr", .Files = 1});
	const FTransferStatus Status = Device.Files->Status();
	CHECK(Status.State == ETransferState::Done);
	CHECK(fs::is_regular_file(Status.Picked));
}

TEST_CASE("A mod brought in is put in its place, listed, used and removed", "[Host][Mods]")
{
	FDevice Device;
	FDeviceFiles& Files = *Device.Files;
	const FReportLine Quiet = [](EReport, const std::string&) {};
	FSettingsKeeper Settings(Device.Folder.Path / "Settings.txt", Quiet);
	FPlayerMods PlayerMods(Device.Folder.Path / "Games", Settings.Settings(), Quiet);
	int Reloads = 0;
	const auto Follow = [&]() { Files.Follow(PlayerMods, Settings, [&Reloads]() { ++Reloads; }); };
	REQUIRE(Files.Mods().empty());

	Device.Bring(EDeviceTransfer::ModZip, fs::path("Pack") / Texture, "Pack.zip");
	CHECK(Device.Picker.Opened.back().Path == Device.Folder.Path / ".Adding");
	REQUIRE(Files.Status().Added);
	CHECK(Files.Status().Added->Content == EAddedContent::Textures);
	CHECK(Files.Status().Added->Name == "Pack");
	REQUIRE(Files.Mods().size() == 1);
	CHECK(Files.Mods().front().Kind == EModItemKind::Textures);
	CHECK(fs::is_regular_file(Device.Folder.Path / "Assets" / "textures" / "Pack" / Texture));

	// It was added to be used: the switch goes on, by which it is found; another is found as it comes.
	CHECK_FALSE(Settings.Settings().bExternalAssets);
	Follow();
	CHECK(Settings.Settings().bExternalAssets);
	CHECK(Reloads == 0);
	Device.Bring(EDeviceTransfer::ModFolder, fs::path("deeper") / Texture, "Other");
	Follow();
	CHECK(Reloads == 1);
	Follow();
	CHECK(Reloads == 1);
	REQUIRE(Files.Mods().size() == 2);

	const uint64 Before = Files.Status().Revision;
	CHECK(Files.RemoveMod(Files.Mods().front().Path) == EModRemoval::Removed);
	Device.WaitForListing(Before);
	CHECK(Files.Mods().size() == 1);
	Follow();
	CHECK(Reloads == 2);
}

TEST_CASE("What is no mod adds nothing", "[Host][Mods]")
{
	FDevice Device;
	Device.Bring(EDeviceTransfer::ModZip, "Holiday/photo.jpg", "Holiday.zip");
	const FTransferStatus Status = Device.Files->Status();
	CHECK(Status.State == ETransferState::Failed);
	CHECK(Status.Failure == ETransferFailure::NotAMod);
	CHECK(Status.Name == "Holiday.zip");
	CHECK_FALSE(Status.Added);
	CHECK(Device.Files->Mods().empty());
}

TEST_CASE("A mod copied only in part leaves nothing behind", "[Host][Mods]")
{
	FDevice Device;
	REQUIRE(Device.Files->Start(EDeviceTransfer::ModZip));
	Device.Folder.Put(fs::path(".Adding/Pack") / Texture, "x");
	Device.Files->Tell({.Kind = EDeviceTransfer::ModZip, .State = ETransferState::Failed, .Failure = ETransferFailure::NoRoom, .Name = "another.png"});
	CHECK(Device.Files->Status().Failure == ETransferFailure::NoRoom);
	CHECK_FALSE(fs::exists(Device.Folder.Path / ".Adding"));
	CHECK(Device.Files->Mods().empty());
}

TEST_CASE("A small pack is unpacked, not read where it lies", "[Host][Mods]")
{
	FDevice Device;
	REQUIRE(Device.Files->Start(EDeviceTransfer::ModZip));
	CHECK_FALSE(Device.Files->LinkPack(std::make_unique<FMemoryByteSource>(Testing::MakeZip({{std::string("Pack/") + Texture, {'x'}}})), "Pack.zip", "content://pack"));
	CHECK_FALSE(Device.Files->LinkPack(nullptr, "Pack.zip", "content://pack"));
}
