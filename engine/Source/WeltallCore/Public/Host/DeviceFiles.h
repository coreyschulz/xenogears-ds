#pragma once

#include "Foundation/ByteSource.h"
#include "Foundation/Report.h"
#include "Foundation/Result.h"
#include "Foundation/Workers.h"
#include "Menu/MenuDeviceFiles.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace Weltall
{
	class FPlayerMods;
	class FSettingsKeeper;

	/** How far a transfer is, as the side of it that copies tells. */
	struct FTransferNews
	{
		EDeviceTransfer Kind = EDeviceTransfer::Discs;
		ETransferState State = ETransferState::Idle;
		ETransferFailure Failure = ETransferFailure::None;
		/** As in FTransferStatus. */
		std::string Name;
		int32 File = 0;
		int32 Files = 0;
		uint64 Copied = 0;
		uint64 Total = 0;
		/** What went wrong, for the log. */
		std::string Detail;
	};

	/** A device's file pickers, and what copies the files picked, on threads of its own: the system's part of a transfer. */
	class IFilePicker
	{
	public:
		virtual ~IFilePicker() = default;
		/** Opens the one for Kind. Path is the folder files go into or come from, or the file copied out, which is deleted at the end; Name what is written is to be called. */
		virtual void Open(EDeviceTransfer Kind, const std::filesystem::path& Path, const std::string& Name) = 0;
		/** A file picked before, by its address; from any thread. */
		virtual TResult<std::unique_ptr<IByteSource>> Read(const std::string& Address) = 0;
		/** The permission to read the files at these addresses is kept, and that for any other a mod was read from given back; from any thread. */
		virtual void Keep(const std::vector<std::string>& Addresses) = 0;
	};

	/**
	 * The player's files brought into the game and out of it through the device's own file pickers, where nothing outside the
	 * game reaches its folders: a memory card's image or a save to import, every save into one file and back from one, the
	 * logs into another, a card image to a file the player names, and mods and packs from a zip or a folder. One transfer at a
	 * time, copied while the game goes on. Disc images are not copied: the game reads them from the folder the player chose.
	 */
	class FDeviceFiles final : public IMenuDeviceFiles
	{
	public:
		struct FFolders
		{
			/** The one holding Mods and Assets. */
			std::filesystem::path Root;
			std::filesystem::path Saves;
			std::filesystem::path Logs;
			/** Where a file picked to import is copied, emptied for each. */
			std::filesystem::path Import;
		};

		/** Title is the program's, which the files written are called by. What is given must outlive it. */
		WELTALLCORE_API FDeviceFiles(IFilePicker& InPicker, FFolders InFolders, std::string InTitle, FReportLine InReport);

		WELTALLCORE_API FTransferStatus Status() const override;
		WELTALLCORE_API bool Start(EDeviceTransfer Kind, const std::filesystem::path& File = {}) override;
		WELTALLCORE_API bool TakeUntoldEnd() override;
		WELTALLCORE_API std::vector<FModItem> Mods() const override;
		WELTALLCORE_API EModRemoval RemoveMod(const std::filesystem::path& Path) override;

		/** How far the transfer is. A mod copied in is put in its place here, which takes a while: never on the game's thread. */
		WELTALLCORE_API void Tell(FTransferNews News);

		/**
		 * The zip picked for a mod, open, and the address it is opened by again: whether it is a texture pack so large that it
		 * is read where it lies from now on, instead of unpacked. On the thread that would unpack it.
		 */
		WELTALLCORE_API bool LinkPack(std::unique_ptr<IByteSource> Zip, const std::string& Name, const std::string& Address);

		/**
		 * The game takes what was added since, which the player added to use: Perfect Works offered at once and switched on from
		 * the next start, External assets switched on for a pack; or its replacements found again (Reload), after one more pack or
		 * one less. On its thread, each frame.
		 */
		WELTALLCORE_API void Follow(FPlayerMods& PlayerMods, FSettingsKeeper& Settings, const std::function<void()>& Reload);

	private:
		/** What the folder copied in for a mod held is put in place; told in News, which is about to be the transfer's state. */
		std::optional<FAddedMod> AddCopied(FTransferNews& News);
		/** Tells the picker which packs are read where they lie, lists the mods and deletes what was taken out: slow for a large one. */
		void ListAfterChange();

		IFilePicker& Picker;
		const FFolders Folders;
		const std::string Title;
		const FReportLine Report;

		/** For what follows. */
		mutable std::mutex Access;
		FTransferStatus Current;
		/** A transfer was begun in this run. */
		bool bBegun = false;
		/** One begun in an earlier run has ended, which no page has told (TakeUntoldEnd). */
		bool bUntoldEnd = false;
		std::vector<FModItem> Listed;
		/** The pack the transfer that runs linked instead of unpacking it. */
		std::optional<FAddedMod> Linked;
		/** What the game is to take. */
		std::vector<EAddedContent> Added;
		bool bReload = false;
		/** Listings begun, and the one Listed is from: an earlier one that ends later never replaces it. */
		uint64 Listings = 0;
		uint64 ListedBy = 0;
		/** Last: its work is finished before what is above goes. */
		FWorkers Worker;
	};
}
