#pragma once

#include "Foundation/Report.h"
#include "Foundation/Result.h"
#include "Foundation/Types.h"
#include "Foundation/Workers.h"
#include "Menu/MenuSaveFolder.h"

#include <filesystem>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Weltall
{
	/**
	 * The folder the player chose for their saves, as the device hands it over. Files in it are known by their paths there, as
	 * "Card1/No01.sav". What may take a while is asked from a thread of its own, never from two at once.
	 */
	class ISaveFolderStorage
	{
	public:
		virtual ~ISaveFolderStorage() = default;
		/** Opens the picker. Its end is told by FSaveFolderSync::Chosen. */
		virtual void Choose() = 0;
		/** No folder is chosen any more. */
		virtual void Forget() = 0;
		/** What tells the folder chosen from any other, in one line; empty while none is. From any thread, as Place. */
		virtual std::string Id() = 0;
		/** The folder as the player knows it. */
		virtual std::string Place() = 0;

		/** The files in it; an error where it cannot be looked through. What follows speaks of the folder as last listed. */
		virtual TResult<std::vector<std::string>> List() = 0;
		virtual TResult<std::vector<uint8>> Read(const std::string& Path) = 0;
		/** Writes a file over the one there, or a new one, its folder made first. */
		virtual std::optional<FError> Write(const std::string& Path, std::span<const uint8> Bytes) = 0;
		virtual std::optional<FError> Remove(const std::string& Path) = 0;
	};

	/**
	 * Keeps the player's saves and a folder of theirs in step: whatever changed on one side since both were last the same goes
	 * to the other. What they were then is noted beside the saves, so that
	 *
	 * - a save changed on one side alone replaces the other's,
	 * - one changed on both is a conflict: neither is touched until the player chose,
	 * - one removed here is removed there, unless it was changed there since: then it comes back,
	 * - one gone from the folder is put there again: the folder may be half copied or emptied by accident, and no save here is
	 *   ever lost by that,
	 * - a damaged save is never copied to the other side, nor replaced.
	 *
	 * The folder holds what Saves does, in the same places, so that it can be the very folder of Saves on a computer. All of it
	 * is done on a thread of its own, but for the saves that come in, which are put in their places on the game's (Follow).
	 */
	class FSaveFolderSync final : public IMenuSaveFolder
	{
	public:
		/** InStorage must outlive it. */
		WELTALLCORE_API FSaveFolderSync(ISaveFolderStorage& InStorage, FReportLine InReport);
		/** What was begun is finished first. */
		WELTALLCORE_API ~FSaveFolderSync() override;

		/** The saves of the edition played, in Saves, and the folder in the player's that is theirs ("Japan", or none), from now on; then syncs. */
		WELTALLCORE_API void Use(std::filesystem::path Saves, std::string Within);

		WELTALLCORE_API FSaveFolderStatus Status() const override;
		WELTALLCORE_API bool Choose() override;
		/** From any thread. While a sync runs another follows it. */
		WELTALLCORE_API bool Sync() override;
		WELTALLCORE_API bool Stop() override;
		WELTALLCORE_API bool Resolve(int32 Slot, bool bKeepFolders) override;

		/** The picker closed, whether a folder was chosen or not; from any thread. */
		WELTALLCORE_API void Chosen();

		/**
		 * Puts the saves that came in in their places, unless bHold: the player is looking at the cards, which show what was
		 * there. On the game's thread, each frame. What the player is to be told over the game, if anything: that waits too, and
		 * of a conflict rather than of the saves that came in.
		 */
		WELTALLCORE_API std::optional<std::string> Follow(bool bHold);

		/** Waits until no sync is under way, for a test. */
		WELTALLCORE_API void Finish();

	private:
		/** A save of the folder's that is to take the place of the one here, as long as that is still what it was. */
		struct FIncoming
		{
			int32 Slot = 0;
			std::optional<std::vector<uint8>> Was;
			std::vector<uint8> Bytes;
		};

		/** A conflict, by what each side holds. */
		struct FDiffering
		{
			FSaveConflict Told;
			std::string Here;
			std::string There;
		};

		/** What the player chose for one: it holds for these two saves and no others. */
		struct FChoice
		{
			FDiffering Of;
			bool bKeepFolders = false;
		};

		struct FPass
		{
			ESaveFolderState State = ESaveFolderState::None;
			std::vector<FIncoming> Incoming;
			std::vector<FDiffering> Conflicts;
			/** Something changed meanwhile: it is to be done again. */
			bool bAgain = false;
		};

		void Start();
		void Run();
		FPass Pass(const std::filesystem::path& Saves, const std::string& Within, const std::vector<FChoice>& Choices);

		ISaveFolderStorage& Storage;
		const FReportLine Report;

		/** For what follows. */
		mutable std::mutex Access;
		FSaveFolderStatus Current;
		std::filesystem::path Root;
		std::string Prefix;
		std::vector<FIncoming> Waiting;
		std::vector<FDiffering> Differing;
		std::vector<FChoice> Chosens;
		bool bRunning = false;
		bool bAgain = false;
		/** What the player was last told of. */
		ESaveFolderState ToldState = ESaveFolderState::None;
		std::size_t ToldConflicts = 0;
		/** Last: its work is finished before what is above goes. */
		FWorkers Worker;
	};
}
