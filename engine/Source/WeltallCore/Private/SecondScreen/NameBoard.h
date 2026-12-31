#pragma once

#include "Foundation/Types.h"
#include "Menu/MenuNameEntry.h"
#include "Menu/MenuTouch.h"
#include "SecondScreen/PanelGeometry.h"

#include <optional>
#include <vector>

namespace Weltall
{
	class FPanelCanvas;
	class FPanelTouch;
	struct FMenuFrame;
	struct FPanelGesture;

	/**
	 * Enter Name on the second screen: the name above, and the letters below it, in the order the menu has them, but as far
	 * apart as the screen lets them stand. A finger is wider than a letter all the same: it takes the menu's cursor along,
	 * a large copy of the letter it is on stands clear above it, and as it lifts that letter is typed. A finger on the name
	 * puts the mark between two of its letters.
	 *
	 * The Japanese release's letters fill the menus' own screen, and are left as they are on it: there only the copy is drawn.
	 */
	class FNameBoard
	{
	public:
		/** Whether the board draws the whole screen, in place of the menus' own picture. */
		static bool SetsOut(const FMenuNameEntry& Entry);

		/** No finger did anything. */
		void Forget();
		/** What a finger did on one of the board's zones; false for a zone of the page's. */
		bool Take(const FPanelGesture& Gesture, const FMenuNameEntry& Entry);
		/** A display frame's time passes. Returns the place on the menus' screen of the letter a finger rests on. */
		std::optional<FMenuPoint> Update(const FMenuNameEntry& Entry, const FPanelTouch& Touch, double DeltaSeconds);
		/** Where on the menus' screen the next of the fingers would have been lifted, in their order; dropped where the menu does not ask for a while. */
		std::optional<FMenuPoint> TakeLifted();
		bool HasLifted() const { return !Lifted.empty(); }

		/** Draws the screen, or the copy over the menus' picture of it, and says where the board's zones are. */
		void Draw(const FMenuFrame& Frame, FPanelCanvas& Canvas, FPanelTouch& Touch) const;

	private:
		static const FMenuNameCell* CellOn(const FMenuNameEntry& Entry, FPanelPoint At);
		void Lift(FMenuPoint At);
		/** The mark goes where a finger on the name is. */
		void Mark(const FMenuNameEntry& Entry, FPanelPoint At);
		void DrawName(const FMenuNameEntry& Entry, FPanelCanvas& Canvas) const;
		void DrawLetters(const FMenuNameEntry& Entry, FPanelCanvas& Canvas) const;
		void DrawCopy(const FMenuNameEntry& Entry, const FMenuNameCell& Cell, FPanelCanvas& Canvas) const;

		std::vector<FMenuPoint> Lifted;
		/** How long they have waited for the menu. */
		double Waited = 0.0;
		/** The cell whose copy is seen, by its place among FMenuNameEntry::Cells: a finger rests on it, or typed it just now. */
		std::optional<std::size_t> Copied;
		bool bRests = false;
		double Lingers = 0.0;
		/** Where the finger that rests on the name last had the mark. */
		std::optional<int32> Marked;
		/** Where the name's mark is, and for how long: it blinks from the moment it comes to a place, to be seen there at once. */
		int32 MarkPlace = 0;
		double MarkStands = 0.0;
	};
}
