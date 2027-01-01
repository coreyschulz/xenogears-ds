#include "Host/SaveFolder.h"
#include "Foundation/WholeFiles.h"
#include "Game/OriginalSave.h"
#include "Game/SaveStore.h"
#include "Menu/OptionsText.h"

#include <catch_amalgamated.hpp>

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

using namespace Weltall;

// The player's saves and a folder of theirs kept in step: what goes to which side, and that no save is ever lost by it.
namespace
{
	namespace Text = OptionsText::Saves;
	using FBytes = std::vector<uint8>;

	FBytes MakeSave(uint8 Mark)
	{
		FBytes Data(FOriginalSave::DataSize, 0);
		Data[0x40] = Mark;
		const FOriginalSave Save = FOriginalSave::WithChecksum(std::move(Data));
		return {Save.Data().begin(), Save.Data().end()};
	}

	/** The player's folder as the test plays it. */
	class FFakeStorage final : public ISaveFolderStorage
	{
	public:
		std::string Chosen = "content://folder";
		std::map<std::string, FBytes> Files;
		bool bReachable = true;
		bool bWritable = true;
		/** Once: a write breaks off in the middle. */
		bool bBreaksOff = false;
		/** Done once as the folder has been listed, as by another program. */
		std::function<void()> Meanwhile;
		int32 Opened = 0;
		int32 Writes = 0;

		void Choose() override { ++Opened; }
		void Forget() override { Chosen.clear(); }
		std::string Id() override { return Chosen; }
		std::string Place() override { return "Internal storage/Sync/Xenogears"; }

		TResult<std::vector<std::string>> List() override
		{
			if (!bReachable)
			{
				return MakeError("it is gone");
			}
			std::vector<std::string> Names;
			for (const auto& [Name, Bytes] : Files)
			{
				Names.push_back(Name);
			}
			return Names;
		}

		TResult<FBytes> Read(const std::string& Path) override
		{
			const auto Found = Files.find(Path);
			if (Found == Files.end())
			{
				return MakeError("it is not there");
			}
			FBytes Bytes = Found->second;
			if (const auto Do = std::exchange(Meanwhile, nullptr))
			{
				Do();
			}
			return Bytes;
		}

		std::optional<FError> Write(const std::string& Path, std::span<const uint8> Bytes) override
		{
			if (!bWritable)
			{
				return MakeError("it is full");
			}
			++Writes;
			if (std::exchange(bBreaksOff, false))
			{
				Files[Path] = FBytes(Bytes.begin(), Bytes.begin() + 100);
				return MakeError("the card was pulled out");
			}
			Files[Path] = FBytes(Bytes.begin(), Bytes.end());
			return std::nullopt;
		}

		std::optional<FError> Remove(const std::string& Path) override
		{
			Files.erase(Path);
			return std::nullopt;
		}
	};

	/** Saves in a folder of the test's own, the player's folder, and the two kept in step. */
	struct FSides
	{
		std::filesystem::path Path;
		FFakeStorage Folder;
		FSaveStore Store;
		FSaveFolderSync Sync;
		std::optional<std::string> Line;

		explicit FSides(const char* Name, const std::string& Within = {})
			: Path(Emptied(std::filesystem::temp_directory_path() / Name)), Store(Path), Sync(Folder, [](EReport, const std::string&) {})
		{
			Within_ = Within;
		}

		~FSides()
		{
			Sync.Finish();
			Emptied(Path);
		}

		static std::filesystem::path Emptied(const std::filesystem::path& Folder)
		{
			std::error_code Error;
			std::filesystem::remove_all(Folder, Error);
			return Folder;
		}

		/** The game starts. */
		void Begin()
		{
			Sync.Use(Path, Within_);
			Settle();
		}

		/** Synced until nothing is left to do, the game going on all the while. */
		void Settle()
		{
			Line.reset();
			for (int32 Time = 0; Time < 5; ++Time)
			{
				Sync.Finish();
				if (const std::optional<std::string> Told = Sync.Follow(false))
				{
					Line = Told;
				}
			}
			Sync.Finish();
			CHECK(Sync.Status().State != ESaveFolderState::Syncing);
		}

		void Again()
		{
			REQUIRE(Sync.Sync());
			Settle();
		}

		std::optional<FBytes> Here(int32 Slot) const { return *Store.ReadBytes(Slot); }
		std::optional<FBytes> There(int32 Slot) const
		{
			const auto Found = Folder.Files.find(Within_.empty() ? FSaveStore::SlotPath(Slot) : Within_ + "/" + FSaveStore::SlotPath(Slot));
			return Found == Folder.Files.end() ? std::nullopt : std::optional(Found->second);
		}
		void PutHere(int32 Slot, uint8 Mark) { REQUIRE_FALSE(Store.Copy(Slot, MakeSave(Mark))); }
		void PutThere(int32 Slot, uint8 Mark) { Folder.Files[FSaveStore::SlotPath(Slot)] = MakeSave(Mark); }
		bool AreBoth(int32 Slot, uint8 Mark) const { return Here(Slot) == MakeSave(Mark) && There(Slot) == MakeSave(Mark); }

		std::string Within_;
	};
}

TEST_CASE("The save folder takes the saves that are here alone, and gives those that are there alone", "[Host]")
{
	FSides Sides("XenogearsSaveFolderFirst");
	Sides.PutHere(0, 1);
	Sides.PutThere(17, 2);
	Sides.PutHere(119, 3);
	Sides.PutThere(119, 3);
	Sides.Folder.Files["Card1/No01.sync-conflict.sav"] = MakeSave(9);
	Sides.Folder.Files["Card1/No16.sav"] = MakeSave(9);
	Sides.Begin();
	CHECK(Sides.AreBoth(0, 1));
	CHECK(Sides.AreBoth(17, 2));
	CHECK(Sides.AreBoth(119, 3));
	CHECK(Sides.Folder.Files.size() == 5);
	CHECK(Sides.Folder.Writes == 1);
	const FSaveFolderStatus Status = Sides.Sync.Status();
	CHECK(Status.State == ESaveFolderState::Synced);
	CHECK(Status.Folder == "Internal storage/Sync/Xenogears");
	CHECK(Status.Conflicts.empty());
	CHECK(Sides.Line == OptionsText::Fill(Text::GotSaves, {"1 save"}));

	// Nothing more to do, and nothing to tell.
	Sides.Again();
	CHECK(Sides.Folder.Writes == 1);
	CHECK_FALSE(Sides.Line);
}

TEST_CASE("A save changed on one side since the last sync takes the place of the other's", "[Host]")
{
	FSides Sides("XenogearsSaveFolderNewer");
	Sides.PutHere(3, 1);
	Sides.PutHere(4, 1);
	Sides.Begin();
	REQUIRE(Sides.AreBoth(3, 1));
	Sides.PutHere(3, 2);
	Sides.PutThere(4, 5);
	// A new program knows what the last one left.
	FSaveFolderSync Next(Sides.Folder, [](EReport, const std::string&) {});
	Next.Use(Sides.Path, "");
	Next.Finish();
	Next.Follow(false);
	Next.Finish();
	CHECK(Sides.AreBoth(3, 2));
	CHECK(Sides.AreBoth(4, 5));
	CHECK(Next.Status().Conflicts.empty());
}

TEST_CASE("The game's saves are synced as they are made, and none is lost that is made during a sync", "[Host]")
{
	FSides Sides("XenogearsSaveFolderMade");
	Sides.PutThere(1, 7);
	Sides.Begin();
	Sides.Store.SetChanged([&] { Sides.Sync.Sync(); });
	Sides.PutHere(0, 1);
	Sides.PutHere(0, 2);
	Sides.PutHere(0, 3);
	Sides.Settle();
	CHECK(Sides.AreBoth(0, 3));

	// A newer one comes in while the player saves to the same slot: both changed, and neither is lost.
	Sides.PutThere(1, 8);
	REQUIRE(Sides.Sync.Sync());
	Sides.Sync.Finish();
	Sides.PutHere(1, 9);
	Sides.Settle();
	CHECK(Sides.Here(1) == MakeSave(9));
	CHECK(Sides.There(1) == MakeSave(8));
	CHECK(Sides.Sync.Status().Conflicts.size() == 1);
}

TEST_CASE("Saves that come in wait while the player looks at the cards", "[Host]")
{
	FSides Sides("XenogearsSaveFolderHeld");
	Sides.PutThere(2, 1);
	Sides.Sync.Use(Sides.Path, "");
	Sides.Sync.Finish();
	CHECK_FALSE(Sides.Sync.Follow(true));
	CHECK_FALSE(Sides.Here(2));
	CHECK(Sides.Sync.Status().State == ESaveFolderState::Syncing);
	Sides.Settle();
	CHECK(Sides.AreBoth(2, 1));
	CHECK(Sides.Sync.Status().State == ESaveFolderState::Synced);

	// So does what the player is told, and a conflict matters more than the save that came in with it.
	Sides.PutThere(3, 1);
	Sides.PutHere(4, 1);
	Sides.PutThere(4, 2);
	REQUIRE(Sides.Sync.Sync());
	Sides.Sync.Finish();
	CHECK_FALSE(Sides.Sync.Follow(true));
	CHECK(Sides.Sync.Follow(false) == std::string(Text::ConflictNotice));
	CHECK(Sides.Here(3) == MakeSave(1));
}

TEST_CASE("A save changed on both sides stays as it is on each until the player chooses", "[Host]")
{
	FSides Sides("XenogearsSaveFolderConflict");
	const bool bKeepFolders = GENERATE(false, true);
	const bool bSyncedBefore = GENERATE(false, true);
	if (bSyncedBefore)
	{
		Sides.PutHere(20, 1);
		Sides.PutHere(21, 1);
		Sides.Begin();
	}
	Sides.PutHere(20, 2);
	Sides.PutThere(20, 3);
	Sides.PutHere(21, 4);
	Sides.PutThere(21, 5);
	Sides.Begin();
	CHECK(Sides.Line == std::string(Text::ConflictNotice));
	REQUIRE(Sides.Sync.Status().Conflicts.size() == 2);
	CHECK(Sides.Sync.Status().Conflicts[0].Slot == 20);
	CHECK(Sides.Here(20) == MakeSave(2));
	CHECK(Sides.There(20) == MakeSave(3));
	// Told once.
	Sides.Again();
	CHECK_FALSE(Sides.Line);

	CHECK_FALSE(Sides.Sync.Resolve(22, bKeepFolders));
	REQUIRE(Sides.Sync.Resolve(20, bKeepFolders));
	CHECK(Sides.Sync.Status().Conflicts.size() == 1);
	Sides.Settle();
	CHECK(Sides.AreBoth(20, bKeepFolders ? 3 : 2));
	REQUIRE(Sides.Sync.Status().Conflicts.size() == 1);
	CHECK(Sides.Sync.Status().Conflicts[0].Slot == 21);

	// The choice was between two saves: with another there by now it is asked again.
	Sides.PutThere(21, 6);
	REQUIRE(Sides.Sync.Resolve(21, bKeepFolders));
	Sides.Settle();
	CHECK(Sides.Here(21) == MakeSave(4));
	CHECK(Sides.There(21) == MakeSave(6));
	CHECK(Sides.Sync.Status().Conflicts.size() == 1);
}

TEST_CASE("A save removed here goes from the folder, and one gone from the folder comes back", "[Host]")
{
	FSides Sides("XenogearsSaveFolderRemoved");
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		Sides.PutHere(Slot, 1);
	}
	Sides.Begin();
	REQUIRE_FALSE(Sides.Store.Remove(0));
	REQUIRE_FALSE(Sides.Store.Remove(1));
	// Played on elsewhere meanwhile.
	Sides.PutThere(1, 2);
	Sides.Folder.Files.erase(FSaveStore::SlotPath(2));
	Sides.Again();
	CHECK_FALSE(Sides.Here(0));
	CHECK_FALSE(Sides.There(0));
	CHECK(Sides.AreBoth(1, 2));
	CHECK(Sides.AreBoth(2, 1));

	// An emptied folder empties nothing here.
	Sides.Folder.Files.clear();
	Sides.Again();
	CHECK(Sides.AreBoth(1, 2));
	CHECK(Sides.AreBoth(2, 1));
}

TEST_CASE("A damaged save goes to neither side", "[Host]")
{
	FSides Sides("XenogearsSaveFolderDamaged");
	Sides.PutHere(0, 1);
	Sides.PutHere(1, 1);
	Sides.Begin();
	FBytes Half = MakeSave(2);
	Half.resize(1000);
	Sides.Folder.Files[FSaveStore::SlotPath(0)] = Half;
	Sides.PutHere(0, 3);
	REQUIRE_FALSE(Sides.Store.Copy(1, Half));
	Sides.Again();
	CHECK(Sides.Here(0) == MakeSave(3));
	CHECK(Sides.There(0) == Half);
	CHECK(Sides.Here(1) == Half);
	CHECK(Sides.There(1) == MakeSave(1));
	CHECK(Sides.Sync.Status().State == ESaveFolderState::Damaged);

	// Copied whole by now.
	Sides.PutThere(0, 1);
	Sides.Again();
	CHECK(Sides.AreBoth(0, 3));
}

TEST_CASE("A save whose writing to the folder broke off is written again", "[Host]")
{
	FSides Sides("XenogearsSaveFolderBroken");
	Sides.PutHere(0, 1);
	Sides.Begin();
	Sides.PutHere(0, 2);
	Sides.Folder.bBreaksOff = true;
	Sides.Again();
	CHECK(Sides.Sync.Status().State == ESaveFolderState::Unwritable);
	CHECK(Sides.Line == std::string(Text::UnwritableNotice));
	CHECK(Sides.There(0)->size() == 100);
	Sides.Again();
	CHECK(Sides.AreBoth(0, 2));
	CHECK(Sides.Sync.Status().State == ESaveFolderState::Synced);
}

TEST_CASE("A save another program puts into the folder while this one is about to write there is not written over", "[Host]")
{
	FSides Sides("XenogearsSaveFolderMeanwhile");
	Sides.PutHere(0, 1);
	Sides.Begin();
	Sides.PutHere(0, 2);
	Sides.Folder.Meanwhile = [&] { Sides.PutThere(0, 3); };
	Sides.Again();
	CHECK(Sides.Here(0) == MakeSave(2));
	CHECK(Sides.There(0) == MakeSave(3));
	CHECK(Sides.Sync.Status().Conflicts.size() == 1);
}

TEST_CASE("A save folder that is not to be had, or is full, costs no save and is told of once", "[Host]")
{
	FSides Sides("XenogearsSaveFolderGone");
	Sides.PutHere(0, 1);
	Sides.Begin();
	Sides.Folder.bReachable = false;
	Sides.PutHere(0, 2);
	Sides.Again();
	CHECK(Sides.Sync.Status().State == ESaveFolderState::Unreachable);
	CHECK(Sides.Line == std::string(Text::UnreachableNotice));
	Sides.Again();
	CHECK_FALSE(Sides.Line);
	Sides.Folder.bReachable = true;
	Sides.Folder.bWritable = false;
	Sides.Again();
	CHECK(Sides.Sync.Status().State == ESaveFolderState::Unwritable);
	CHECK(Sides.There(0) == MakeSave(1));
	Sides.Folder.bWritable = true;
	Sides.Again();
	CHECK(Sides.AreBoth(0, 2));
}

TEST_CASE("The folder is chosen, given up and chosen again, or another in its place, without a save lost", "[Host]")
{
	FSides Sides("XenogearsSaveFolderChosen");
	Sides.Folder.Chosen.clear();
	Sides.PutHere(0, 1);
	Sides.PutHere(1, 1);
	Sides.Begin();
	CHECK(Sides.Sync.Status().State == ESaveFolderState::None);
	CHECK(Sides.Sync.Status().Folder.empty());
	CHECK_FALSE(Sides.Sync.Sync());
	CHECK_FALSE(Sides.Sync.Stop());

	REQUIRE(Sides.Sync.Choose());
	CHECK(Sides.Sync.Status().bChoosing);
	CHECK_FALSE(Sides.Sync.Choose());
	CHECK(Sides.Folder.Opened == 1);
	Sides.Folder.Chosen = "content://folder";
	Sides.Sync.Chosen();
	Sides.Settle();
	CHECK_FALSE(Sides.Sync.Status().bChoosing);
	CHECK(Sides.AreBoth(0, 1));

	REQUIRE(Sides.Sync.Stop());
	Sides.Settle();
	CHECK(Sides.Sync.Status().State == ESaveFolderState::None);
	CHECK(Sides.AreBoth(0, 1));
	// What is removed here meanwhile was not meant for the folder: chosen again, it gives the save back.
	REQUIRE_FALSE(Sides.Store.Remove(0));
	Sides.Folder.Chosen = "content://folder";
	Sides.Sync.Chosen();
	Sides.Settle();
	CHECK(Sides.AreBoth(0, 1));

	// Of another folder nothing is known yet: what is missing there is not taken for removed, what differs is asked about.
	Sides.Folder.Chosen = "content://another";
	Sides.Folder.Files.clear();
	Sides.PutThere(1, 4);
	Sides.Sync.Chosen();
	Sides.Settle();
	CHECK(Sides.AreBoth(0, 1));
	CHECK(Sides.Here(1) == MakeSave(1));
	CHECK(Sides.Sync.Status().Conflicts.size() == 1);
}

TEST_CASE("The Japanese release's saves have their own folder in the player's", "[Host]")
{
	FSides Sides("XenogearsSaveFolderJapan", "Japan");
	Sides.PutThere(0, 1);
	Sides.PutHere(5, 2);
	Sides.Begin();
	CHECK_FALSE(Sides.Here(0));
	CHECK(Sides.Folder.Files.at("Japan/Card1/No06.sav") == MakeSave(2));
	CHECK(Sides.Sync.Status().State == ESaveFolderState::Synced);
}
