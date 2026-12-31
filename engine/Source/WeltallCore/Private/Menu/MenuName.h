#pragma once

#include "Menu/MenuModule.h"

#include <array>
#include <vector>

namespace Weltall
{
	/** What the Japanese release's program has otherwise for its wider glyphs: its names' lengths, and where its screen's parts are. */
	struct FMenuNamePlaces
	{
		/** The glyphs a person's name (numbers below 11) and a gear's hold. */
		int32 PeopleLength = 9;
		int32 GearLength = 10;
		/** The grid's window, then its first cell, a cell's and a name's glyph's width, and from one block of columns to the next. */
		int32 WindowX = 0x38;
		int32 WindowY = 0x26;
		int32 WindowWidth = 0xD0;
		int32 WindowHeight = 0x60;
		int32 GridX = 0x44;
		int32 GridY = 0x2E;
		int32 GlyphWidth = 8;
		int32 BlockX = 0x30;
		int32 LastRow = 4;
		/** "End", in the grid's last row. */
		int32 EndX = 0xF4;
		int32 EndY = 0x6E;

		static const FMenuNamePlaces& Japanese()
		{
			static constexpr FMenuNamePlaces Places{6, 8, 8, 6, 0x130, 0x98, 0x14, 0x0E, 12, 0x48, 8, 0x11C, 0x8E};
			return Places;
		}
	};

	/**
	 * Enter Name (mode 3) as its module runs: a name number's name typed on a grid of characters, glyph
	 * by glyph over its old one (the French translation's: the old one edited at a cursor), and written into its name
	 * slots.
	 */
	class FMenuName final : public FMenuModule
	{
	public:
		FMenuName(const FMenuServices& InServices, const FMenuRequest& InRequest);

		TMenuTask<> Run() override;

	private:
		void DrawFrame() override;
		void Init();
		TMenuTask<> EnterName();
		TMenuTask<> Shutdown();
		/** The grid's byte a cell reads (the cursor can reach past the grid into the module's next bytes). */
		uint8& Cell(int32 Row, int32 Column);
		/** The glyphs typed so far as the name's text. */
		void TypeText();
		/** The glyph map's first glyph of a code (its lead byte not looked at). */
		uint16 GlyphOfCode(uint8 Byte) const;
		void WriteNames();

		// The screen (MenuNameScreen.cpp).
		TMenuTask<> BuildScreen();
		TMenuTask<> ShowPrompt(uint8 FirstText);
		TMenuTask<> HidePrompt();
		void BuildGrid();
		void RenderName();
		void PlaceCursor(int32 Column, int32 Row);
		void AddLabels();
		void AddNameScreen();

		// The fingers on a display that shows the menus (MenuNameTouch.cpp). The buttons type as the original has them; what a
		// finger types is always seen: it goes on where the name ends, or between two of its letters where a finger put the mark.
		/** The cursor goes to the letter a finger rests on; a letter one was lifted from is typed; and what the display's own buttons asked for is done, the frame's code with it. */
		void TakeFingers(int32& Column, int32& Row, bool& bGoesOn, bool& bRenders);
		/** The mark a finger put between two letters: a button's Confirm and Cancel type and erase there as a finger does. */
		void TakeButtonsAtMark(int32 Column, int32 Row, bool& bRenders);
		void TypeTouched(const FMenuNameCell& Touched);
		/** The letter before the mark goes, or the one after it where none is before. */
		void EraseTouched();
		/** The mark goes after the first At of the name's letters. */
		void MarkTouched(int32 At);
		/** Whether the name is taken: one of which nothing is seen is not, and the old one comes back. */
		bool TakesTouched();
		/** The name's glyphs as they are seen: up to the first that is no letter. */
		std::vector<uint16> SeenLetters() const;
		/** The name is these from now on, as if typed one after the other, the next letter's place after the first Place of them. */
		void SetLetters(std::span<const uint16> Letters, int32 Place);
		/** The French translation's names have ten places, whoever's they are. */
		int32 MostLetters() const { return Resources.IsFrench() ? static_cast<int32>(Glyphs.size()) : MaxLength; }
		/** Whether a letter typed by a finger goes before the one at the mark, instead of over it. */
		bool IsMarkedBetween() const { return Resources.IsFrench() || Position == TouchedPosition; }
		/** What the frame shows, for a display that shows it in a way of its own. */
		void DescribeEntry();

		FMenuNamePlaces Places;
		/** The grid as this run changes it: a blank cell typed becomes a space. */
		std::vector<uint8> Grid;
		uint8 OutsideCell = 0;
		/** The name as glyphs: the ones typed over blanks, ended by 1Fh; and as the text it makes. */
		std::array<uint16, 10> Glyphs{};
		std::array<uint8, 24> Text{};
		int32 Position = 0;
		int32 MaxLength = 0;
		/** The name as the screen opened. */
		std::array<uint16, 10> OpenedGlyphs{};
		std::array<uint8, 24> OpenedText{};
		/** Where a finger put the mark, or the letters typed since took it; once a button moved it from there, it is the original's again. */
		int32 TouchedPosition = -1;
		uint8 Blink = 0;
		/** The three name slots the name number writes. */
		std::array<uint8, 3> NameSlots{};

		FMenuPrimitive Portrait;
		FMenuPrimitive NameQuad;
		std::vector<FMenuPrimitive> AcceptIcon;
		std::vector<FMenuPrimitive> BackIcon;
		std::vector<FMenuPrimitive> EndMark;
		/** The box around the cell under the cursor (two polylines) and the underline under the insertion place. */
		FMenuPrimitive BoxTop;
		FMenuPrimitive BoxBottom;
		FMenuPrimitive Underline;
		/** The grid's strips: each block's rows of five, typed as one label. */
		std::array<FMenuPrimitive, 36> Strips{};
		std::vector<FMenuPrimitive> GridPointer;
		bool bPointerShown = false;
		bool bScreenShown = false;
		bool bPortraitShown = false;
		bool bControlsShown = false;
		bool bPromptShown = false;
		std::array<FMenuLabel, 3> Prompt{};
		std::array<FMenuLabel, 4> Labels{};
	};
}
