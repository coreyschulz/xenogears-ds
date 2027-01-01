#pragma once

#include "Foundation/Types.h"

#include <string>
#include <vector>

namespace Weltall
{
	/** How the folder the player keeps their saves in step with stands. */
	enum class ESaveFolderState : uint8
	{
		/** None is chosen. */
		None,
		Syncing,
		Synced,
		/** The folder is not to be had: moved, on a card that is out, or no longer allowed. */
		Unreachable,
		/** Something could not be written, there or here. */
		Unwritable,
		/** A save in the folder is damaged, and was left alone. */
		Damaged,
	};

	/** A save that was changed both here and in the folder since the two were last the same: neither is touched until the player chooses. */
	struct FSaveConflict
	{
		int32 Slot = 0;
		/** The play time of each, in vertical blanks. */
		uint32 HerePlayTime = 0;
		uint32 FolderPlayTime = 0;
	};

	struct FSaveFolderStatus
	{
		ESaveFolderState State = ESaveFolderState::None;
		/** The folder as the player knows it, in UTF-8; empty while none is chosen. */
		std::string Folder;
		/** The device's picker is open for it. */
		bool bChoosing = false;
		std::vector<FSaveConflict> Conflicts;
		/** Changes whenever anything above does. */
		uint64 Revision = 0;
	};

	/**
	 * A folder of the player's that their saves are kept in step with, where the game's own is out of reach of other programs
	 * (Android): one that a program of theirs shares with their other devices, say.
	 */
	class IMenuSaveFolder
	{
	public:
		virtual ~IMenuSaveFolder() = default;
		virtual FSaveFolderStatus Status() const = 0;
		/** Opens the device's picker; false while it is open. */
		virtual bool Choose() = 0;
		/** Has both sides looked through again; false while no folder is chosen. */
		virtual bool Sync() = 0;
		/** The folder is left as it is from now on, and the saves here too; false while none is chosen. */
		virtual bool Stop() = 0;
		/** Of a conflict, the folder's save or the one here takes the other's place; false where there is none in Slot any more. */
		virtual bool Resolve(int32 Slot, bool bKeepFolders) = 0;
	};
}
