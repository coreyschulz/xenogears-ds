#pragma once

#include "Foundation/Types.h"
#include "Game/OriginalSave.h"
#include "Menu/MenuDeviceFiles.h"
#include "Menu/MenuDiscFolder.h"
#include "Menu/MenuFileBrowser.h"
#include "Menu/MenuSaveFolder.h"
#include "Menu/MenuSettingsPages.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace Weltall
{
	class FMenuResources;
	class FSaveStore;

	/** The options screen's pages for the player's saves: the page itself, a folder's files, a file's saves to import. */
	enum class ESavesPage : uint8
	{
		Saves,
		Browse,
		Import,
	};

	/**
	 * The saves' way in and out: a memory card image or a save's file picked by browsing the computer's
	 * folders, its saves copied into one of the player's eight cards at their own numbers (a second Confirm
	 * before any replaces a save there); and a card written as a memory card image for an emulator or a console.
	 * Each row as the options screen shows it; what an action did is told in the help of its row until the
	 * cursor moves.
	 *
	 * Where the device's files are reached only through its file picker, the file to import is picked there and the
	 * card image saved where the player chooses, and the device's rows follow: disc images added, every save backed up
	 * to one file and restored from one (a second Confirm first), and the log saved. A transfer's progress, then its
	 * end, is told on its row while the page is open; the end of one from an earlier run of the program as it is next shown.
	 *
	 * On a computer with a folder dialog the page also chooses the disc folder, the game's second place for disc images. A
	 * device may have both: its discs are read from the folder chosen, where they lie, and the rows that copy them in are left out.
	 *
	 * It may also keep the saves in step with a folder of the player's (MenuSaveFolder.h): the folder is chosen here, synced at
	 * once or given up, and where a save was changed on both sides the player says here which one stays, one save at a time.
	 */
	class FMenuSavePages
	{
	public:
		/**
		 * Browsing starts in the folder last imported from, else in the user's home. Files: the device's file picker, none
		 * where the game browses the computer's folders itself. DiscFolder: the folder dialog, none for no Disc folder row.
		 * SaveFolder: the folder the saves are kept in step with, none for no rows of it. All must outlive the pages.
		 */
		WELTALLCORE_API FMenuSavePages(FSaveStore& InSaves, const FMenuResources& InResources, IMenuDeviceFiles* InFiles = nullptr,
			IMenuDiscFolder* InDiscFolder = nullptr, IMenuSaveFolder* InSaveFolder = nullptr);

		ESavesPage Page() const { return Shown; }
		/** Counts the pages and folders shown: a new one shows its rows from the top. */
		uint32 View() const { return Views; }
		WELTALLCORE_API std::string Title() const;
		WELTALLCORE_API std::vector<FSettingsRow> Rows() const;

		/** Left (-1) or Right (+1) on a row: false where nothing changed. */
		WELTALLCORE_API bool Step(int32 Row, int32 Direction);
		/** Confirm on a row: false where it does nothing. The page shown may change. */
		WELTALLCORE_API bool Activate(int32 Row);
		/** Which of these do something on a row, for a display that has buttons for them. */
		WELTALLCORE_API FMenuDeeds Deeds(int32 Row) const;
		/** Whether a row waits for its second Confirm. */
		bool IsAsking() const { return bRestoreAsked || bReplaceAsked || bConflictAsked; }
		/** Cancel: the page before; false on the first. */
		WELTALLCORE_API bool Back();
		/** The cursor left its row: what the last action told is gone, and a replacement asked about is not done. */
		WELTALLCORE_API void CursorMoved();
		/**
		 * Follows the device's transfer and the disc folder's dialog: true when the rows changed, the page shown too where
		 * a file to import came in.
		 */
		WELTALLCORE_API bool Refresh();
		/** The row a transfer's end is told on that no page told before (TakeUntoldEnd), once, for the cursor to be put there. */
		WELTALLCORE_API std::optional<int32> TakeLateRow();

	private:
		void Browse();
		/** The saves of File, picked from Row, offered to import; false, told on Row, where it has none. */
		bool Pick(const std::filesystem::path& File, int32 Row);
		void Import();
		bool Export();
		bool StartTransfer(EDeviceTransfer Kind, const std::filesystem::path& File = {});
		/** A running transfer's progress, or the end of the one the page followed, on its row. */
		void TellTransfer(std::vector<FSettingsRow>& Rows) const;
		/** How many of the file's saves would replace one in the card. */
		int32 Replaced(int32 Store) const;
		/** The numbers of the card's saves the file's would replace, as many as a help line holds. */
		std::string ReplacedNumbers(int32 Store) const;
		bool HoldsSave(int32 Store, const FOriginalSave& Save) const;
		void Tell(int32 Row, std::array<std::string, 3> Lines);
		/** Which rows the Saves page has here, in order, and one of them. */
		std::vector<int32> SavesRows() const;
		FSettingsRow SavesRowOf(int32 Kind) const;
		/** Where a transfer's row is among them; none for the Modding page's. */
		std::optional<int32> RowOfTransfer(EDeviceTransfer Kind) const;
		FSettingsRow DiscFolderRow() const;
		/** One of the rows of the folder the saves are kept in step with. */
		FSettingsRow SaveFolderRowOf(int32 Kind) const;
		/** The folder's name as a row's value, and its whole path as the help. */
		static void ShowFolder(FSettingsRow& Row, const std::string& Folder);

		FSaveStore& Saves;
		const FMenuResources& Resources;
		IMenuDeviceFiles* Files = nullptr;
		IMenuDiscFolder* DiscFolder = nullptr;
		/** The disc folder and its dialog's state as the rows last showed them. */
		std::string ShownDiscFolder;
		bool bShownChoosing = false;
		IMenuSaveFolder* SaveFolder = nullptr;
		/** How it stood as the rows last showed it, and of its first conflict which save is to stay, and that a second Confirm is awaited. */
		FSaveFolderStatus ShownSaveFolder;
		bool bKeepFolders = false;
		bool bConflictAsked = false;
		/** The transfer the page started or saw run, whose end it tells; the status's revision last followed. */
		std::optional<EDeviceTransfer> Followed;
		uint64 SeenRevision = 0;
		std::optional<int32> LateRow;
		bool bRestoreAsked = false;
		ESavesPage Shown = ESavesPage::Saves;
		uint32 Views = 0;
		int32 ExportStore = 0;
		std::optional<FFileBrowser> Browser;
		std::vector<FOriginalSave> Picked;
		int32 IntoStore = 0;
		bool bReplaceAsked = false;
		int32 ToldRow = -1;
		std::array<std::string, 3> Told;
	};
}
