#include "Game/GameState.h"
#include "Menu/MenuAchievementsPage.h"
#include "Menu/MenuMain.h"

#include <algorithm>
#include <utility>

namespace Weltall
{
	namespace
	{
		constexpr uint8 CursorEffect = 1;
		constexpr uint8 ConfirmEffect = 2;
		/** A party panel of the Normal Menu, from its place on. */
		constexpr int16 PanelWidth = 0xC8;
		constexpr int16 PanelHeight = 0x34;
		/** The Equip screen's slots, from the names' left to the pointer beside them. */
		constexpr int16 SlotX = 0x10;
		constexpr int16 SlotWidth = 0x90;
		constexpr int16 SlotHeight = 0x10;
		constexpr int32 EquipSlots = 4;
		constexpr int16 CellSize = 0x10;
		constexpr int32 SaveCells = 2 * FMenuFileScreen::CellsPerCard;
		constexpr int32 AnyCell = 2;
		/** A page of settings' rows, and where a row's two keys begin. */
		constexpr FMenuCells OptionCells{0x0C, 0x1E, 0x124, 0x10, 1, FMenuOptionsScreen::Rows};
		constexpr int32 KeysX = 0xC4;
		constexpr int32 SecondKeyX = 0x108;
	}

	FMenuDeeds FMenuMain::MemberDeeds(int32 Count)
	{
		return MenuDeeds({EMenuDeed::Back}) | (Count > 1 ? MenuDeeds({EMenuDeed::Previous, EMenuDeed::Next}) : FMenuDeeds{0});
	}

	FMenuDeeds FMenuMain::ArcDeeds() const
	{
		if (Request.Mode != EMenuMode::Normal)
		{
			return 0;
		}
		return static_cast<FMenuDeeds>(MenuDeeds({EMenuDeed::Back}) | (Services.bArrangesParty && CanArrangeParty() ? MenuDeeds({EMenuDeed::Arrange}) : FMenuDeeds{0}));
	}

	int32 FMenuMain::TakeShownFirst()
	{
		return std::exchange(ShownFirst, std::nullopt).value_or(FirstMember);
	}

	std::optional<int32> FMenuMain::TappedPanel() const
	{
		for (int32 Slot = 0; Slot < static_cast<int32>(PanelPlaces.size()); ++Slot)
		{
			const std::array<int32, 2>& Place = PanelPlaces[static_cast<std::size_t>(Slot)];
			if (Member(Slot) != FGameState::EmptySlot && IsTapped({static_cast<int16>(Place[0]), static_cast<int16>(Place[1]), PanelWidth, PanelHeight}))
			{
				return Slot;
			}
		}
		return std::nullopt;
	}

	void FMenuMain::TapTarget(int32& Target, bool bFixed)
	{
		constexpr FMenuCells Cells{0x10, 0x0E, 0x90, 0x38, 1, 3};
		const std::optional<int32> Slot = TappedCell(Cells);
		if (!Slot || Member(*Slot) == FGameState::EmptySlot || (bFixed && *Slot != Target))
		{
			return;
		}
		Target = *Slot;
		TakeTapFor(EMenuCode::Confirm);
	}

	std::optional<int32> FMenuMain::TappedEquipSlot(int32 Page, bool bGear) const
	{
		if (LayerState != EMenuLayer::Still)
		{
			return std::nullopt;
		}
		std::array<FScreenRect, EquipSlots> Places{};
		for (int32 Slot = 0; Slot < EquipSlots; ++Slot)
		{
			// A gear's second page has only its first and last slots.
			if (Page == 0 || !bGear || Slot == 0 || Slot == EquipSlots - 1)
			{
				Places[static_cast<std::size_t>(Slot)] = {SlotX, static_cast<int16>(Resources.Main().EquipPointerY[static_cast<std::size_t>(Page * EquipSlots + Slot)]),
					SlotWidth, SlotHeight};
			}
		}
		return TappedPlace(Places);
	}

	std::optional<int32> FMenuMain::TappedSaveCell(int32 Mode) const
	{
		if (LayerState != EMenuLayer::Still)
		{
			return std::nullopt;
		}
		std::array<FScreenRect, SaveCells> Places{};
		const FMenuMainTables& Tables = Resources.Main();
		for (int32 Place = 0; Place < SaveCells; ++Place)
		{
			if (Mode == AnyCell ? CardShown(Place / FMenuFileScreen::CellsPerCard) : CellSelectable(Mode, Place))
			{
				const std::size_t Cell = static_cast<std::size_t>(Tables.CursorCells[static_cast<std::size_t>(Place)]);
				Places[static_cast<std::size_t>(Place)] = {static_cast<int16>(Tables.CellX[Cell]), static_cast<int16>(Tables.CellY[Cell]), CellSize, CellSize};
			}
		}
		return TappedPlace(Places);
	}

	void FMenuMain::PickSaveCell(int32 Mode)
	{
		if (const std::optional<int32> Place = TappedSaveCell(Mode))
		{
			PickedCell = Place;
			TakeTapFor(EMenuCode::Confirm);
		}
	}

	void FMenuMain::TakePickedCell()
	{
		if (const std::optional<int32> Cell = std::exchange(PickedCell, std::nullopt))
		{
			Files.Cursor = *Cell;
			AskCode(EMenuCode::Confirm);
		}
	}

	void FMenuMain::TapSaveCell(int32 Mode)
	{
		const std::optional<int32> Place = TappedSaveCell(Mode);
		if (!Place)
		{
			return;
		}
		if (*Place == Files.Cursor)
		{
			TakeTapFor(EMenuCode::Confirm);
			return;
		}
		Files.Cursor = *Place;
		TakeTapFor(EMenuCode::None);
		PlaySound(CursorEffect);
	}

	bool FMenuMain::TapWhileTyping()
	{
		FMenuOptionsState& State = OptionsState;
		FMenuAchievementsPage& Page = *State.AchievementsPage;
		const std::optional<int32> Cell = TappedCell(OptionCells);
		const int32 Row = State.Top + Cell.value_or(0);
		if (bCodeAsked && Code == EMenuCode::Confirm)
		{
			// As Enter does, with the sound the touch made.
			Page.FinishTyping();
		}
		else if (Cell && Row < static_cast<int32>(State.Rows.size()) && Row != State.Row)
		{
			TakeTapFor(EMenuCode::None);
			PlaySound(ConfirmEffect);
			Page.GoOnTo(Row);
		}
		else
		{
			return false;
		}
		State.Row = Page.TypingRow().value_or(Page.TypingEndedOn());
		ShowOptionsPage(false);
		return true;
	}

	bool FMenuMain::TapOption()
	{
		FMenuOptionsState& State = OptionsState;
		const int32 WasTop = State.Top;
		const int32 Count = static_cast<int32>(State.Rows.size());
		const auto IsHeading = [&State](int32 Row) { return State.Rows[static_cast<std::size_t>(Row)].bHeading; };
		if (const int32 Drawn = PulledRows(OptionCells); Drawn != 0)
		{
			// The rows in view follow the chosen one, which is taken along as far as it must be to stay among them.
			const int32 Top = std::clamp(State.Top + Drawn, 0, std::max(Count - FMenuOptionsScreen::Rows, 0));
			int32 Row = std::clamp(State.Row, Top, std::max(std::min(Top + FMenuOptionsScreen::Rows, Count) - 1, Top));
			const int32 Direction = Row > State.Row || Row == Top ? 1 : -1;
			while (Row + Direction >= 0 && Row + Direction < Count && IsHeading(Row))
			{
				Row += Direction;
			}
			if (Row < Count && !IsHeading(Row))
			{
				State.Top = Top;
				State.Row = Row;
			}
			if (State.Top == WasTop)
			{
				Services.Touch->EndPull();
			}
		}
		const bool bDrawn = State.Top != WasTop;
		const std::optional<int32> Cell = TappedCell(OptionCells);
		const int32 Row = State.Top + Cell.value_or(0);
		if (!Cell || Row >= Count || IsHeading(Row))
		{
			return bDrawn;
		}
		// Either of a row's two keys is chosen with its row.
		const int32 X = Tapped->X;
		const bool bKeys = !State.Rows[static_cast<std::size_t>(Row)].Cells.empty() && State.ControlsPage != nullptr && X >= KeysX;
		const int32 Key = X >= SecondKeyX ? 1 : 0;
		const bool bOther = Row != State.Row || (bKeys && Key != State.ControlsPage->Cell());
		if (!bOther && State.Unread > 0)
		{
			TakeTapFor(EMenuCode::None);
			return bDrawn;
		}
		State.Row = Row;
		State.bTapped = !bOther;
		TakeTapFor(!bOther ? EMenuCode::Confirm : bKeys && Key != State.ControlsPage->Cell() ? (Key == 0 ? EMenuCode::Left : EMenuCode::Right) : EMenuCode::None);
		if (bOther)
		{
			PlaySound(CursorEffect);
		}
		return bDrawn;
	}
}
