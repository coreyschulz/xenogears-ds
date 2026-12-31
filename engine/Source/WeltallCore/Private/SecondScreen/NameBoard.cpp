#include "SecondScreen/NameBoard.h"

#include "Menu/MenuDrawing.h"
#include "Menu/MenuPrimitive.h"
#include "Menu/MenuResources.h"
#include "SecondScreen/MenuPage.h"
#include "SecondScreen/PanelCanvas.h"
#include "SecondScreen/PanelTouch.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <utility>

namespace Weltall
{
	namespace
	{
		using ECell = FMenuNameCell::EKind;

		/** Beside the menu page's own. */
		enum EZone : int32
		{
			LettersZone = 20,
			NameZone,
		};

		/** With more rows than these the letters would stand no further apart than the menu has them. */
		constexpr int32 MostRows = 5;

		constexpr FPanelRect WholeScreen{0.0f, 0.0f, static_cast<float>(FSecondScreen::Size.Width), static_cast<float>(FSecondScreen::Size.Height)};
		constexpr float ScreenWidth = WholeScreen.Width;

		/** The two windows. Their glows reach the screen's sides, one another, and the page's buttons below. */
		constexpr FPanelRect NameWindow{5.0f, 4.0f, 300.0f, 56.0f};
		constexpr FPanelRect LettersWindow{5.0f, 70.0f, 300.0f, 170.0f};
		constexpr float GlowsMeet = (NameWindow.Bottom() + LettersWindow.Y) * 0.5f;

		/** The letters: twenty to a row, a little more apart after each five. */
		constexpr FPanelRect Letters{LettersWindow.X + 4.0f, LettersWindow.Y + 5.0f, LettersWindow.Width - 8.0f, LettersWindow.Height - 10.0f};
		constexpr float LetterWidth = 14.0f;
		constexpr float BlockGap = 4.0f;
		constexpr float LetterScale = 1.5f;
		/** How far from a letter's middle a finger still means it, and how far outside them all. */
		constexpr float Reach = 15.0f;
		constexpr float Outside = 9.0f;

		/** "End", and the bar for a space. */
		constexpr int32 EndFrame = 0xF0;
		constexpr float EndScale = 1.75f;
		constexpr float EndWidth = 30.0f;
		constexpr float BarHeight = 22.0f;

		/** The cursor: the green box, and the red pointer, whose tip is its origin. */
		constexpr float BoxHeight = 23.0f;
		constexpr FDrawColor BoxGreen{0, 255, 0};
		constexpr int32 PointerFrame = 0x108;
		constexpr float PointerScale = 0.5f;
		constexpr float PointerMostX = ScreenWidth - 18.0f;

		/** The name: each letter in a place of its own, a line under each. */
		constexpr float PortraitMargin = 4.0f;
		constexpr float NameX = 66.0f;
		constexpr float PromptY = 8.0f;
		constexpr float NameY = 23.0f;
		constexpr float NameLineY = 51.0f;
		constexpr float NameStep = 17.0f;
		constexpr float NameScale = 2.0f;
		constexpr FDrawColor PlaceGrey{92, 92, 104};
		/** The mark where the next letter goes, seen half of the time. */
		constexpr FDrawColor MarkGreen{0, 200, 0};
		constexpr double BlinkSeconds = 1.0;

		/** The copy of a letter over a finger. */
		constexpr float CopyWidth = 40.0f;
		constexpr float CopyHeight = 48.0f;
		constexpr float CopyScale = 3.0f;
		constexpr float CopyAbove = 6.0f;
		constexpr float CopyMargin = 4.0f;
		/** A lit window's glow at its line, whose corners would let the letters below shine through. */
		constexpr FDrawColor CopyCorners{140, 16, 8};
		constexpr double LingersFor = 0.1;

		/** A letter is not typed by a menu that was busy for longer (FMenuPage's own). */
		constexpr double WaitsFor = 0.25;

		/** The middle of the menus' screen, which their layer turns about. */
		constexpr float MenuMiddleX = static_cast<float>(MenuScreenSize.Width) * 0.5f;
		constexpr float MenuMiddleY = static_cast<float>(MenuScreenSize.Height) * 0.5f;

		constexpr FMenuPlacement Menus = FMenuPage::Placement;

		FMenuPoint OnMenus(FPanelPoint At)
		{
			return {static_cast<int32>(std::floor(At.X)) - Menus.X, static_cast<int32>(std::floor(At.Y)) - Menus.Y};
		}

		/** A rectangle of the menus' screen where the page shows it. */
		FPanelRect FromMenus(const FScreenRect& Rect)
		{
			return {static_cast<float>(Rect.X + Menus.X), static_cast<float>(Rect.Y + Menus.Y), static_cast<float>(Rect.Width), static_cast<float>(Rect.Height)};
		}

		float RowHeight(const FMenuNameEntry& Entry)
		{
			return Letters.Height / static_cast<float>(std::max(Entry.Rows, 1));
		}

		/** Where the cursor's cells are on the board. */
		FPanelRect PlaceOf(const FMenuNameEntry& Entry, int32 Column, int32 Row)
		{
			const int32 Block = Column / FMenuNameEntry::BlockColumns;
			const float Height = RowHeight(Entry);
			return {Letters.X + static_cast<float>(Column - Block) * LetterWidth + static_cast<float>(Block) * BlockGap,
				Letters.Y + static_cast<float>(std::min(Row, Entry.Rows - 1)) * Height, LetterWidth, Height};
		}

		FPanelRect PlaceOf(const FMenuNameEntry& Entry, const FMenuNameCell& Cell)
		{
			FPanelRect Place = PlaceOf(Entry, Cell.Column, Cell.Row);
			if (Cell.Kind == ECell::End)
			{
				Place = {Letters.Right() - EndWidth, Place.Y, EndWidth, Place.Height};
			}
			return Place;
		}

		/** The bar for a space takes the first block of the last row that has no letter. */
		struct FBar
		{
			FPanelRect Rect;
			/** The cell in its middle, which stands for it; null where no block is free. */
			const FMenuNameCell* Cell = nullptr;
		};

		FBar BarOf(const FMenuNameEntry& Entry)
		{
			constexpr int32 LettersOfBlock = FMenuNameEntry::BlockColumns - 1;
			std::array<int32, 8> Empty{};
			std::array<const FMenuNameCell*, 8> Middles{};
			for (const FMenuNameCell& Cell : Entry.Cells)
			{
				const std::size_t Block = static_cast<std::size_t>(Cell.Column / FMenuNameEntry::BlockColumns);
				if (Cell.Row != Entry.Rows - 1 || Cell.Kind != ECell::Space || Block >= Empty.size())
				{
					continue;
				}
				++Empty[Block];
				if (Cell.Column % FMenuNameEntry::BlockColumns == LettersOfBlock / 2)
				{
					Middles[Block] = &Cell;
				}
			}
			const auto Free = std::ranges::find(Empty, LettersOfBlock);
			if (Free == Empty.end())
			{
				return {};
			}
			const FMenuNameCell* const Middle = Middles[static_cast<std::size_t>(Free - Empty.begin())];
			const FPanelRect First = PlaceOf(Entry, Middle->Column - LettersOfBlock / 2, Middle->Row);
			return {{First.X, First.MiddleY() - BarHeight * 0.5f, LetterWidth * static_cast<float>(LettersOfBlock), BarHeight}, Middle};
		}

		/** The sign for a space, as keyboards have it: a low bracket lying on its back. */
		void DrawSpace(FPanelCanvas& Canvas, float MiddleX, float MiddleY)
		{
			constexpr float Width = 22.0f;
			constexpr float Height = 5.0f;
			constexpr float Thick = 1.5f;
			const float Left = MiddleX - Width * 0.5f;
			const float Top = MiddleY - 1.0f;
			Canvas.Fill({Left, Top + Height - Thick, Width, Thick}, PanelColour::Line);
			Canvas.Fill({Left, Top, Thick, Height}, PanelColour::Line);
			Canvas.Fill({Left + Width - Thick, Top, Thick, Height}, PanelColour::Line);
		}

		void DrawLetter(FPanelCanvas& Canvas, FMesCode Code, float MiddleX, float MiddleY, float Scale)
		{
			Canvas.Glyphs(MiddleX, std::floor(MiddleY - FPanelCanvas::TextHeight * Scale * 0.5f + 0.5f), std::span(&Code, 1), PanelInk::Plain, EPanelAlign::Middle, Scale);
		}
	}

	bool FNameBoard::SetsOut(const FMenuNameEntry& Entry)
	{
		return Entry.Rows <= MostRows;
	}

	void FNameBoard::Forget()
	{
		*this = {};
	}

	const FMenuNameCell* FNameBoard::CellOn(const FMenuNameEntry& Entry, FPanelPoint At)
	{
		if (!SetsOut(Entry))
		{
			return Entry.CellAt(OnMenus(At));
		}
		if (!Letters.Inset(-Outside).Contains(At.X, At.Y))
		{
			return nullptr;
		}
		const int32 Row = std::clamp(static_cast<int32>((At.Y - Letters.Y) / RowHeight(Entry)), 0, Entry.Rows - 1);
		const FBar Bar = BarOf(Entry);
		if (Bar.Cell != nullptr && Row == Bar.Cell->Row && At.X >= Bar.Rect.X && At.X < Bar.Rect.Right())
		{
			return Bar.Cell;
		}
		const FMenuNameCell* Nearest = nullptr;
		float Least = Reach;
		for (const FMenuNameCell& Cell : Entry.Cells)
		{
			if (Cell.Row != Row || Cell.Kind == ECell::Space)
			{
				continue;
			}
			const FPanelRect Place = PlaceOf(Entry, Cell);
			const float Away = std::max(std::abs(At.X - Place.MiddleX()) - (Place.Width - LetterWidth) * 0.5f, 0.0f);
			if (Away < Least)
			{
				Least = Away;
				Nearest = &Cell;
			}
		}
		return Nearest;
	}

	void FNameBoard::Lift(FMenuPoint At)
	{
		Lifted.push_back(At);
		Waited = 0.0;
	}

	void FNameBoard::Mark(const FMenuNameEntry& Entry, FPanelPoint At)
	{
		const std::optional<int32> Before = SetsOut(Entry)
			? std::clamp(static_cast<int32>(std::floor((At.X - NameX) / NameStep + 0.5f)), 0, static_cast<int32>(Entry.Name.size()))
			: Entry.PlaceAt(OnMenus(At));
		if (Before && Before != Marked && static_cast<std::size_t>(*Before) < Entry.Edges.size())
		{
			Marked = Before;
			Lift({Entry.Edges[static_cast<std::size_t>(*Before)], Entry.Line.Y + Entry.Line.Height / 2});
		}
	}

	bool FNameBoard::Take(const FPanelGesture& Gesture, const FMenuNameEntry& Entry)
	{
		if (Gesture.Zone != LettersZone && Gesture.Zone != NameZone)
		{
			return false;
		}
		const FPanelPoint At{Gesture.X, Gesture.Y};
		if (!Entry.bTyping)
		{
			return true;
		}
		if (Gesture.Zone == NameZone)
		{
			Mark(Entry, At);
		}
		else if (Gesture.Kind != FPanelGesture::EKind::Pulled)
		{
			// Lifted, wherever it went down and whatever it was drawn over.
			if (const FMenuNameCell* const Cell = CellOn(Entry, At))
			{
				Lift(Cell->Middle);
				Copied = static_cast<std::size_t>(Cell - Entry.Cells.data());
				Lingers = LingersFor;
			}
		}
		return true;
	}

	std::optional<FMenuPoint> FNameBoard::Update(const FMenuNameEntry& Entry, const FPanelTouch& Touch, double DeltaSeconds)
	{
		Waited += DeltaSeconds;
		if (Waited > WaitsFor)
		{
			Lifted.clear();
		}
		MarkStands = Entry.Place == std::exchange(MarkPlace, Entry.Place) && Entry.bTyping ? MarkStands + DeltaSeconds : 0.0;
		if (const std::vector<FPanelPoint> OnName = Touch.On(NameZone); !OnName.empty())
		{
			Mark(Entry, OnName.front());
		}
		else
		{
			Marked.reset();
		}
		const std::vector<FPanelPoint> OnLetters = Touch.On(LettersZone);
		const FMenuNameCell* const Cell = OnLetters.empty() ? nullptr : CellOn(Entry, OnLetters.front());
		bRests = Cell != nullptr;
		if (bRests)
		{
			Copied = static_cast<std::size_t>(Cell - Entry.Cells.data());
			Lingers = 0.0;
			return Cell->Middle;
		}
		Lingers = std::max(Lingers - DeltaSeconds, 0.0);
		if (Lingers == 0.0)
		{
			Copied.reset();
		}
		return std::nullopt;
	}

	std::optional<FMenuPoint> FNameBoard::TakeLifted()
	{
		if (Lifted.empty())
		{
			return std::nullopt;
		}
		const FMenuPoint First = Lifted.front();
		Lifted.erase(Lifted.begin());
		return First;
	}

	void FNameBoard::DrawName(const FMenuNameEntry& Entry, FPanelCanvas& Canvas) const
	{
		Canvas.Window(NameWindow);
		Canvas.Portrait(Entry.Owner, NameWindow.X + PortraitMargin, NameWindow.Y + PortraitMargin);
		if (const FMenuResources* const Menu = Canvas.Art().Menus())
		{
			Canvas.Codes(NameX, PromptY, Menu->Text().String(Entry.Prompt));
		}
		const auto PlaceX = [](int32 Place) { return NameX + static_cast<float>(Place) * NameStep; };
		for (int32 Place = 0; Place < Entry.Most; ++Place)
		{
			Canvas.Fill({PlaceX(Place) + 1.0f, NameLineY, NameStep - 2.0f, 1.0f}, PlaceGrey);
		}
		for (std::size_t At = 0; At < Entry.Name.size(); ++At)
		{
			DrawLetter(Canvas, Entry.Name[At], PlaceX(static_cast<int32>(At)) + NameStep * 0.5f, NameY + FPanelCanvas::TextHeight * NameScale * 0.5f, NameScale);
		}
		if (!Entry.bTyping || std::fmod(MarkStands, BlinkSeconds) >= BlinkSeconds * 0.5)
		{
			return;
		}
		if (Entry.bBetween && static_cast<std::size_t>(Entry.Place) < Entry.Name.size())
		{
			Canvas.Fill({PlaceX(Entry.Place) - 1.0f, NameY, 2.0f, NameLineY - NameY + 1.0f}, MarkGreen);
		}
		else if (Entry.Place < Entry.Most)
		{
			Canvas.Fill({PlaceX(Entry.Place) + 1.0f, NameLineY - 0.5f, NameStep - 2.0f, 2.0f}, MarkGreen);
		}
	}

	void FNameBoard::DrawLetters(const FMenuNameEntry& Entry, FPanelCanvas& Canvas) const
	{
		const FMenuNameCell* const Under = bRests && Copied && *Copied < Entry.Cells.size() ? &Entry.Cells[*Copied] : nullptr;
		const FBar Bar = BarOf(Entry);
		if (Bar.Cell != nullptr)
		{
			Canvas.Window(Bar.Rect, Under == Bar.Cell ? EPanelWindow::Lit : EPanelWindow::Slim);
			DrawSpace(Canvas, Bar.Rect.MiddleX(), Bar.Rect.MiddleY());
		}
		for (const FMenuNameCell& Cell : Entry.Cells)
		{
			const FPanelRect Place = PlaceOf(Entry, Cell);
			if (Cell.Kind == ECell::Letter)
			{
				DrawLetter(Canvas, Cell.Code, Place.MiddleX(), Place.MiddleY(), LetterScale);
			}
			else if (Cell.Kind == ECell::End)
			{
				Canvas.PictureAbout(EPanelSheet::Menu, EndFrame, Place.MiddleX(), Place.MiddleY(), {.Scale = EndScale});
			}
		}
		// The menu's cursor: under a finger at once, and without the pointer, which would only lie under the finger and the copy.
		const auto On = std::ranges::find_if(Entry.Cells, [&Entry](const FMenuNameCell& Cell) { return Cell.Column == Entry.Column && Cell.Row == Entry.Row; });
		const FPanelRect Place = Under != nullptr ? PlaceOf(Entry, *Under)
			: On != Entry.Cells.end()             ? PlaceOf(Entry, *On)
												  : PlaceOf(Entry, Entry.Column, Entry.Row);
		const FPanelRect Box{Place.X, Place.MiddleY() - BoxHeight * 0.5f, Place.Width, BoxHeight};
		// On any of the bar's cells it is about the bar, along which only the pointer goes.
		const bool bOnBar = Bar.Cell != nullptr && Bar.Rect.Contains(Box.MiddleX(), Box.MiddleY());
		Canvas.Outline(bOnBar ? Bar.Rect.Inset(-1.0f) : Box, 1.0f, BoxGreen);
		if (!Copied)
		{
			Canvas.PictureFrom(EPanelSheet::Menu, PointerFrame, std::min(Box.Right() - 2.0f, PointerMostX), Box.Y + 3.0f, {.Scale = PointerScale});
		}
	}

	void FNameBoard::DrawCopy(const FMenuNameEntry& Entry, const FMenuNameCell& Cell, FPanelCanvas& Canvas) const
	{
		const int16 Side = static_cast<int16>(Entry.RowHeight);
		const FPanelRect Place = SetsOut(Entry)
			? PlaceOf(Entry, Cell)
			: FromMenus({static_cast<int16>(Cell.Middle.X - Side / 2), static_cast<int16>(Cell.Middle.Y - Side / 2), Side, Side});
		constexpr float MostX = ScreenWidth - CopyMargin - CopyWidth;
		FPanelRect Rect{std::clamp(Place.MiddleX() - CopyWidth * 0.5f, CopyMargin, MostX), Place.Y - CopyAbove - CopyHeight, CopyWidth, CopyHeight};
		if (Rect.Y < CopyMargin)
		{
			// No room above: it stands beside the finger, on the side that has more.
			const float Beside = Place.MiddleX() < ScreenWidth * 0.5f ? CopyWidth : -2.0f * CopyWidth;
			Rect = {std::clamp(Place.MiddleX() + Beside, CopyMargin, MostX), CopyMargin, CopyWidth, CopyHeight};
		}
		Canvas.Fill(Rect, CopyCorners);
		Canvas.Window(Rect, EPanelWindow::Lit);
		if (Cell.Kind == ECell::Letter)
		{
			DrawLetter(Canvas, Cell.Code, Rect.MiddleX(), Rect.MiddleY(), CopyScale);
		}
		else if (Cell.Kind == ECell::End)
		{
			Canvas.PictureAbout(EPanelSheet::Menu, EndFrame, Rect.MiddleX(), Rect.MiddleY(), {.Scale = 2.0f});
		}
		else
		{
			DrawSpace(Canvas, Rect.MiddleX(), Rect.MiddleY());
		}
	}

	void FNameBoard::Draw(const FMenuFrame& Frame, FPanelCanvas& Canvas, FPanelTouch& Touch) const
	{
		if (!Frame.Name)
		{
			return;
		}
		const FMenuNameEntry& Entry = *Frame.Name;
		const bool bSetsOut = SetsOut(Entry);
		if (bSetsOut && Entry.bShown)
		{
			// Where the two windows' glows meet, each has its half.
			const FPanelCanvas::FClip Upper(Canvas, Entry.Grown > 0.0f ? FPanelRect{0.0f, 0.0f, ScreenWidth, GlowsMeet} : WholeScreen);
			const std::size_t First = Canvas.Drawn();
			DrawName(Entry, Canvas);
			if (Frame.Layer != MenuFlatTransform)
			{
				// It comes and goes on the menus' layer.
				Canvas.Move(First, [&Frame](FPanelPoint At) {
					const auto [X, Y] = ProjectMenuPoint(Frame.Layer, At.X - static_cast<float>(Menus.X) - MenuMiddleX, At.Y - static_cast<float>(Menus.Y) - MenuMiddleY, 0.0f);
					return FPanelPoint{X + static_cast<float>(Menus.X), Y + static_cast<float>(Menus.Y)};
				});
			}
		}
		if (bSetsOut && Entry.Grown > 0.0f)
		{
			const FPanelCanvas::FClip Lower(Canvas, {0.0f, GlowsMeet, ScreenWidth, WholeScreen.Height - GlowsMeet});
			// From its middle, as the menu's own window grows, and up and down first.
			const float Width = std::max(LettersWindow.Width * Entry.Grown, 16.0f);
			const float Height = std::clamp(LettersWindow.Height * Entry.Grown * 2.0f, 16.0f, LettersWindow.Height);
			Canvas.Window({LettersWindow.MiddleX() - Width * 0.5f, LettersWindow.MiddleY() - Height * 0.5f, Width, Height});
		}
		if (!Entry.bTyping)
		{
			return;
		}
		if (bSetsOut)
		{
			DrawLetters(Entry, Canvas);
		}
		// The bar is wider than a finger, and lights up beside it.
		if (Copied && *Copied < Entry.Cells.size() && !(bSetsOut && Entry.Cells[*Copied].Kind == ECell::Space))
		{
			DrawCopy(Entry, Entry.Cells[*Copied], Canvas);
		}
		Touch.Zone(LettersZone, bSetsOut ? FPanelRect{0.0f, GlowsMeet, ScreenWidth, LettersWindow.Bottom() + 2.0f - GlowsMeet} : FromMenus(Entry.Letters), EPanelZone::Keys);
		Touch.Zone(NameZone, bSetsOut ? FPanelRect{0.0f, 0.0f, ScreenWidth, GlowsMeet} : FromMenus(Entry.Line), EPanelZone::Pulled);
	}
}
