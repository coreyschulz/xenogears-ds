#include "SecondScreen/BattleLayout.h"
#include "SecondScreen/BattleView.h"
#include "SecondScreen/SecondScreen.h"

#include <catch_amalgamated.hpp>

#include <array>
#include <string>
#include <vector>

using namespace Weltall;

// Where the battle's page has its things: all of them on the screen, none over another, and large enough for a thumb.

namespace
{
	constexpr FPanelRect Screen{0.0f, 0.0f, static_cast<float>(FSecondScreen::Size.Width), static_cast<float>(FSecondScreen::Size.Height)};
	/** The least that a finger meets without looking twice, in the screen's pixels: six and a half millimetres on the display it is made for. */
	constexpr float Finger = 27.0f;

	struct FPlace
	{
		std::string Name;
		FPanelRect Rect;
		bool bTouched = true;
	};

	bool Meet(const FPanelRect& One, const FPanelRect& Other)
	{
		return One.X < Other.Right() && Other.X < One.Right() && One.Y < Other.Bottom() && Other.Y < One.Bottom();
	}

	void CheckPlaces(const std::vector<FPlace>& Places)
	{
		for (std::size_t Index = 0; Index < Places.size(); ++Index)
		{
			const FPlace& Place = Places[Index];
			INFO(Place.Name);
			CHECK(Place.Rect.X >= Screen.X);
			CHECK(Place.Rect.Y >= Screen.Y);
			CHECK(Place.Rect.Right() <= Screen.Right());
			CHECK(Place.Rect.Bottom() <= Screen.Bottom());
			CHECK(Place.Rect.Width >= (Place.bTouched ? Finger : 1.0f));
			CHECK(Place.Rect.Height >= (Place.bTouched ? Finger : 1.0f));
			for (std::size_t Other = Index + 1; Other < Places.size(); ++Other)
			{
				INFO("and " << Places[Other].Name);
				CHECK_FALSE(Meet(Place.Rect, Places[Other].Rect));
			}
		}
	}

	std::vector<FPlace> WithMembers(std::vector<FPlace> Places)
	{
		for (int32 Place = 0; Place < 3; ++Place)
		{
			Places.push_back({"member " + std::to_string(Place), BattleLayout::Member(Place)});
		}
		return Places;
	}
}

TEST_CASE("The battle page's commands lie apart from each other, on foot and in a gear", "[SecondScreen][Battle]")
{
	using enum EBattleRingCommand;
	constexpr std::array OnFoot{Attack, Item, Guard, Ether, Combo, Escape, Board};
	constexpr std::array InGear{Attack, Item, Charge, Ether, Booster, Escape, Special};
	for (const auto& Ring : {OnFoot, InGear})
	{
		std::vector<FPlace> Places;
		for (const EBattleRingCommand Which : Ring)
		{
			Places.push_back({"command " + std::to_string(static_cast<int32>(Which)), BattleLayout::Command(Which)});
		}
		CheckPlaces(WithMembers(Places));
	}
	// The one used most is the largest, and lies under the right thumb.
	const FPanelRect Most = BattleLayout::Command(Attack);
	for (const EBattleRingCommand Which : OnFoot)
	{
		const FPanelRect Other = BattleLayout::Command(Which);
		CHECK(Most.Width * Most.Height >= Other.Width * Other.Height);
		CHECK(Most.Right() >= Other.Right());
	}
}

TEST_CASE("The battle page's attack mode, lists and Combo menu leave each of their parts its own place", "[SecondScreen][Battle]")
{
	SECTION("the attack mode")
	{
		std::vector<FPlace> Places{{"back", BattleLayout::Back}, {"targets, AP and Deathblows", BattleLayout::AttackSide, false}};
		for (const EBattlePress Which : {EBattlePress::Weak, EBattlePress::Strong, EBattlePress::Fierce})
		{
			Places.push_back({"press " + std::to_string(static_cast<int32>(Which)), BattleLayout::Press(Which)});
		}
		CheckPlaces(WithMembers(Places));
	}
	SECTION("a list")
	{
		CheckPlaces(WithMembers({{"list", BattleLayout::List}, {"back", BattleLayout::Back}, {"take", BattleLayout::Take}, {"help", BattleLayout::Said, false}}));
		CHECK(BattleLayout::RowHeight >= Finger);
	}
	SECTION("the Combo menu")
	{
		std::vector<FPlace> Places{{"queue", BattleLayout::ComboQueue, false}, {"back", BattleLayout::Back}};
		for (int32 Cell = 0; Cell <= BattleLayout::ComboGo; ++Cell)
		{
			Places.push_back({"cell " + std::to_string(Cell), BattleLayout::ComboCell(Cell)});
		}
		CheckPlaces(WithMembers(Places));
	}
}

TEST_CASE("The battle page has room for as many enemies as a battle can have", "[SecondScreen][Battle]")
{
	for (int32 Count = 1; Count <= BattleLayout::MostEnemies; ++Count)
	{
		INFO(Count << " enemies");
		std::vector<FPlace> Targets{{"back", BattleLayout::Back}};
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Targets.push_back({"target " + std::to_string(Index), BattleLayout::Enemy(Index, Count)});
		}
		CheckPlaces(WithMembers(Targets));
		for (const bool bTells : {false, true})
		{
			std::vector<FPlace> Resting;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Resting.push_back({"enemy " + std::to_string(Index), BattleLayout::Resting(Index, Count, bTells), false});
			}
			CheckPlaces(WithMembers(Resting));
		}
	}
}

TEST_CASE("Each Deathblow of the battle page has a zone of its own, whatever its presses", "[SecondScreen][Battle]")
{
	constexpr auto Weak = EBattlePress::Weak;
	constexpr auto Fierce = EBattlePress::Fierce;
	CHECK(BattleZone::NumberOf(std::array{Weak}) != BattleZone::NumberOf(std::array{Weak, Weak}));
	CHECK(BattleZone::NumberOf(std::array{Weak, Fierce}) != BattleZone::NumberOf(std::array{Fierce, Weak}));
	// The longest and highest still lies among the view's own zones.
	CHECK(BattleZone::Deathblows + BattleZone::NumberOf(std::array{Fierce, Fierce, Fierce, Fierce, Fierce, Fierce, Fierce}) < BattleZone::Count);
}

TEST_CASE("A list of the battle page goes no farther than its rows, whoever moves it", "[SecondScreen][Battle]")
{
	constexpr double Step = 1.0 / 60.0;
	constexpr float Seen = 162.0f;
	constexpr float Length = 648.0f;
	constexpr float Most = Length - Seen;
	FBattleListScroll Scroll;
	CHECK_FALSE(Scroll.CanMove());
	Scroll.Fit(Length, Seen);
	CHECK(Scroll.CanMove());

	SECTION("a finger")
	{
		Scroll.Pull(40.0f);
		CHECK(Scroll.Offset() == 0.0f);
		Scroll.Pull(-100.0f);
		CHECK(Scroll.Offset() == 100.0f);
		Scroll.Pull(-10000.0f);
		CHECK(Scroll.Offset() == Most);
		// Let go it runs on, slower and slower, and stops at the end.
		Scroll.LetGo(2000.0f);
		float Before = Scroll.Offset();
		for (int32 Frame = 0; Frame < 240; ++Frame)
		{
			Scroll.Update(false, Step);
			CHECK(Scroll.Offset() <= Before);
			CHECK(Scroll.Offset() >= 0.0f);
			Before = Scroll.Offset();
		}
		CHECK(Before < Most - 100.0f);
		Scroll.Update(false, Step);
		CHECK(Scroll.Offset() == Before);
	}
	SECTION("a finger that stops it")
	{
		const auto Pass = [&Scroll](double Seconds)
		{
			for (double Passed = 0.0; Passed < Seconds; Passed += Step)
			{
				Scroll.Update(false, Step);
			}
		};
		Scroll.LetGo(-600.0f);
		Pass(0.1);
		// Where it is now is not where it was seen by whoever comes down on it now.
		CHECK(Scroll.Slipped() > BattleLayout::RowHeight);
		Scroll.Stop();
		const float There = Scroll.Offset();
		Pass(0.5);
		CHECK(Scroll.Offset() == There);
		CHECK(Scroll.Slipped() < 2.0f);
		// At its end it stops by itself, and was elsewhere a moment before all the same.
		Scroll.LetGo(-10000.0f);
		Pass(0.05);
		CHECK(Scroll.Offset() == Most);
		CHECK(Scroll.Slipped() > BattleLayout::RowHeight);
		// What only has come up has been nowhere else.
		Scroll.Show(0.0f, 10.0f, true);
		CHECK(Scroll.Slipped() == 0.0f);
	}
	SECTION("the pad's cursor")
	{
		// What is seen already moves nothing.
		Scroll.Show(27.0f, 54.0f, false);
		Scroll.Update(false, 1.0);
		CHECK(Scroll.Offset() == 0.0f);
		// Below, the row comes to be the last one seen; above, the first.
		Scroll.Show(270.0f, 297.0f, false);
		for (int32 Frame = 0; Frame < 60; ++Frame)
		{
			Scroll.Update(false, Step);
		}
		CHECK(Scroll.Offset() == 297.0f - Seen);
		Scroll.Show(54.0f, 81.0f, true);
		CHECK(Scroll.Offset() == 54.0f);
	}
	SECTION("a list that has become shorter")
	{
		Scroll.Show(Length - 27.0f, Length, true);
		CHECK(Scroll.Offset() == Most);
		Scroll.Fit(Seen + 27.0f, Seen);
		CHECK(Scroll.Offset() == 27.0f);
		Scroll.Fit(27.0f, Seen);
		CHECK(Scroll.Offset() == 0.0f);
		CHECK_FALSE(Scroll.CanMove());
	}
}
