#include "Menu/MenuModule.h"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <utility>

namespace Weltall
{
	namespace
	{
		constexpr uint8 CursorEffect = 1;
		/** How far beside an orb and its label a finger may lie, in pixels. */
		constexpr int32 Reach = 7;
		/** How much further it may go from the command it is on: one that trembles between two stays on the first, and one that rolls as it lifts. */
		constexpr int32 Clings = 3;
		/** What a question's answers are touched by, over and under the middle of their row: its words above are only read. */
		constexpr int32 AnswerAbove = 13;
		constexpr int32 AnswerBelow = 18;
		/** How long a window that opened takes no tap, in frames. */
		constexpr int32 HeldFrames = 20;

		/** The code of the button that does it. */
		EMenuCode CodeOf(EMenuDeed Deed)
		{
			switch (Deed)
			{
			case EMenuDeed::Back:
			case EMenuDeed::Erase:
				return EMenuCode::Cancel;
			case EMenuDeed::Accept:
				return EMenuCode::Confirm;
			case EMenuDeed::Previous:
				return EMenuCode::L1;
			case EMenuDeed::Next:
				return EMenuCode::R1;
			case EMenuDeed::Sort:
			case EMenuDeed::Look:
			case EMenuDeed::Choose:
			case EMenuDeed::Swap:
				return EMenuCode::Triangle;
			case EMenuDeed::StoryOrder:
			case EMenuDeed::Clear:
				return EMenuCode::Square;
			case EMenuDeed::Turn:
			case EMenuDeed::Arrange:
			case EMenuDeed::More:
				return EMenuCode::Right;
			case EMenuDeed::Less:
				return EMenuCode::Left;
			case EMenuDeed::Done:
				return EMenuCode::Start;
			case EMenuDeed::Count:
				break;
			}
			return EMenuCode::None;
		}

		/**
		 * Where the commands an arc shows are touched: each orb and the words beside it. The words are found by their rows,
		 * for the shops' tables name the first command's words with the last one's orb.
		 */
		std::vector<FScreenRect> PlacesOf(const FMenuArc& Arc)
		{
			std::vector<FScreenRect> Places;
			for (const FMenuPrimitive& Orb : Arc.Orbs)
			{
				const int16 Top = Orb.Corners[0].Y;
				const int16 Bottom = Orb.Corners[3].Y;
				int16 Left = Orb.Corners[0].X;
				int16 Right = Orb.Corners[3].X;
				for (const FMenuPrimitive& Word : Arc.Labels)
				{
					const int32 Middle = (Word.Corners[0].Y + Word.Corners[3].Y) / 2;
					if (Middle >= Top && Middle < Bottom)
					{
						Left = std::min(Left, Word.Corners[0].X);
						Right = std::max(Right, Word.Corners[3].X);
					}
				}
				Places.push_back({Left, Top, static_cast<int16>(Right - Left), static_cast<int16>(Bottom - Top)});
			}
			return Places;
		}

		/** The place At lies on, or close by; an empty one is passed over. The one a finger is on already, Held, lets go of it a little later. */
		std::optional<int32> PlaceAt(std::span<const FScreenRect> Places, FMenuPoint At, std::optional<int32> Held = std::nullopt)
		{
			std::optional<int32> Nearest;
			int32 Least = std::numeric_limits<int32>::max();
			for (int32 Index = 0; Index < static_cast<int32>(Places.size()); ++Index)
			{
				const FScreenRect& Place = Places[static_cast<std::size_t>(Index)];
				if (Place.Width <= 0)
				{
					continue;
				}
				const int32 Longer = Held == Index ? Clings : 0;
				const int32 Beside = std::max({Place.X - At.X, At.X - (Place.X + Place.Width - 1), Place.Y - At.Y, At.Y - (Place.Y + Place.Height - 1), Longer}) - Longer;
				// Two orbs' places may overlap: the one whose middle row is nearer is meant.
				const int32 FromMiddle = std::abs(At.Y * 2 - (Place.Y * 2 + Place.Height)) - Longer * 4;
				const int32 Away = Beside * 1024 + FromMiddle;
				if (Beside <= Reach && Away < Least)
				{
					Least = Away;
					Nearest = Index;
				}
			}
			return Nearest;
		}
	}

	void FMenuModule::ReadTouch()
	{
		if (Services.Touch == nullptr)
		{
			return;
		}
		if (Pulled)
		{
			// No list took it: there is none where the finger went.
			Services.Touch->EndPull();
		}
		Tapped = Services.Touch->TakeTap();
		Pulled = Services.Touch->TakePull();
		LetGo = Services.Touch->TakeLetGo();
		Rests = Services.Touch->Finger();
		if (TapsHeld > 0)
		{
			--TapsHeld;
			Tapped.reset();
		}
		// Only what the frame the player saw had a button for.
		if (const std::optional<EMenuDeed> Deed = Services.Touch->TakeDeed(); Deed && (Drawn.Deeds & MenuDeeds({*Deed})) != 0)
		{
			AskCode(CodeOf(*Deed));
		}
	}

	bool FMenuModule::TakeAskedCode(std::span<const FMenuInputTest> Tests)
	{
		if (Asked == EMenuCode::None)
		{
			return false;
		}
		Code = std::exchange(Asked, EMenuCode::None);
		const auto Test = std::ranges::find(Tests, Code, &FMenuInputTest::Code);
		if (Test != Tests.end() && Test->Sound != 0)
		{
			PlaySound(Test->Sound);
		}
		return true;
	}

	bool FMenuModule::IsTapped(const FScreenRect& Rect) const
	{
		return Tapped && Tapped->X >= Rect.X && Tapped->X < Rect.X + Rect.Width && Tapped->Y >= Rect.Y && Tapped->Y < Rect.Y + Rect.Height;
	}

	void FMenuModule::TakeTapFor(EMenuCode Next)
	{
		Tapped.reset();
		Code = EMenuCode::None;
		if (Next != EMenuCode::None)
		{
			AskCode(Next);
		}
	}

	std::optional<int32> FMenuModule::TappedCell(const FMenuCells& Cells)
	{
		// The rows fly in and out with their layer.
		if (LayerState != EMenuLayer::Still || !IsTapped({static_cast<int16>(Cells.X), static_cast<int16>(Cells.Y),
				static_cast<int16>(Cells.Width * Cells.Columns), static_cast<int16>(Cells.Height * Cells.Rows)}))
		{
			return std::nullopt;
		}
		return (Tapped->Y - Cells.Y) / Cells.Height * Cells.Columns + (Tapped->X - Cells.X) / Cells.Width;
	}

	std::optional<int32> FMenuModule::TappedPlace(std::span<const FScreenRect> Places) const
	{
		return Tapped ? PlaceAt(Places, *Tapped) : std::nullopt;
	}

	bool FMenuModule::TapCommand(const FMenuArc& Shown, int32& Chosen, std::optional<int32> Twice)
	{
		const std::optional<FMenuPoint> Lifted = Tapped ? Tapped : LetGo;
		const std::optional<FMenuPoint> Finger = Lifted ? Lifted : Rests;
		if (!Lifted && Code != EMenuCode::None)
		{
			// The controller's word goes for what is chosen now, and what it chooses stays.
			if (ArcFinger)
			{
				ArcFinger->Before.reset();
			}
			return false;
		}
		if (!Finger && !ArcFinger)
		{
			return false;
		}
		if (!ArcFinger)
		{
			ArcFinger = FArcFinger{std::nullopt, Chosen};
		}
		const bool bShown = Flags[&Shown == &Arc ? MenuFlag::Commands : MenuFlag::SubCommands] != 0;
		const std::optional<int32> Was = std::exchange(ArcFinger->On, Finger && bShown ? PlaceAt(PlacesOf(Shown), *Finger, ArcFinger->On) : std::nullopt);
		const std::optional<int32> On = ArcFinger->On;
		const int32 ChosenBefore = Chosen;
		if (On != Was)
		{
			Chosen = On ? *On : ArcFinger->Before.value_or(Chosen);
		}
		// One the controller has left meanwhile is not lit any more.
		const bool bConfirms = Lifted && On == Chosen && (On != Twice || On == ArcFinger->Before);
		if (On && Chosen != ChosenBefore && !bConfirms)
		{
			PlaySound(CursorEffect);
		}
		if (Lifted && On)
		{
			TakeTapFor(bConfirms ? EMenuCode::Confirm : EMenuCode::None);
		}
		if (Lifted || !Finger)
		{
			ArcFinger.reset();
		}
		return On || Was;
	}

	bool FMenuModule::TapRow(const FMenuCells& Cells, int32 Count, int32& Chosen, EMenuCode Again)
	{
		const std::optional<int32> Cell = TappedCell(Cells);
		if (!Cell || *Cell >= Count)
		{
			return false;
		}
		if (*Cell == Chosen)
		{
			TakeTapFor(Again);
			return false;
		}
		Chosen = *Cell;
		TakeTapFor(EMenuCode::None);
		PlaySound(CursorEffect);
		return true;
	}

	int32 FMenuModule::PulledRows(const FMenuCells& Cells)
	{
		if (!Pulled || LayerState != EMenuLayer::Still)
		{
			return 0;
		}
		const FMenuPoint& From = Pulled->From;
		if (From.X < Cells.X || From.X >= Cells.X + Cells.Width * Cells.Columns || From.Y < Cells.Y || From.Y >= Cells.Y + Cells.Height * Cells.Rows)
		{
			return 0;
		}
		if (From.X != PulledFrom.X || From.Y != PulledFrom.Y)
		{
			// Another finger, or the same one put down again.
			PulledFrom = From;
			PulledRest = 0;
		}
		// Drawn up, the later rows come: what is less than a row waits for the rest of it.
		PulledRest -= Pulled->ByY;
		Pulled.reset();
		const int32 Rows = PulledRest / Cells.Height;
		PulledRest -= Rows * Cells.Height;
		return Rows;
	}

	bool FMenuModule::PullList(const FMenuCells& Cells, int32 LastTop, int32& Top, int32& Chosen)
	{
		const int32 Was = Top;
		const int32 Rows = PulledRows(Cells);
		Top = std::clamp(Top + Rows, 0, std::max(LastTop, 0));
		if (Top == Was)
		{
			if (Rows != 0)
			{
				Services.Touch->EndPull();
			}
			return false;
		}
		const int32 Row = std::clamp(Chosen / Cells.Columns - (Top - Was), 0, Cells.Rows - 1);
		Chosen = Row * Cells.Columns + Chosen % Cells.Columns;
		return true;
	}

	std::optional<bool> FMenuModule::TappedLeftAnswer(const FScreenRect& Window, int32 Row) const
	{
		if (!IsTapped({Window.X, static_cast<int16>(Row - AnswerAbove), Window.Width, AnswerAbove + AnswerBelow}))
		{
			return std::nullopt;
		}
		return Tapped->X < Window.X + Window.Width / 2;
	}

	void FMenuModule::TapAnswer(const FScreenRect& Window, int32 Row)
	{
		if (const std::optional<bool> bLeft = TappedLeftAnswer(Window, Row))
		{
			// The answer's pointer shows for a frame before it is taken.
			TakeTapFor(EMenuCode::Confirm);
			Code = *bLeft ? EMenuCode::Left : EMenuCode::Right;
		}
	}

	void FMenuModule::TapNotice()
	{
		if (Tapped)
		{
			TakeTapFor(EMenuCode::Confirm);
		}
	}

	void FMenuModule::HoldTaps()
	{
		TapsHeld = HeldFrames;
	}
}
