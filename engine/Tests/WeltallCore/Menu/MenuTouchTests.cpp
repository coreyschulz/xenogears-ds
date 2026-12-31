#include "Field/FieldRequests.h"
#include "Foundation/LittleEndian.h"
#include "Game/FieldProgram.h"
#include "Game/GameProgram.h"
#include "Game/GameSession.h"
#include "Game/SaveStore.h"
#include "Game/SaveWrite.h"
#include "Game/WorldMapProgram.h"
#include "Graphics/Vram.h"
#include "Media/PsxExecutable.h"
#include "Menu/MenuGameMenus.h"
#include "Menu/MenuPlay.h"
#include "Menu/MenuTouch.h"
#include "Support/GameDiscs.h"
#include "Support/GameLoopSession.h"
#include "Support/MenuFingers.h"
#include "Support/MenuFrameDigest.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

using namespace Weltall;

// The menus touched on a display of their own: what a finger on them does is what the buttons would have done, a screen
// asked for from outside is opened at once, and the picture they lie beside is not kept waiting.
namespace
{
	constexpr uint8 Fei = 0;
	constexpr uint8 Citan = 2;
	constexpr uint8 None = 0xFF;
	constexpr uint8 Aquasol = 1;
	/** The arc's commands, counted from the bottom. */
	constexpr int32 FileCommand = 1;
	constexpr int32 GearCommand = 2;
	constexpr int32 AbilitiesCommand = 3;
	constexpr int32 ItemsCommand = 4;
	/** A shop of items to use, and a forest to walk in, where a new game's player has the menu. */
	constexpr uint8 ItemShop = 8;
	constexpr uint16 ForestMap = 15;

	/** The menus' sounds, as they are played. */
	class FHeardEffects final : public IMenuSound
	{
	public:
		void PlaySystemEffect(uint8 Effect) override { Played.push_back(Effect); }
		void PlayEffect(uint8 Effect) override { Played.push_back(Effect); }
		void Pause() override {}
		void Resume() override {}
		int32 OutputMode() const override { return 1; }
		void SetOutputMode(int32) override {}

		std::vector<uint8> Played;
	};

	/** A new game's menu under a finger, at the title with a way to close the game. */
	struct FTouchedMenu
	{
		FTouchedMenu(const FIso9660& Disc, const FMenuRequest& Request)
		{
			const auto Executable = ReadBootExecutable(Disc);
			REQUIRE(Executable);
			auto Made = FMenuPlay::NewGame(Disc.Image(), *Executable, 1, Request, &Effects, nullptr, nullptr, [this] { ++Quits; }, true, nullptr, &Fingers);
			REQUIRE(Made);
			Play = std::move(*Made);
			Game().SetParty({Fei, Citan, None});
		}

		FGameState& Game() { return Play->Game(); }

		/** Frames with nothing held; whether the menu goes on. */
		bool Wait(int32 Frames)
		{
			for (int32 Frame = 0; Frame < Frames; ++Frame)
			{
				const TResult<bool> Drawn = Play->Frame({});
				if (!Drawn)
				{
					FAIL(Drawn.Error().Message);
				}
				if (!*Drawn)
				{
					return false;
				}
			}
			return true;
		}
		/** The screen's changes of place and size are over well before. */
		static constexpr int32 Settled = 60;
		bool Tap(int32 X, int32 Y, int32 Frames = Settled)
		{
			Fingers.Tap = FMenuPoint{X, Y};
			return Wait(Frames);
		}
		bool Do(EMenuDeed Deed, int32 Frames = Settled)
		{
			Fingers.Deed = Deed;
			return Wait(Frames);
		}
		bool Offers(EMenuDeed Deed) const { return (Play->Menu().Snapshot().Deeds & MenuDeeds({Deed})) != 0; }
		/** Whether its button stands there, if only dimmed. */
		bool Keeps(EMenuDeed Deed) const { return (Play->Menu().Snapshot().DeedsKept & MenuDeeds({Deed})) != 0; }

		/** A finger that rests there, moved there if it rested before; and one that was drawn there and is lifted. */
		bool Rest(FMenuPoint At, int32 Frames)
		{
			Fingers.Rests = At;
			return Wait(Frames);
		}
		bool LetGo(FMenuPoint At, int32 Frames = Settled)
		{
			Fingers.Rests.reset();
			Fingers.LetGo = At;
			return Wait(Frames);
		}
		/** One of the controller's buttons for a frame, and Frames after it. */
		bool Press(EPadButton Button, int32 Frames)
		{
			REQUIRE(Play->Frame({FPadState::Bit(Button)}));
			return Wait(Frames);
		}
		/** All that the menu draws. */
		std::vector<uint8> Picture() const { return Testing::CanonicalMenuPackets(Play->Menu().Snapshot()); }

		Testing::FMenuFingers Fingers;
		FHeardEffects Effects;
		int32 Quits = 0;
		std::unique_ptr<FMenuPlay> Play;
	};

	/** The middle of an entry of the Items list, two beside each other. */
	constexpr FMenuPoint ItemCell(int32 Entry)
	{
		return {24 + Entry % 2 * 136 + 60, 14 + Entry / 2 * 16 + 8};
	}

	/** The arc's Items orb and those around it, and the first member's place in the window that asks whom an item is for. */
	constexpr FMenuPoint ItemsOrb{66, 129};
	constexpr FMenuPoint StatusOrb{24, 100};
	constexpr FMenuPoint EquipOrb{39, 114};
	/** Nothing is touched there on a screen with an arc. */
	constexpr FMenuPoint Nowhere{250, 185};
	constexpr FMenuPoint FeiAsTarget{70, 42};

	void Hurt(FGameState& Game, uint16 Hp)
	{
		Game.SetCharacterPoints(Fei, FGameState::ECharacterPoints::Hp, Hp);
	}
	uint16 HpOf(const FGameState& Game)
	{
		return Game.CharacterPoints(Fei, FGameState::ECharacterPoints::Hp);
	}
}

TEST_CASE("An orb, an item and a member touched one after the other use the item on the member", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTouchedMenu Menu(*Disc, {EMenuMode::Normal, 0, false});
	Menu.Game().InventoryItems(0)[0] = Aquasol;
	Menu.Game().InventoryCounts(0)[0] = 3;
	Hurt(Menu.Game(), 5);
	REQUIRE(Menu.Wait(90));
	CHECK(Menu.Offers(EMenuDeed::Back));
	CHECK_FALSE(Menu.Offers(EMenuDeed::Sort));

	REQUIRE(Menu.Tap(ItemsOrb.X, ItemsOrb.Y));
	CHECK(Menu.Offers(EMenuDeed::Sort));
	// The cursor stands on the first item: touched, it asks for whom.
	REQUIRE(Menu.Tap(ItemCell(0).X, ItemCell(0).Y));
	CHECK_FALSE(Menu.Offers(EMenuDeed::Sort));
	CHECK(HpOf(Menu.Game()) == 5);
	REQUIRE(Menu.Tap(FeiAsTarget.X, FeiAsTarget.Y));
	CHECK(HpOf(Menu.Game()) > 5);
	CHECK(Menu.Game().InventoryCounts(0)[0] == 2);

	// Back to the list, to the arc, and out.
	REQUIRE(Menu.Do(EMenuDeed::Back));
	CHECK(Menu.Offers(EMenuDeed::Sort));
	REQUIRE(Menu.Do(EMenuDeed::Back));
	CHECK(Menu.Offers(EMenuDeed::Arrange));
	CHECK_FALSE(Menu.Do(EMenuDeed::Back));
}

TEST_CASE("A list drawn up under the finger shows its later rows", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTouchedMenu Menu(*Disc, {EMenuMode::Normal, 0, false});
	// An item in every slot, the one to use alone in the fifth: the third row's first.
	for (std::size_t Slot = 0; Slot < 40; ++Slot)
	{
		Menu.Game().InventoryItems(0)[Slot] = static_cast<uint8>(Slot == 4 ? Aquasol : 60 + Slot);
		Menu.Game().InventoryCounts(0)[Slot] = 3;
	}
	Hurt(Menu.Game(), 5);
	REQUIRE(Menu.Wait(90));
	REQUIRE(Menu.Tap(ItemsOrb.X, ItemsOrb.Y));
	// Two rows and a little, in two pulls of one finger: the little is kept for the next.
	Menu.Fingers.Pull = FMenuPull{ItemCell(8), 0, -20};
	REQUIRE(Menu.Wait(4));
	Menu.Fingers.Pull = FMenuPull{ItemCell(8), 0, -14};
	REQUIRE(Menu.Wait(4));
	CHECK(Menu.Fingers.PullsEnded == 0);
	REQUIRE(Menu.Tap(ItemCell(0).X, ItemCell(0).Y));
	if (Menu.Offers(EMenuDeed::Sort))
	{
		REQUIRE(Menu.Tap(ItemCell(0).X, ItemCell(0).Y));
	}
	REQUIRE(Menu.Tap(FeiAsTarget.X, FeiAsTarget.Y));
	CHECK(HpOf(Menu.Game()) > 5);
	CHECK(Menu.Game().InventoryCounts(0)[4] == 2);
}

TEST_CASE("A shop's goods are put in the cart, counted and paid for by touch", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTouchedMenu Menu(*Disc, {EMenuMode::Shop, ItemShop, false});
	Menu.Game().SetGold(1000);
	REQUIRE(Menu.Wait(90));
	constexpr FMenuPoint BuyOrb{84, 165};
	constexpr FMenuPoint FirstGoods{100, 56};
	REQUIRE(Menu.Tap(BuyOrb.X, BuyOrb.Y));
	REQUIRE(Menu.Offers(EMenuDeed::More));
	// The first goods' row, chosen as the list opens: one, two, three, and one fewer.
	REQUIRE(Menu.Tap(FirstGoods.X, FirstGoods.Y, 8));
	REQUIRE(Menu.Do(EMenuDeed::More, 8));
	REQUIRE(Menu.Do(EMenuDeed::More, 8));
	REQUIRE(Menu.Do(EMenuDeed::Less, 8));
	REQUIRE(Menu.Do(EMenuDeed::Accept));
	CHECK(Menu.Game().Gold() == 1000);
	// "Is that okay?": No is the answer's right half and Yes its left.
	constexpr FMenuPoint No{230, 118};
	constexpr FMenuPoint Yes{105, 118};
	SECTION("Yes")
	{
		REQUIRE(Menu.Tap(Yes.X, Yes.Y));
		CHECK(Menu.Game().Gold() == 1000 - 2 * 20);
		CHECK(Menu.Game().InventoryItems(0)[0] == Aquasol);
		CHECK(Menu.Game().InventoryCounts(0)[0] == 2);
	}
	SECTION("No")
	{
		REQUIRE(Menu.Tap(No.X, No.Y));
		CHECK(Menu.Game().Gold() == 1000);
	}
	SECTION("Beside the answers")
	{
		// Beside the window, and on the question's own words, which are read.
		REQUIRE(Menu.Tap(10, 200));
		REQUIRE(Menu.Tap(94, 87));
		CHECK(Menu.Game().Gold() == 1000);
		REQUIRE(Menu.Tap(Yes.X, Yes.Y));
		CHECK(Menu.Game().Gold() == 1000 - 2 * 20);
	}
}

TEST_CASE("The buttons a question or a message has no use for go as its window opens", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// Frame by frame from here until Button is offered alone: what stays meanwhile, after what the screen before it had, is that button.
	const auto OnlyKeeps = [](FTouchedMenu& Menu, EMenuDeed Button)
	{
		const FMenuDeeds Alone = MenuDeeds({Button});
		int32 Opening = 0;
		for (int32 Frame = 0; Frame < FTouchedMenu::Settled; ++Frame)
		{
			REQUIRE(Menu.Wait(1));
			const FMenuFrame& Drawn = Menu.Play->Menu().Snapshot();
			if (Drawn.Deeds == Alone)
			{
				return Opening;
			}
			if (Drawn.Deeds == 0)
			{
				++Opening;
				CHECK(Drawn.DeedsKept == Alone);
			}
		}
		FAIL("neither came");
		return Opening;
	};
	SECTION("A shop's")
	{
		FTouchedMenu Menu(*Disc, {EMenuMode::Shop, ItemShop, false});
		Menu.Game().SetGold(1000);
		REQUIRE(Menu.Wait(90));
		REQUIRE(Menu.Tap(84, 165));
		REQUIRE(Menu.Do(EMenuDeed::More, 8));
		Menu.Fingers.Deed = EMenuDeed::Accept;
		CHECK(OnlyKeeps(Menu, EMenuDeed::Back) > 5);
	}
	SECTION("The files', which has none to copy")
	{
		FMenuRequest Request{EMenuMode::Normal, 0, false};
		Request.Wish = FMenuWish{FileCommand, std::nullopt};
		FTouchedMenu Menu(*Disc, Request);
		REQUIRE(Menu.Wait(90));
		REQUIRE(Menu.Offers(EMenuDeed::Next));
		Menu.Fingers.Tap = FMenuPoint{37, 183};
		CHECK(OnlyKeeps(Menu, EMenuDeed::Accept) > 5);
	}
}

TEST_CASE("A question that opens under the finger is not answered by the tap that follows at once", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr FMenuPoint BuyOrb{84, 165};
	constexpr FMenuPoint FirstGoods{100, 56};
	constexpr FMenuPoint Yes{105, 118};
	const auto IsPaidAfter = [&Disc](int32 Frames)
	{
		FTouchedMenu Menu(*Disc, {EMenuMode::Shop, ItemShop, false});
		Menu.Game().SetGold(1000);
		REQUIRE(Menu.Wait(90));
		REQUIRE(Menu.Tap(BuyOrb.X, BuyOrb.Y));
		REQUIRE(Menu.Tap(FirstGoods.X, FirstGoods.Y, 8));
		REQUIRE(Menu.Do(EMenuDeed::Accept, Frames));
		REQUIRE(Menu.Tap(Yes.X, Yes.Y));
		return Menu.Game().Gold() < 1000;
	};
	// A quarter of a second is a double tap, a whole one an answer.
	CHECK_FALSE(IsPaidAfter(2));
	CHECK_FALSE(IsPaidAfter(15));
	CHECK(IsPaidAfter(60));
}

TEST_CASE("The item tapped twice at once asks for whom, and is not used unseen", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTouchedMenu Menu(*Disc, {EMenuMode::Normal, 0, false});
	Menu.Game().InventoryItems(0)[0] = Aquasol;
	Menu.Game().InventoryCounts(0)[0] = 3;
	Hurt(Menu.Game(), 5);
	REQUIRE(Menu.Wait(90));
	REQUIRE(Menu.Tap(ItemsOrb.X, ItemsOrb.Y));
	// Fei's place in the window that opens lies over the first item.
	REQUIRE(Menu.Tap(FeiAsTarget.X, 24, 12));
	REQUIRE(Menu.Tap(FeiAsTarget.X, 24));
	CHECK(HpOf(Menu.Game()) == 5);
	CHECK(Menu.Game().InventoryCounts(0)[0] == 3);
	CHECK_FALSE(Menu.Offers(EMenuDeed::Sort));
	REQUIRE(Menu.Tap(FeiAsTarget.X, FeiAsTarget.Y));
	CHECK(HpOf(Menu.Game()) > 5);
}

TEST_CASE("OK tapped twice at once asks for whom, and uses nothing unseen", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTouchedMenu Menu(*Disc, {EMenuMode::Normal, 0, false});
	Menu.Game().InventoryItems(0)[0] = Aquasol;
	Menu.Game().InventoryCounts(0)[0] = 3;
	Hurt(Menu.Game(), 5);
	REQUIRE(Menu.Wait(90));
	REQUIRE(Menu.Tap(ItemsOrb.X, ItemsOrb.Y));
	// The first takes the item, the second asks for whom.
	REQUIRE(Menu.Do(EMenuDeed::Accept));
	SECTION("By touch it stands dimmed while the window is new")
	{
		const int32 Frames = GENERATE(3, 8, 14);
		CAPTURE(Frames);
		REQUIRE(Menu.Do(EMenuDeed::Accept, Frames));
		CHECK_FALSE(Menu.Offers(EMenuDeed::Sort));
		CHECK_FALSE(Menu.Offers(EMenuDeed::Accept));
		CHECK(Menu.Keeps(EMenuDeed::Accept));
		CHECK(Menu.Offers(EMenuDeed::Back));
		REQUIRE(Menu.Do(EMenuDeed::Accept));
		CHECK(HpOf(Menu.Game()) == 5);
		CHECK(Menu.Game().InventoryCounts(0)[0] == 3);
		CHECK(Menu.Offers(EMenuDeed::Accept));
		REQUIRE(Menu.Do(EMenuDeed::Accept));
		CHECK(HpOf(Menu.Game()) > 5);
		CHECK(Menu.Game().InventoryCounts(0)[0] == 2);
	}
	SECTION("The controller's button is as quick as it was")
	{
		REQUIRE(Menu.Do(EMenuDeed::Accept, 8));
		REQUIRE(Menu.Press(EPadButton::Cross, 30));
		CHECK(HpOf(Menu.Game()) > 5);
	}
}

TEST_CASE("Each command of a shop is opened by its own orb", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// The shops' tables name Buy's words with Exit's orb, and Exit's with Buy's: the finger goes by what it sees.
	FTouchedMenu Menu(*Disc, {EMenuMode::Shop, ItemShop, false});
	Menu.Game().SetGold(1000);
	Menu.Game().InventoryItems(0)[0] = Aquasol;
	Menu.Game().InventoryCounts(0)[0] = 5;
	REQUIRE(Menu.Wait(90));
	SECTION("Buy")
	{
		// The goods, to be counted.
		REQUIRE(Menu.Tap(68, 165));
		CHECK(Menu.Offers(EMenuDeed::More));
	}
	SECTION("Sell")
	{
		// Items, weapons, accessories and equipment to sell: nothing to count yet.
		REQUIRE(Menu.Tap(73, 184));
		CHECK_FALSE(Menu.Offers(EMenuDeed::More));
		CHECK(Menu.Offers(EMenuDeed::Back));
		constexpr FMenuPoint SellItems{30, 146};
		constexpr FMenuPoint FirstItem{100, 56};
		REQUIRE(Menu.Tap(SellItems.X, SellItems.Y));
		REQUIRE(Menu.Offers(EMenuDeed::Accept));
		REQUIRE(Menu.Tap(FirstItem.X, FirstItem.Y, 8));
		REQUIRE(Menu.Do(EMenuDeed::Accept));
		CHECK(Menu.Game().Gold() == 1000);
		// "Is that okay?" Yes.
		REQUIRE(Menu.Tap(105, 118));
		CHECK(Menu.Game().Gold() > 1000);
		CHECK(Menu.Game().InventoryCounts(0)[0] < 5);
	}
	SECTION("Exit")
	{
		CHECK_FALSE(Menu.Tap(74, 204));
	}
}

TEST_CASE("A command is lit under a finger as the controller lights it, and opened where the finger is lifted", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// Every arc: how it is come to, and its command one up or down from the one it begins on.
	struct FArc
	{
		const char* Name;
		FMenuRequest Request;
		std::vector<FMenuPoint> Taps;
		EPadButton Turn;
		FMenuPoint Orb;
	};
	const std::array<FArc, 9> Arcs{{
		{"The whole menu", {EMenuMode::Normal, 0, false}, {}, EPadButton::Down, EquipOrb},
		{"Status", {EMenuMode::Normal, 0, false}, {StatusOrb}, EPadButton::Down, {38, 183}},
		{"Gear", {EMenuMode::Normal, 0, false}, {{68, 165}}, EPadButton::Up, {38, 183}},
		{"File", {EMenuMode::Normal, 1, false}, {{72, 184}}, EPadButton::Down, {37, 183}},
		{"The title", {EMenuMode::LoadGame, 0, false}, {}, EPadButton::Down, {84, 184}},
		{"A shop", {EMenuMode::Shop, ItemShop, false}, {}, EPadButton::Down, {73, 184}},
		{"What is sold", {EMenuMode::Shop, ItemShop, false}, {{73, 184}}, EPadButton::Down, {40, 164}},
		{"A gear shop", {EMenuMode::GearShop, 9, true}, {}, EPadButton::Up, {60, 146}},
		{"What is tuned", {EMenuMode::GearShop, 9, true}, {{60, 146}}, EPadButton::Down, {32, 164}},
	}};
	const FArc& Shown = GENERATE_REF(from_range(Arcs));
	INFO(Shown.Name);
	FTouchedMenu Pressed(*Disc, Shown.Request);
	FTouchedMenu Touched(*Disc, Shown.Request);
	for (FTouchedMenu* Menu : {&Pressed, &Touched})
	{
		REQUIRE(Menu->Wait(90));
		for (const FMenuPoint& At : Shown.Taps)
		{
			REQUIRE(Menu->Tap(At.X, At.Y, 90));
		}
		Menu->Effects.Played.clear();
	}
	const std::vector<uint8> Before = Pressed.Picture();
	REQUIRE((Touched.Picture() == Before));

	REQUIRE(Pressed.Press(Shown.Turn, 7));
	REQUIRE(Touched.Rest(Shown.Orb, 8));
	CHECK((Pressed.Picture() != Before));
	CHECK((Touched.Picture() == Pressed.Picture()));
	CHECK(Touched.Effects.Played == Pressed.Effects.Played);
	CHECK(Touched.Effects.Played == std::vector<uint8>{1});

	// Lifted there it does what the controller's button does, frame by frame.
	REQUIRE(Pressed.Press(EPadButton::Cross, 1));
	REQUIRE(Touched.LetGo(Shown.Orb, 2));
	int32 Alike = 0;
	while (Alike < 90 && Touched.Picture() == Pressed.Picture())
	{
		REQUIRE(Pressed.Wait(1));
		REQUIRE(Touched.Wait(1));
		++Alike;
	}
	CHECK(Alike == 90);
	CHECK(Touched.Effects.Played == Pressed.Effects.Played);
	CHECK(Touched.Effects.Played.size() > 1);
}

TEST_CASE("A finger that leaves the commands, or is taken away, leaves the one that was lit before", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTouchedMenu Untouched(*Disc, {EMenuMode::Normal, 0, false});
	FTouchedMenu Menu(*Disc, {EMenuMode::Normal, 0, false});
	REQUIRE(Untouched.Wait(90));
	REQUIRE(Menu.Wait(90));
	const auto LooksUntouched = [&]
	{
		while (Untouched.Play->Menu().Snapshot().Number < Menu.Play->Menu().Snapshot().Number)
		{
			REQUIRE(Untouched.Wait(1));
		}
		return Menu.Picture() == Untouched.Picture();
	};
	REQUIRE(LooksUntouched());
	// Along the arc, a command after another, and off it.
	REQUIRE(Menu.Rest(EquipOrb, 6));
	CHECK_FALSE(LooksUntouched());
	REQUIRE(Menu.Rest(ItemsOrb, 6));
	CHECK_FALSE(LooksUntouched());
	Menu.Effects.Played.clear();
	SECTION("Lifted away from them all")
	{
		REQUIRE(Menu.Rest(Nowhere, 6));
		CHECK(LooksUntouched());
		REQUIRE(Menu.LetGo(Nowhere));
		CHECK(LooksUntouched());
		CHECK(Menu.Effects.Played.empty());
	}
	SECTION("Back again")
	{
		REQUIRE(Menu.Rest(Nowhere, 6));
		REQUIRE(Menu.Rest(ItemsOrb, 6));
		CHECK_FALSE(LooksUntouched());
		REQUIRE(Menu.LetGo(ItemsOrb));
		CHECK(Menu.Offers(EMenuDeed::Sort));
	}
	SECTION("Taken by the system, without being lifted")
	{
		Menu.Fingers.Rests.reset();
		REQUIRE(Menu.Wait(6));
		CHECK(LooksUntouched());
		CHECK(Menu.Effects.Played.empty());
	}
}

TEST_CASE("A finger that trembles between two commands stays on the first", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTouchedMenu Menu(*Disc, {EMenuMode::Normal, 0, false});
	REQUIRE(Menu.Wait(90));
	// Down the arc from Equip, a row at a time, to the first that lights Items.
	REQUIRE(Menu.Rest(EquipOrb, 2));
	Menu.Effects.Played.clear();
	FMenuPoint At = EquipOrb;
	while (Menu.Effects.Played.empty() && At.Y < ItemsOrb.Y)
	{
		++At.Y;
		REQUIRE(Menu.Rest(At, 2));
	}
	REQUIRE(Menu.Effects.Played.size() == 1);
	for (int32 Tremble = 0; Tremble < 4; ++Tremble)
	{
		REQUIRE(Menu.Rest({At.X, At.Y - 2}, 2));
		REQUIRE(Menu.Rest(At, 2));
	}
	CHECK(Menu.Effects.Played.size() == 1);
	// It rolls a little as it lifts: what was lit is opened.
	REQUIRE(Menu.LetGo({At.X, At.Y - 2}));
	CHECK(Menu.Offers(EMenuDeed::Sort));
}

TEST_CASE("A finger that rests on a command does not hold the controller's cursor", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTouchedMenu Menu(*Disc, {EMenuMode::Normal, 0, false});
	REQUIRE(Menu.Wait(90));
	REQUIRE(Menu.Rest(EquipOrb, 8));
	const std::vector<uint8> OnEquip = Menu.Picture();
	REQUIRE(Menu.Press(EPadButton::Down, 7));
	const std::vector<uint8> OnItems = Menu.Picture();
	CHECK((OnItems != OnEquip));
	SECTION("Lifted, it opens nothing, for its command is not lit any more")
	{
		Menu.Fingers.Rests.reset();
		REQUIRE(Menu.Tap(EquipOrb.X, EquipOrb.Y, 60));
		CHECK(Menu.Offers(EMenuDeed::Arrange));
	}
	SECTION("Gone, it leaves the controller's choice")
	{
		REQUIRE(Menu.Rest(Nowhere, 8));
		Menu.Fingers.Rests.reset();
		REQUIRE(Menu.Wait(8));
	}
	// Items is what is opened.
	REQUIRE(Menu.Press(EPadButton::Cross, 60));
	CHECK(Menu.Offers(EMenuDeed::Sort));
}

TEST_CASE("The title's Exit is chosen by a finger's first tap and done by its second", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr FMenuPoint ExitOrb{84, 204};
	constexpr FMenuPoint OptionsOrb{84, 184};
	FTouchedMenu Menu(*Disc, {EMenuMode::LoadGame, 0, false});
	FTouchedMenu Pressed(*Disc, {EMenuMode::LoadGame, 0, false});
	REQUIRE(Menu.Wait(60));
	REQUIRE(Pressed.Wait(60));
	Menu.Effects.Played.clear();
	// By the controller: down twice, the second time as the finger taps.
	REQUIRE(Pressed.Press(EPadButton::Down, 9));
	REQUIRE(Pressed.Press(EPadButton::Down, 9));
	REQUIRE(Pressed.Quits == 0);
	SECTION("Quick taps")
	{
		REQUIRE(Menu.Wait(10));
		REQUIRE(Menu.Tap(ExitOrb.X, ExitOrb.Y, 10));
		CHECK(Menu.Quits == 0);
		CHECK((Menu.Picture() == Pressed.Picture()));
		CHECK(Menu.Effects.Played == std::vector<uint8>{1});
		REQUIRE(Menu.Tap(ExitOrb.X, ExitOrb.Y));
		CHECK(Menu.Quits == 1);
	}
	SECTION("Slow ones")
	{
		for (int32 Tap = 0; Tap < 2; ++Tap)
		{
			CHECK(Menu.Quits == 0);
			REQUIRE(Menu.Rest(ExitOrb, 30));
			CHECK(Menu.Quits == 0);
			Menu.Fingers.Rests.reset();
			REQUIRE(Menu.Tap(ExitOrb.X, ExitOrb.Y));
		}
		CHECK(Menu.Quits == 1);
	}
	SECTION("A finger drawn there")
	{
		REQUIRE(Menu.Rest(OptionsOrb, 10));
		REQUIRE(Menu.Rest(ExitOrb, 10));
		REQUIRE(Menu.LetGo(ExitOrb));
		CHECK(Menu.Quits == 0);
		REQUIRE(Menu.Tap(ExitOrb.X, ExitOrb.Y));
		CHECK(Menu.Quits == 1);
	}
	SECTION("Another command after it is opened at once")
	{
		REQUIRE(Menu.Tap(ExitOrb.X, ExitOrb.Y));
		REQUIRE(Menu.Tap(OptionsOrb.X, OptionsOrb.Y));
		CHECK(Menu.Quits == 0);
		CHECK(Menu.Effects.Played.size() > 1);
		REQUIRE(Menu.Press(EPadButton::Circle, 60));
		// And Exit is asked for anew.
		REQUIRE(Menu.Tap(ExitOrb.X, ExitOrb.Y));
		CHECK(Menu.Quits == 0);
	}
	SECTION("Chosen by the controller, a tap does it")
	{
		REQUIRE(Pressed.Tap(ExitOrb.X, ExitOrb.Y));
		CHECK(Pressed.Quits == 1);
	}
}

TEST_CASE("The title waits while a finger rests on its commands", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// Left alone it gives up after ten seconds.
	constexpr int32 Longer = 700;
	FTouchedMenu Left(*Disc, {EMenuMode::LoadGame, 0, false});
	CHECK_FALSE(Left.Wait(Longer));
	FTouchedMenu Held(*Disc, {EMenuMode::LoadGame, 0, false});
	REQUIRE(Held.Wait(60));
	CHECK(Held.Rest({84, 165}, Longer));
}

TEST_CASE("The disc change is answered by touch, its message closed by a finger anywhere", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTouchedMenu Menu(*Disc, {EMenuMode::DiscChange, 0, false});
	REQUIRE(Menu.Wait(90));
	constexpr FMenuPoint LeftAnswer{168, 196};
	// "Save?" No, "Are you sure you don't need to save?" Yes: both answers lie on the left.
	REQUIRE(Menu.Offers(EMenuDeed::Back));
	REQUIRE(Menu.Tap(LeftAnswer.X, LeftAnswer.Y));
	REQUIRE(Menu.Offers(EMenuDeed::Back));
	REQUIRE(Menu.Tap(LeftAnswer.X, LeftAnswer.Y, 100));
	// "INSERT DISC 2" stays until it is confirmed.
	REQUIRE(Menu.Offers(EMenuDeed::Accept));
	REQUIRE_FALSE(Menu.Offers(EMenuDeed::Back));
	REQUIRE(Menu.Wait(300));
	SECTION("A finger anywhere")
	{
		CHECK_FALSE(Menu.Tap(20, 20, 200));
	}
	SECTION("The button beside it")
	{
		CHECK_FALSE(Menu.Do(EMenuDeed::Accept, 200));
	}
}

TEST_CASE("A button the shown screen does not offer does nothing", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTouchedMenu Menu(*Disc, {EMenuMode::Normal, 0, false});
	REQUIRE(Menu.Wait(90));
	const std::array<uint8, 3> Party = Menu.Game().Party();
	for (const EMenuDeed Deed : {EMenuDeed::Accept, EMenuDeed::Sort, EMenuDeed::Clear, EMenuDeed::Done, EMenuDeed::Less})
	{
		REQUIRE_FALSE(Menu.Offers(Deed));
		REQUIRE(Menu.Do(Deed));
		CHECK(Menu.Offers(EMenuDeed::Arrange));
	}
	CHECK(Menu.Game().Party() == Party);
}

TEST_CASE("A screen wished for opens at once, without the arc, and the menu closes with it", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FMenuRequest Request{EMenuMode::Normal, 0, false};
	Request.Wish = FMenuWish{ItemsCommand, std::nullopt};
	FTouchedMenu Menu(*Disc, Request);
	Menu.Game().InventoryItems(0)[0] = Aquasol;
	Menu.Game().InventoryCounts(0)[0] = 3;
	int32 Frames = 0;
	bool bArc = false;
	for (; Frames < 60 && !Menu.Offers(EMenuDeed::Sort); ++Frames)
	{
		REQUIRE(Menu.Wait(1));
		bArc = bArc || Menu.Offers(EMenuDeed::Arrange);
	}
	// The arc and the party alone take more than fifty frames to come and go.
	CHECK(Frames < 25);
	CHECK_FALSE(bArc);
	// The menu's own flights are over: nothing hurries the screen itself.
	REQUIRE(Menu.Wait(60));
	Menu.Fingers.Deed = EMenuDeed::Back;
	int32 Closing = 0;
	while (Closing < 60 && Menu.Wait(1))
	{
		CHECK_FALSE(Menu.Offers(EMenuDeed::Arrange));
		++Closing;
	}
	CHECK(Closing < 6);
}

TEST_CASE("The files' screen wished for never shows the whole menu's play time", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// The time's window in the whole menu's corner, where the files' screen has nothing yet.
	const auto ShowsTime = [](const FTouchedMenu& Menu)
	{
		const std::vector<FMenuPrimitive>& Drawn = Menu.Play->Menu().Snapshot().Primitives;
		return std::ranges::any_of(Drawn, [](const FMenuPrimitive& Primitive)
			{
				const FMenuCorner& At = Primitive.Corners[0];
				return Primitive.IsPolygon() && !Primitive.bWholeScreen && At.X >= 200 && At.X < 288 && At.Y >= 194 && At.Y < 218;
			});
	};
	FTouchedMenu Whole(*Disc, {EMenuMode::Normal, 0, false});
	REQUIRE(Whole.Wait(90));
	REQUIRE(ShowsTime(Whole));
	FMenuRequest Request{EMenuMode::Normal, 0, false};
	Request.Wish = FMenuWish{FileCommand, std::nullopt};
	FTouchedMenu Menu(*Disc, Request);
	for (int32 Frame = 0; Frame < 90; ++Frame)
	{
		REQUIRE(Menu.Wait(1));
		CHECK_FALSE(ShowsTime(Menu));
	}
	CHECK(Menu.Offers(EMenuDeed::Next));
}

TEST_CASE("A screen wished for a member opens on them", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FMenuRequest Request{EMenuMode::Normal, 0, false};
	Request.Wish = FMenuWish{AbilitiesCommand, Citan};
	FTouchedMenu Menu(*Disc, Request);
	Hurt(Menu.Game(), 5);
	const uint16 Ep = Menu.Game().CharacterPoints(Citan, FGameState::ECharacterPoints::Ep);
	REQUIRE(Ep > 0);
	REQUIRE(Menu.Wait(90));
	// Citan's first Ether heals: his EP pays for it.
	constexpr FMenuPoint FirstAbility{80, 26};
	REQUIRE(Menu.Tap(FirstAbility.X, FirstAbility.Y));
	REQUIRE(Menu.Tap(FeiAsTarget.X, FeiAsTarget.Y));
	CHECK(HpOf(Menu.Game()) > 5);
	CHECK(Menu.Game().CharacterPoints(Citan, FGameState::ECharacterPoints::Ep) < Ep);
}

TEST_CASE("The gears' screen wished for a member opens on that member's gear", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr FPadState UpHeld{FPadState::Bit(EPadButton::Up)};
	constexpr FPadState CrossHeld{FPadState::Bit(EPadButton::Cross)};
	const auto Boards = [&](std::optional<uint8> Member) -> std::pair<int32, int32>
	{
		FMenuRequest Request{EMenuMode::Normal, 0, false};
		Request.Wish = FMenuWish{GearCommand, Member};
		FTouchedMenu Menu(*Disc, Request);
		Menu.Game().SetPartySlotInGear(0, 0);
		Menu.Game().SetPartySlotInGear(1, 0);
		REQUIRE(Menu.Wait(90));
		// Up three to Get ON-OFF.
		for (int32 Step = 0; Step < 3; ++Step)
		{
			REQUIRE(Menu.Play->Frame(UpHeld));
			REQUIRE(Menu.Wait(8));
		}
		REQUIRE(Menu.Play->Frame(CrossHeld));
		REQUIRE(Menu.Wait(20));
		return {Menu.Game().PartySlotInGear(0), Menu.Game().PartySlotInGear(1)};
	};
	CHECK(Boards(std::nullopt) == std::pair<int32, int32>{1, 0});
	CHECK(Boards(Fei) == std::pair<int32, int32>{1, 0});
	CHECK(Boards(Citan) == std::pair<int32, int32>{0, 1});
}

TEST_CASE("The gears' screen refused, another of the arc's is opened and comes back to it", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FMenuRequest Request{EMenuMode::Normal, 0, false};
	Request.Wish = FMenuWish{GearCommand, std::nullopt};
	FTouchedMenu Menu(*Disc, Request);
	Menu.Game().SetCharacterGear(Fei, None);
	Menu.Game().SetCharacterGear(Citan, None);
	REQUIRE(Menu.Wait(120));
	REQUIRE(Menu.Tap(ItemsOrb.X, ItemsOrb.Y));
	REQUIRE(Menu.Offers(EMenuDeed::Sort));
	REQUIRE(Menu.Do(EMenuDeed::Back));
	CHECK(Menu.Offers(EMenuDeed::Arrange));
}

TEST_CASE("The look is switched of the member a finger picked, and of the one a controller's cursor is on", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr uint8 SwordCitan = 9;
	constexpr FMenuPoint SecondPanel{154, 77};
	FTouchedMenu Menu(*Disc, {EMenuMode::Normal, 0, false});
	REQUIRE(Menu.Game().CopyCharacter(Citan, SwordCitan));
	Menu.Game().SetParty({Fei, SwordCitan, 1});
	Menu.Game().SetJoinedCharacters(static_cast<uint16>(Menu.Game().JoinedCharacters() | 1u << 1 | 1u << SwordCitan));
	REQUIRE(Menu.Wait(90));
	REQUIRE(Menu.Do(EMenuDeed::Arrange));
	// Its button is there for the one who has another look, and has nothing to do for the first.
	CHECK(Menu.Keeps(EMenuDeed::Look));
	CHECK_FALSE(Menu.Offers(EMenuDeed::Look));
	REQUIRE(Menu.Tap(SecondPanel.X, SecondPanel.Y));
	REQUIRE(Menu.Offers(EMenuDeed::Look));
	SECTION("By touch")
	{
		REQUIRE(Menu.Do(EMenuDeed::Look));
		CHECK(Menu.Game().CharacterLooks().Drawn(SwordCitan) == Citan);
	}
	SECTION("With the controller")
	{
		// The pick moved the cursor on to the next member, who has no other look.
		REQUIRE(Menu.Play->Frame({FPadState::Bit(EPadButton::Square)}));
		REQUIRE(Menu.Wait(20));
		CHECK_FALSE(Menu.Game().CharacterLooks().IsSet());
	}
}

TEST_CASE("The story's order comes back by touch where there is another, and not by a second tap on the button that opened it", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr FMenuPoint FirstPanel{154, 30};
	constexpr FMenuPoint SecondPanel{154, 77};
	FTouchedMenu Menu(*Disc, {EMenuMode::Normal, 0, false});
	REQUIRE(Menu.Wait(90));
	REQUIRE(Menu.Do(EMenuDeed::Arrange));
	// The order is the story's, and neither of the two has another look: one button waits for its use, the other is not there.
	CHECK(Menu.Keeps(EMenuDeed::StoryOrder));
	CHECK_FALSE(Menu.Offers(EMenuDeed::StoryOrder));
	CHECK_FALSE(Menu.Keeps(EMenuDeed::Look));
	REQUIRE(Menu.Tap(FirstPanel.X, FirstPanel.Y));
	REQUIRE(Menu.Tap(SecondPanel.X, SecondPanel.Y));
	REQUIRE(Menu.Game().PartyOrder().IsSet());
	CHECK(Menu.Offers(EMenuDeed::StoryOrder));
	REQUIRE(Menu.Do(EMenuDeed::Back));
	REQUIRE(Menu.Offers(EMenuDeed::Arrange));

	const int32 Apart = GENERATE(3, 8, 20, 34);
	REQUIRE(Menu.Do(EMenuDeed::Arrange, Apart));
	REQUIRE(Menu.Do(EMenuDeed::StoryOrder));
	CHECK(Menu.Game().PartyOrder().IsSet());
	REQUIRE(Menu.Offers(EMenuDeed::StoryOrder));
	REQUIRE(Menu.Do(EMenuDeed::StoryOrder));
	CHECK_FALSE(Menu.Game().PartyOrder().IsSet());
	CHECK(Menu.Keeps(EMenuDeed::StoryOrder));
	CHECK_FALSE(Menu.Offers(EMenuDeed::StoryOrder));
}

TEST_CASE("The page with his guns' ammunition is turned to by touch, for Billy alone", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr uint8 Billy = 4;
	constexpr int32 EquipCommand = 5;
	FMenuRequest Request{EMenuMode::Normal, 0, false};
	Request.Wish = FMenuWish{EquipCommand, Billy};
	FTouchedMenu Menu(*Disc, Request);
	Menu.Game().SetParty({Billy, Citan, None});
	Menu.Game().SetJoinedCharacters(static_cast<uint16>(Menu.Game().JoinedCharacters() | 1u << Billy));
	REQUIRE(Menu.Wait(90));
	REQUIRE(Menu.Offers(EMenuDeed::Turn));
	const auto Words = [&Menu]
	{
		const std::span<const uint16> Drawn = Menu.Play->Menu().Vram().ConsoleUnits();
		return std::vector<uint16>(Drawn.begin(), Drawn.end());
	};
	const auto First = Words();
	REQUIRE(Menu.Do(EMenuDeed::Turn));
	const auto Second = Words();
	CHECK((Second != First));
	REQUIRE(Menu.Do(EMenuDeed::Next));
	CHECK_FALSE(Menu.Offers(EMenuDeed::Turn));
}

TEST_CASE("A name is typed by touch with a space in it", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FTouchedMenu Menu(*Disc, {EMenuMode::EnterName, Fei, false});
	REQUIRE(Menu.Wait(90));
	constexpr FMenuPoint LetterA{72, 52};
	// Beside Z, and before End, where the controller's cursor passes over.
	constexpr FMenuPoint BesideZ{146, 68};
	constexpr FMenuPoint BeforeEnd{184, 116};
	REQUIRE(Menu.Tap(LetterA.X, LetterA.Y, 8));
	REQUIRE(Menu.Tap(BesideZ.X, BesideZ.Y, 8));
	REQUIRE(Menu.Tap(LetterA.X, LetterA.Y, 8));
	REQUIRE(Menu.Tap(BeforeEnd.X, BeforeEnd.Y, 8));
	REQUIRE(Menu.Tap(LetterA.X, LetterA.Y, 8));
	CHECK_FALSE(Menu.Do(EMenuDeed::Done, 200));
	const std::span<const uint8> Name = std::as_const(Menu.Game()).Block().first(6);
	CHECK(Name[0] == Name[2]);
	CHECK(Name[0] == Name[4]);
	CHECK(Name[0] != Name[1]);
	CHECK(Name[1] == Name[3]);
	CHECK(Name[4] != Name[5]);
	CHECK(Name[1] != Name[5]);
}

TEST_CASE("A save touched is loaded, saved over, copied or deleted as the lit command says, on a display switched on under the open menu", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	// The world map, whose menu saves and loads: Save is the arc's first.
	constexpr uint16 WorldMapStory = 30;
	constexpr uint16 WorldMapPlace = 0x401;
	constexpr uint16 VillageMap = 1;
	const auto Holding = [](EPadButton Button) { return FPadState{FPadState::Bit(Button)}; };
	auto Game = Testing::FGameLoopSession::Start(*Disc);
	FMenuGameMenus Menus(*Game->Executable);
	Game->Session->SetMenus(&Menus);
	const std::filesystem::path Folder = std::filesystem::temp_directory_path() / "WeltallMenuTouchLoad";
	std::error_code Error;
	std::filesystem::remove_all(Folder, Error);
	FSaveStore Store(Folder);
	FGameSession& Session = *Game->Session;
	REQUIRE_FALSE(Session.InitNewGame());
	FGameState Saved = Session.Game();
	Saved.SetPlace(VillageMap);
	REQUIRE_FALSE(Store.Write(0, WriteOriginalSave(Saved, 0, 0, Session.Text().NameTables, Session.Text().Font.LeadByte())));
	Session.SetSaves(&Store);
	Session.Game().SetSavedEventVariable(0, WorldMapStory);
	Session.Game().SetWorldMapPlace(WorldMapPlace, 1, 0xC00, 1);
	Session.Game().MenuLastCommand = FileCommand;
	auto Started = FWorldMapProgram::Start(Session);
	REQUIRE(Started);
	FWorldMapProgram& Program = **Started;
	const auto Hold = [&Program](FPadState Held, int32 Frames)
	{
		for (int32 Each = 0; Each < Frames && Program.State() == EGameProgramState::Running; ++Each)
		{
			REQUIRE_FALSE(Program.Frame(std::vector<FPadState>(static_cast<std::size_t>(Program.VblanksPerFrame()), Held)));
		}
	};
	for (int32 Tick = 0; Tick < 200 && Menus.Running() == nullptr; ++Tick)
	{
		Hold(Tick % 4 == 0 ? Holding(EPadButton::Square) : FPadState{}, 1);
	}
	REQUIRE(Menus.Running() != nullptr);
	Hold({}, 50);
	Hold(Holding(EPadButton::Cross), 2);
	Hold({}, 70);

	Testing::FMenuFingers Fingers;
	Menus.SetTouch(&Fingers);
	constexpr FMenuPoint FirstCell{40, 22};
	constexpr FMenuPoint LeftAnswer{168, 196};
	const auto Tap = [&](FMenuPoint At, int32 Frames)
	{
		Fingers.Tap = At;
		Hold({}, Frames);
	};
	SECTION("Load lit")
	{
		Hold(Holding(EPadButton::Up), 2);
		Hold({}, 8);
		Tap(FirstCell, 80);
		// "Load this file?" Yes, and its notice.
		Tap(LeftAnswer, 90);
		Tap(LeftAnswer, 200);
		CHECK(Program.State() == EGameProgramState::Ended);
		CHECK(Session.Game().ProgramResult == 2);
		CHECK(Session.Game().Place() == VillageMap);
	}
	SECTION("Save lit")
	{
		Tap(FirstCell, 80);
		// "Overwrite previous file?" Yes.
		Tap(LeftAnswer, 90);
		Tap(LeftAnswer, 200);
		CHECK(Program.State() == EGameProgramState::Running);
		CHECK(Session.Game().Place() != VillageMap);
	}
	/** The map a save in Slot was made on; none for an empty slot. */
	const auto PlaceOf = [&Store](int32 Slot) -> std::optional<uint16>
	{
		constexpr std::size_t PlaceInData = 0x1B1E;
		const auto Read = Store.Read(Slot);
		REQUIRE(Read);
		return *Read ? std::optional(LittleEndian::ReadU16((*Read)->Data(), PlaceInData)) : std::nullopt;
	};
	SECTION("Copy lit")
	{
		Hold(Holding(EPadButton::Down), 2);
		Hold({}, 8);
		// A cell without a save is none to copy.
		Tap({FirstCell.X + 24, FirstCell.Y}, 80);
		// "Copy this file to the Memory Card in Slot 2?" Yes, and its notice.
		Tap(FirstCell, 80);
		Tap(LeftAnswer, 90);
		Tap(LeftAnswer, 200);
		CHECK(Program.State() == EGameProgramState::Running);
		CHECK(PlaceOf(0) == VillageMap);
		CHECK(PlaceOf(FSaveStore::SlotsPerStore) == VillageMap);
	}
	SECTION("Delete lit")
	{
		Hold(Holding(EPadButton::Down), 2);
		Hold({}, 8);
		Hold(Holding(EPadButton::Down), 2);
		Hold({}, 8);
		// "Delete this file?" Yes, "Are you sure you want to delete?" Yes.
		Tap(FirstCell, 80);
		Tap(LeftAnswer, 90);
		CHECK(PlaceOf(0) == VillageMap);
		Tap(LeftAnswer, 200);
		CHECK(PlaceOf(0) == std::nullopt);
		CHECK(PlaceOf(FSaveStore::SlotsPerStore) == std::nullopt);
	}
	std::filesystem::remove_all(Folder, Error);
}

TEST_CASE("At the title a save touched is to be loaded, whichever command a finger ran before", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const std::filesystem::path Folder = std::filesystem::temp_directory_path() / "WeltallMenuTouchTitle";
	std::error_code Error;
	std::filesystem::remove_all(Folder, Error);
	FSaveStore Store(Folder);
	auto Game = Testing::FGameLoopSession::Start(*Disc);
	FGameSession& Session = *Game->Session;
	REQUIRE_FALSE(Session.InitNewGame());
	for (const int32 Slot : {0, 1})
	{
		REQUIRE_FALSE(Store.Write(Slot, WriteOriginalSave(Session.Game(), Slot, 0, Session.Text().NameTables, Session.Text().Font.LeadByte())));
	}
	const auto Files = [&Store]
	{
		std::string Found;
		for (int32 Slot = 0; Slot < 2 * FSaveStore::SlotsPerStore; ++Slot)
		{
			const auto Read = Store.Read(Slot);
			REQUIRE(Read);
			Found += *Read ? std::to_string(Slot) + " " : "";
		}
		return Found;
	};
	FMenuGameMenus Menus(*Game->Executable);
	Session.SetMenus(&Menus);
	Session.SetSaves(&Store);
	Testing::FMenuFingers Fingers;
	Menus.SetTouch(&Fingers);
	FFieldRequest Request;
	Request.Kind = EFieldRequest::Menu;
	Request.MenuMode = static_cast<uint8>(EMenuMode::LoadGame);
	auto Opened = Menus.Open(Session, Request);
	REQUIRE(Opened);
	IGameProgram& Program = **Opened;
	const auto Wait = [&Program](int32 Frames)
	{
		for (int32 Each = 0; Each < Frames && Program.State() == EGameProgramState::Running; ++Each)
		{
			REQUIRE_FALSE(Program.Frame(std::vector<FPadState>(static_cast<std::size_t>(Program.VblanksPerFrame()))));
		}
	};
	const auto Tap = [&](FMenuPoint At, int32 Frames = 80)
	{
		Fingers.Tap = At;
		Wait(Frames);
	};
	const auto Do = [&](EMenuDeed Deed, int32 Frames = 80)
	{
		Fingers.Deed = Deed;
		Wait(Frames);
	};
	const auto Has = [&Menus](EMenuDeed Deed) { return Menus.Running() != nullptr && (Menus.Running()->Snapshot().Deeds & MenuDeeds({Deed})) != 0; };
	constexpr FMenuPoint ContinueOrb{79, 184};
	constexpr FMenuPoint CopyOrb{46, 184};
	constexpr FMenuPoint DeleteOrb{46, 203};
	constexpr FMenuPoint FirstCell{40, 22};
	constexpr FMenuPoint SecondCell{49, 41};
	constexpr FMenuPoint LeftAnswer{168, 196};
	Wait(150);
	Tap(ContinueOrb, 150);
	REQUIRE(Files() == "0 1 ");
	SECTION("Delete, and back from it")
	{
		Tap(DeleteOrb);
		REQUIRE(Has(EMenuDeed::Accept));
		Do(EMenuDeed::Back);
		REQUIRE_FALSE(Has(EMenuDeed::Accept));
	}
	SECTION("Delete, done")
	{
		Tap(DeleteOrb);
		// The first touch chooses it, the second means it; and both questions.
		Tap(SecondCell);
		Tap(SecondCell);
		Tap(LeftAnswer, 90);
		Tap(LeftAnswer, 200);
		REQUIRE(Files() == "0 ");
	}
	SECTION("Copy, and back from it")
	{
		Tap(CopyOrb);
		REQUIRE(Has(EMenuDeed::Accept));
		Do(EMenuDeed::Back);
		REQUIRE_FALSE(Has(EMenuDeed::Accept));
	}
	const std::string Before = Files();
	Tap(FirstCell);
	Tap(LeftAnswer, 90);
	Tap(LeftAnswer, 200);
	CHECK(Files() == Before);
	// "Load this file?" Yes: the menu is over.
	CHECK(Program.State() == EGameProgramState::Ended);
	CHECK(Session.Game().ProgramResult == 2);
	std::filesystem::remove_all(Folder, Error);
}

TEST_CASE("The gears' screen wished for while nobody has a gear leaves the menu on its arc", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	FMenuRequest Request{EMenuMode::Normal, 0, false};
	Request.Wish = FMenuWish{GearCommand, std::nullopt};
	FTouchedMenu Menu(*Disc, Request);
	Menu.Game().SetCharacterGear(Fei, None);
	Menu.Game().SetCharacterGear(Citan, None);
	REQUIRE(Menu.Wait(120));
	CHECK(Menu.Offers(EMenuDeed::Arrange));
	CHECK_FALSE(Menu.Do(EMenuDeed::Back));
}

TEST_CASE("The field does not wait for its picture to darken for a menu shown elsewhere", "[Menu][Content][SecondScreen]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	constexpr FPadState SquareHeld{FPadState::Bit(EPadButton::Square)};
	constexpr FPadState CircleHeld{FPadState::Bit(EPadButton::Circle)};
	// The frames of the field from the menu's button to the menu, and from its end to the field's own again.
	const auto Measure = [&](bool bElsewhere, std::optional<FMenuWish> Wish) -> std::pair<int32, int32>
	{
		auto Game = Testing::FGameLoopSession::Start(*Disc);
		FMenuGameMenus Menus(*Game->Executable);
		Menus.SetElsewhere(bElsewhere);
		Game->Session->SetMenus(&Menus);
		const auto Wait = [&Game](int32 Frames)
		{
			for (int32 Frame = 0; Frame < Frames; ++Frame)
			{
				REQUIRE_FALSE(Game->Frame());
			}
		};
		Game->Session->Game().SetParty({Fei, 1, Citan});
		Game->Session->Game().SetJoinedCharacters(0x1FF);
		Game->EnterField(ForestMap);
		Game->RunUntil([&] { return Game->Loop->Field() != nullptr && Game->Loop->Field()->Runtime().Context().bFieldRunning; }, 200);
		Menus.Wish(Wish);
		const int32 Opening = Game->RunUntil([&] { return Menus.Running() != nullptr; }, 200, SquareHeld);
		REQUIRE(Menus.Running() != nullptr);
		CHECK_FALSE(Menus.HasWish());
		Wait(90);
		REQUIRE(Menus.Running() != nullptr);
		Game->RunUntil([&] { return Menus.Running() == nullptr; }, 200, CircleHeld);
		REQUIRE(Menus.Running() == nullptr);
		const FFieldRuntime& Field = Game->Loop->Field()->Runtime();
		const int32 Closing = Game->RunUntil([&] { return Field.LastFrame() == EFieldFrame::Tick; }, 200);
		CHECK_FALSE(Field.Context().Render.MenuShade.bShown);
		return {Opening, Closing};
	};
	const auto [OpensOver, ClosesOver] = Measure(false, std::nullopt);
	const auto [OpensBeside, ClosesBeside] = Measure(true, std::nullopt);
	const auto [OpensWished, ClosesWished] = Measure(true, FMenuWish{ItemsCommand, std::nullopt});
	CHECK(OpensOver - OpensBeside == 31);
	CHECK(ClosesOver - ClosesBeside == 33);
	CHECK(OpensWished == OpensBeside);
	CHECK(ClosesWished == ClosesBeside);
}
