#include "SecondScreen/MenuPage.h"

#include "Game/GameRun.h"
#include "Menu/MenuGameMenus.h"
#include "Menu/OptionsText.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>
#include <vector>

namespace Weltall
{
	namespace
	{
		enum EZone : int32
		{
			MenuZone,
			EdgeZone = 10,
		};

		constexpr float Width = static_cast<float>(FSecondScreen::Size.Width);
		constexpr float Height = static_cast<float>(FSecondScreen::Size.Height);
		/** The rows free above and below the menu. */
		constexpr float Margin = static_cast<float>(FMenuPage::Placement.Y);
		constexpr FPanelRect MenuArea{0.0f, Margin, Width, Height - 2.0f * Margin};

		constexpr float ButtonHeight = 21.0f;
		constexpr float SideWidth = 62.0f;
		constexpr float MiddleWidth = 86.0f;
		constexpr float Below = Height - ButtonHeight - 1.0f;

		/** The edges' places: what turns to others above, on the side it turns to; going back below on the left and on on the right, the rest between. */
		constexpr std::array<FPanelRect, 6> EdgePlaces = {{
			{2.0f, 1.0f, SideWidth, ButtonHeight},
			{Width - SideWidth - 2.0f, 1.0f, SideWidth, ButtonHeight},
			{2.0f, Below, SideWidth, ButtonHeight},
			{Width - SideWidth - 2.0f, Below, SideWidth, ButtonHeight},
			{SideWidth + 5.0f, Below, MiddleWidth, ButtonHeight},
			{Width - SideWidth - MiddleWidth - 5.0f, Below, MiddleWidth, ButtonHeight},
		}};

		std::size_t PlaceOf(EMenuDeed Deed)
		{
			switch (Deed)
			{
			case EMenuDeed::Previous:
				return 0;
			case EMenuDeed::Next:
				return 1;
			case EMenuDeed::Back:
			case EMenuDeed::Erase:
				return 2;
			case EMenuDeed::Accept:
			case EMenuDeed::Done:
				return 3;
			case EMenuDeed::Turn:
			case EMenuDeed::Sort:
			case EMenuDeed::Arrange:
			case EMenuDeed::StoryOrder:
			case EMenuDeed::Clear:
			case EMenuDeed::Less:
				return 4;
			case EMenuDeed::Look:
			case EMenuDeed::Choose:
			case EMenuDeed::Swap:
			case EMenuDeed::More:
			case EMenuDeed::Count:
				break;
			}
			return 5;
		}

		std::string_view WordOf(EMenuDeed Deed)
		{
			namespace Text = OptionsText::SecondScreen;
			switch (Deed)
			{
			case EMenuDeed::Back:
				return Text::Back;
			case EMenuDeed::Accept:
				return Text::Accept;
			case EMenuDeed::Sort:
				return Text::Sort;
			case EMenuDeed::Arrange:
				return Text::Arrange;
			case EMenuDeed::StoryOrder:
				return Text::StoryOrder;
			case EMenuDeed::Look:
				return Text::Look;
			case EMenuDeed::Choose:
				return OptionsText::Controls::Menu.Label;
			case EMenuDeed::Clear:
				return Text::Clear;
			case EMenuDeed::Swap:
				return Text::Swap;
			case EMenuDeed::Erase:
				return Text::Erase;
			case EMenuDeed::Done:
				return Text::Done;
			case EMenuDeed::Less:
				return "-";
			case EMenuDeed::More:
				return "+";
			case EMenuDeed::Previous:
			case EMenuDeed::Next:
			case EMenuDeed::Turn:
			case EMenuDeed::Count:
				break;
			}
			return {};
		}

		/** A button the menu keeps stays through the change from screen to screen, but not while the menu is busy for longer than one takes. */
		constexpr double StaysFor = 1.0;
		constexpr double ComesIn = 0.1;
		constexpr double GoesIn = 0.15;
		/** A picture on a button without a use for now, as its word is drawn. */
		constexpr float DimmedLight = static_cast<float>(PanelInk::Faint.R) / static_cast<float>(PanelInk::Plain.R);
		/** A screen is put away once nothing has stood on it for longer than this: between two questions there is a frame without either. */
		constexpr double EmptyFor = 0.05;

		/** What a finger asked for is not taken by a menu that was busy for longer. */
		constexpr double WaitsFor = 0.25;

		/** A button that counts goes on while a finger rests on it, as the menus' own buttons do, and one that erases while there is something left. */
		constexpr double RepeatsAfter = 0.4;
		constexpr double RepeatsEvery = 1.0 / 15.0;

		/** How fast a list must be let go of to roll on, how soon it slows, and when it stands, in pixels a second. */
		constexpr float RollsFrom = 90.0f;
		constexpr float FastestRoll = 1400.0f;
		constexpr float RollSeconds = 0.35f;
		constexpr float StandsBelow = 24.0f;

		/** Whether nothing stands on the menu's screen but the grey it lays over the picture behind it. */
		bool IsEmpty(const FMenuFrame& Frame)
		{
			return std::ranges::all_of(Frame.Primitives, [](const FMenuPrimitive& Primitive) { return Primitive.IsDrawMode() || Primitive.Part == EMenuPart::Backdrop; });
		}

		FMenuPoint MenuPoint(float X, float Y)
		{
			return {static_cast<int32>(std::floor(X)) - FMenuPage::Placement.X, static_cast<int32>(std::floor(Y)) - FMenuPage::Placement.Y};
		}

		/** Enter Name's letters, while it is the menu open. */
		const FMenuNameEntry* NameEntryOf(const FGameRun& Game)
		{
			const FMenuProgram* const Menu = Game.Menus().Running();
			return Menu != nullptr && Menu->Snapshot().Name ? &*Menu->Snapshot().Name : nullptr;
		}

		/** An arrow head in Rect's middle, to the left or the right. */
		void DrawArrow(FPanelCanvas& Canvas, const FPanelRect& Rect, bool bLeft, FDrawColor Colour)
		{
			const float Tip = Rect.MiddleX() + (bLeft ? -5.0f : 5.0f);
			const float Back = Rect.MiddleX() + (bLeft ? 4.0f : -4.0f);
			Canvas.Triangle({{{Tip, Rect.MiddleY()}, {Back, Rect.MiddleY() - 6.0f}, {Back, Rect.MiddleY() + 6.0f}}}, Colour);
		}

		/** What a button that turns to others shows: the arrow, and beside it the player's button that does the same. */
		void DrawTurn(FPanelCanvas& Canvas, const FPanelRect& Rect, bool bPrevious)
		{
			constexpr float Arrow = 9.0f;
			constexpr float Gap = 4.0f;
			const EPadButton Button = bPrevious ? EPadButton::L1 : EPadButton::R1;
			const float Picture = Canvas.FaceButtonWidth(Button);
			const float Aside = Picture > 0.0f ? std::floor((Gap + Picture) * 0.5f) : 0.0f;
			DrawArrow(Canvas, Rect.Moved(bPrevious ? -Aside : Aside, 0.0f), bPrevious, PanelColour::Line);
			const float Middle = std::floor(Rect.MiddleY());
			Canvas.FaceButton(bPrevious ? Rect.MiddleX() - Aside + Arrow * 0.5f + Gap : Rect.MiddleX() + Aside - Arrow * 0.5f - Gap - Picture, Middle, Button);
		}
	}

	void FMenuPage::Forget()
	{
		Tap.reset();
		LetGo.reset();
		Deed.reset();
		DropPull();
		Waited = 0.0;
	}

	void FMenuPage::DropPull()
	{
		PullFrom.reset();
		PulledX = PulledY = Rolling = 0.0f;
	}

	void FMenuPage::Open(FGameRun&)
	{
		Forget();
		Edges = {};
		Resting.reset();
		Empty = 0.0;
		PictureLight = 1.0;
		Board.Forget();
		bBoard = false;
	}

	void FMenuPage::Take(const FPanelGesture& Gesture, FGameRun& Game, FPanelHands&)
	{
		// Where the board is drawn, the menu's own places are not seen.
		if (const FMenuNameEntry* const Name = NameEntryOf(Game); Name != nullptr && (Board.Take(Gesture, *Name) || (bBoard && Gesture.Zone == MenuZone)))
		{
			return;
		}
		if (Gesture.Zone != MenuZone)
		{
			const std::size_t Edge = static_cast<std::size_t>(Gesture.Zone - EdgeZone);
			if (Gesture.Kind == FPanelGesture::EKind::Tapped && Edge < Edges.size())
			{
				DropPull();
				// The finger that counted on is only lifted now.
				if (!std::exchange(Edges[Edge].bRepeated, false) && Edges[Edge].bOffered)
				{
					Deed = Edges[Edge].Deed;
					Waited = 0.0;
				}
			}
			return;
		}
		switch (Gesture.Kind)
		{
		case FPanelGesture::EKind::Tapped:
			// A list that rolls is stopped by a finger, which means nothing under it.
			if (Rolling == 0.0f)
			{
				Tap = MenuPoint(Gesture.X, Gesture.Y);
				Waited = 0.0;
			}
			DropPull();
			break;
		case FPanelGesture::EKind::Pulled:
			if (!PullFrom || Rolling != 0.0f)
			{
				DropPull();
				PullFrom = MenuPoint(Gesture.X - Gesture.ByX, Gesture.Y - Gesture.ByY);
			}
			PulledX += Gesture.ByX;
			PulledY += Gesture.ByY;
			break;
		case FPanelGesture::EKind::LetGo:
			LetGo = MenuPoint(Gesture.X, Gesture.Y);
			Waited = 0.0;
			// One that does not roll on is over with the update that follows, which finds no finger there.
			Rolling = std::abs(Gesture.ByY) > RollsFrom ? std::clamp(Gesture.ByY, -FastestRoll, FastestRoll) : 0.0f;
			break;
		}
	}

	void FMenuPage::Update(FGameRun& Game, FPanelHands&, const FPanelTouch& Touch, double DeltaSeconds)
	{
		Waited += DeltaSeconds;
		if (Waited > WaitsFor)
		{
			Tap.reset();
			LetGo.reset();
			Deed.reset();
		}
		const FMenuNameEntry* const Name = NameEntryOf(Game);
		if (Name != nullptr)
		{
			Resting = Board.Update(*Name, Touch, DeltaSeconds);
		}
		else
		{
			const std::vector<FPanelPoint> Fingers = Touch.On(MenuZone);
			Resting = Fingers.empty() ? std::nullopt : std::optional(MenuPoint(Fingers.front().X, Fingers.front().Y));
		}
		if (Rolling != 0.0f)
		{
			const float Seconds = static_cast<float>(DeltaSeconds);
			PulledY += Rolling * Seconds;
			Rolling *= std::exp(-Seconds / RollSeconds);
			if (std::abs(Rolling) < StandsBelow)
			{
				DropPull();
			}
		}
		else if (!Touch.IsHeld(MenuZone))
		{
			// Let go of, or taken by the system.
			DropPull();
		}
		const FMenuProgram* const Menu = Game.Menus().Running();
		if (Menu == nullptr)
		{
			// The menu is over: the page goes with its buttons as they stand.
			for (FEdge& Edge : Edges)
			{
				Edge.bOffered = false;
			}
			return;
		}
		const FMenuFrame& Frame = Menu->Snapshot();
		// Its screen put away, a menu only finishes its work: the buttons leave with the screen instead of staying for the next one.
		Empty = IsEmpty(Frame) ? Empty + DeltaSeconds : 0.0;
		const bool bPutAway = Empty > EmptyFor;
		PictureLight = bPutAway ? std::max(PictureLight - DeltaSeconds / GoesIn, 0.0) : 1.0;
		const FMenuDeeds Offered = bPutAway ? FMenuDeeds{0} : Frame.Deeds;
		const FMenuDeeds Kept = bPutAway ? FMenuDeeds{0} : Frame.DeedsKept;
		for (FEdge& Edge : Edges)
		{
			Edge.bOffered = false;
			Edge.Since += DeltaSeconds;
		}
		for (uint32 Index = 0; Index < static_cast<uint32>(EMenuDeed::Count); ++Index)
		{
			const EMenuDeed Said = static_cast<EMenuDeed>(Index);
			FEdge& Edge = Edges[PlaceOf(Said)];
			if ((Offered & MenuDeeds({Said})) != 0)
			{
				Edge.Deed = Said;
				Edge.bOffered = true;
				Edge.Since = 0.0;
			}
			else if (Offered != 0 && (Kept & MenuDeeds({Said})) != 0 && Edge.Deed.value_or(Said) == Said)
			{
				// Dimmed from the start, its place is known when it is wanted.
				Edge.Deed = Said;
				Edge.Since = 0.0;
			}
		}
		for (std::size_t Index = 0; Index < Edges.size(); ++Index)
		{
			FEdge& Edge = Edges[Index];
			const bool bErases = Edge.Deed == EMenuDeed::Erase && Name != nullptr && !Name->Name.empty();
			const bool bCounts = Edge.bOffered && (Edge.Deed == EMenuDeed::Less || Edge.Deed == EMenuDeed::More || bErases);
			if (!Touch.IsHeld(EdgeZone + static_cast<int32>(Index)))
			{
				// Lifted, which was told before this (Take), or slid off.
				Edge.Held = 0.0;
				Edge.bRepeated = false;
			}
			else if (bCounts)
			{
				Edge.Held += DeltaSeconds;
				if (Edge.Held > RepeatsAfter)
				{
					Edge.Held -= RepeatsEvery;
					Edge.bRepeated = true;
					Deed = Edge.Deed;
					Waited = 0.0;
				}
			}
			const bool bKept = Edge.Deed && (Kept & MenuDeeds({*Edge.Deed})) != 0;
			if (Offered != 0)
			{
				Edge.bDimmed = bKept && !Edge.bOffered;
			}
			const bool bStays = bKept && (Offered != 0 || Edge.Since < StaysFor);
			Edge.Light = std::clamp(Edge.Light + (bStays ? DeltaSeconds / ComesIn : -DeltaSeconds / GoesIn), 0.0, 1.0);
			if (Edge.Light <= 0.0)
			{
				Edge.Deed.reset();
			}
		}
	}

	void FMenuPage::Draw(const FGameRun& Game, FPanelCanvas& Canvas, FPanelTouch& Touch)
	{
		if (Game.Menus().Running() != nullptr)
		{
			const FMenuNameEntry* const Name = NameEntryOf(Game);
			bBoard = Name != nullptr && FNameBoard::SetsOut(*Name);
		}
		if (bBoard)
		{
			// No picture of the menu's comes between.
			DrawOver(Game, Canvas, Touch);
		}
	}

	void FMenuPage::DrawOver(const FGameRun& Game, FPanelCanvas& Canvas, FPanelTouch& Touch)
	{
		if (!bBoard)
		{
			Touch.Zone(MenuZone, MenuArea, EPanelZone::Pulled);
		}
		for (std::size_t Index = 0; Index < Edges.size(); ++Index)
		{
			const FEdge& Edge = Edges[Index];
			if (!Edge.Deed)
			{
				continue;
			}
			const int32 Zone = EdgeZone + static_cast<int32>(Index);
			// It slides in from the edge it is on, and out again.
			const float Away = static_cast<float>(1.0 - Edge.Light) * (ButtonHeight + 2.0f);
			const FPanelRect Rect = EdgePlaces[Index].Moved(0.0f, EdgePlaces[Index].Y < Margin ? -Away : Away);
			const bool bHeld = Edge.bOffered && Touch.IsHeld(Zone);
			Canvas.Button(Rect, WordOf(*Edge.Deed), bHeld, !Edge.bDimmed);
			const std::size_t Before = Canvas.Drawn();
			if (*Edge.Deed == EMenuDeed::Previous || *Edge.Deed == EMenuDeed::Next)
			{
				DrawTurn(Canvas, Rect, *Edge.Deed == EMenuDeed::Previous);
			}
			else if (*Edge.Deed == EMenuDeed::Turn)
			{
				DrawArrow(Canvas, Rect.Moved(-10.0f, 0.0f), true, PanelColour::Line);
				DrawArrow(Canvas, Rect.Moved(10.0f, 0.0f), false, PanelColour::Line);
			}
			if (Edge.bDimmed)
			{
				Canvas.Dim(DimmedLight, Before);
			}
			if (Edge.bOffered)
			{
				Touch.Zone(Zone, EdgePlaces[Index]);
			}
		}
		if (const FMenuProgram* const Menu = Game.Menus().Running())
		{
			Board.Draw(Menu->Snapshot(), Canvas, Touch);
		}
	}

	std::optional<FMenuPoint> FMenuPage::TakeTap()
	{
		if (const std::optional<FMenuPoint> Lifted = Board.TakeLifted())
		{
			return Lifted;
		}
		return std::exchange(Tap, std::nullopt);
	}

	std::optional<FMenuPull> FMenuPage::TakePull()
	{
		const int32 ByX = static_cast<int32>(PulledX);
		const int32 ByY = static_cast<int32>(PulledY);
		if (!PullFrom || (ByX == 0 && ByY == 0))
		{
			return std::nullopt;
		}
		PulledX -= static_cast<float>(ByX);
		PulledY -= static_cast<float>(ByY);
		return FMenuPull{*PullFrom, ByX, ByY};
	}

	std::optional<EMenuDeed> FMenuPage::TakeDeed()
	{
		// The letters typed before it come first.
		return Board.HasLifted() ? std::nullopt : std::exchange(Deed, std::nullopt);
	}

	std::optional<FMenuPoint> FMenuPage::TakeLetGo()
	{
		return std::exchange(LetGo, std::nullopt);
	}

	void FMenuPage::EndPull()
	{
		if (Rolling != 0.0f)
		{
			DropPull();
		}
	}
}
