#include "Field/FieldRenderState.h"
#include "Game/GameSession.h"
#include "Game/GameStagedState.h"
#include "Game/GameStaging.h"
#include "Game/WorldMapProgram.h"
#include "Menu/MenuGameMenus.h"
#include "Support/GameDiscs.h"
#include "TwoScreens.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <cmath>
#include <string>

using namespace Weltall;

// What the first screen shows while the second takes parts of the game over: the picture goes on as if nothing were there.

namespace
{
	constexpr int32 ForestMap = 15;
	constexpr uint8 GearShopMenu = 5;

	const FDisplayFrame& ShownIn(const FDisplayPicture& Picture)
	{
		REQUIRE(Picture.Picture != nullptr);
		return static_cast<const Testing::FFakeDisplayDevice::FPictureKept&>(*Picture.Picture).Shown;
	}

	template <typename FLayer>
	const FLayer* LayerOf(const FDisplayFrame& Frame, std::size_t Index)
	{
		return Index < Frame.Layers.size() ? std::get_if<FLayer>(&Frame.Layers[Index]) : nullptr;
	}

	/** The rows that place the scenery and the characters in the view. */
	const std::vector<FFloat4>& PlacesIn(const FDisplayFrame& Frame)
	{
		const FDisplayScene* const Scene = LayerOf<FDisplayScene>(Frame, 0);
		REQUIRE(Scene != nullptr);
		return Scene->Draw->Objects;
	}

	/** The farthest any object of the scene stands from where it stood. */
	float Moved(const std::vector<FFloat4>& From, const std::vector<FFloat4>& To)
	{
		REQUIRE(From.size() == To.size());
		REQUIRE_FALSE(From.empty());
		float Most = 0.0f;
		for (std::size_t Row = 0; Row < From.size(); ++Row)
		{
			Most = std::max(Most, std::abs(From[Row].W - To[Row].W));
		}
		return Most;
	}

	/** The grey the menu's shading takes from the picture shown, as it is drawn; none where it is not drawn. */
	int32 GreyOver(const FDisplayFrame& Frame)
	{
		int32 Grey = 0;
		for (const FDisplayLayer& Layer : Frame.Layers)
		{
			const FDisplayListPart* const Part = std::get_if<FDisplayListPart>(&Layer);
			for (std::size_t Index = 0; Part != nullptr && Index < Part->List->Latest.Primitives.size(); ++Index)
			{
				const FDrawPrimitive& Primitive = Part->List->Latest.Primitives[Index];
				if (Primitive.BlendKey == FFieldMenuShade::BlendKey || Primitive.BlendKey == FFieldMenuShade::GearShopBlendKey)
				{
					Grey = std::max(Grey, int32{Primitive.Corners[0].Color.R});
				}
			}
		}
		return Grey;
	}
}

TEST_CASE("The first screen's picture stands as it was while a menu is open on the second", "[SecondScreen][Display][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	Testing::FTwoScreens Game(*Disc);
	Game.Walk(ForestMap);
	Game.Show(60);
	const FDisplayFrame Before = Game.First;
	REQUIRE(RequestMenu(Game.Run->Loop(), 0, 0));
	for (int32 Frame = 0; Game.Run->Menus().Running() == nullptr || LayerOf<FDisplayPicture>(Game.First, 0) == nullptr; ++Frame)
	{
		REQUIRE(Frame < 60);
		Game.Show();
		CHECK(GreyOver(Game.First) == 0);
	}
	const FDisplayPicture Still = *LayerOf<FDisplayPicture>(Game.First, 0);
	CHECK(Still.bStill);
	// The console's own view is rounded, and stands as much as a few units beside the one shown.
	CHECK(Moved(PlacesIn(Before), PlacesIn(ShownIn(Still))) < 0.01f);
	Game.Show(60);
	REQUIRE(LayerOf<FDisplayPicture>(Game.First, 0) != nullptr);
	CHECK(LayerOf<FDisplayPicture>(Game.First, 0)->Picture == Still.Picture);
}

TEST_CASE("A chapter's card stays over the first screen's picture under a menu on the second", "[SecondScreen][Display][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const bool bBelow = GENERATE(true, false);
	Testing::FTwoScreens Game(*Disc, {}, bBelow);
	Game.Walk(ForestMap);
	Game.Show(300);
	const std::size_t Plain = Game.First.Layers.size();
	ShowChapterCard(*Game.Run->Session(), 1);
	Game.Show(60);
	REQUIRE(Game.Run->Session()->ChapterCard().Level() > 0);
	REQUIRE(Game.First.Layers.size() == Plain + 1);
	const FDisplayListPart* const Card = LayerOf<FDisplayListPart>(Game.First, Plain);
	REQUIRE(Card != nullptr);
	const std::size_t Letters = Card->List->Latest.Primitives.size();
	const FScreenSize Room = Card->List->Screen;
	REQUIRE(RequestMenu(Game.Run->Loop(), 0, 0));
	Game.ShowUntil(2, [&] { return LayerOf<FDisplayPicture>(Game.First, 0) != nullptr; });
	REQUIRE(Game.Run->Session()->ChapterCard().Level() > 0);
	const FDisplayListPart* const Over = LayerOf<FDisplayListPart>(Game.First, 1);
	// One display shows its menu there, as it did before there were two.
	CHECK((Over != nullptr && Over->List->Screen == Room && Over->List->Latest.Primitives.size() == Letters) == bBelow);
}

TEST_CASE("The gear shop's gear takes the first screen's picture from the dark and gives it back there", "[SecondScreen][Display][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	Testing::FTwoScreens Game(*Disc);
	Game.Walk(ForestMap);
	MakeFullState(Game.Run->Session()->Game());
	REQUIRE(RequestMenu(Game.Run->Loop(), GearShopMenu, 1));
	int32 Last = 0;
	int32 Steps = 0;
	Game.ShowUntil(5, [&]
	{
		const int32 Grey = GreyOver(Game.First);
		CHECK((Game.Run->Menus().Running() != nullptr || Grey - Last <= FFieldMenuShade::GreyPerLevel));
		Steps += Grey > Last ? 1 : 0;
		Last = Game.Run->Menus().Running() != nullptr ? Last : Grey;
		return Game.Run->Menus().Running() != nullptr;
	});
	CHECK(Steps >= 30);
	CHECK(Last >= 30 * FFieldMenuShade::GreyPerLevel);
}

TEST_CASE("The first screen is never without a picture on the way to the world map", "[SecondScreen][Display][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const bool bBelow = GENERATE(true, false);
	Testing::FTwoScreens Game(*Disc, {}, bBelow);
	Game.Walk(ForestMap);
	REQUIRE(RequestWorldMap(Game.Run->Loop(), Game.Run->Session()->Game(), 0x401, 6, 0x800, 1));
	int32 Empty = 0;
	int32 Fading = 0;
	int32 WithField = 0;
	Game.ShowUntil(20, [&]
	{
		Empty += Game.First.Layers.empty() ? 1 : 0;
		const FWorldMapProgram* const Map = Game.Run->Loop()->WorldMap();
		if (Map != nullptr && Map->ScreenFade().Picture == FWorldMapScreenFade::EPicture::ScreenBefore)
		{
			++Fading;
			WithField += Game.First.Layers.size() > 1 ? 1 : 0;
		}
		return Map != nullptr && Map->ScreenFade().Picture == FWorldMapScreenFade::EPicture::None && Map->LatestFrame() != nullptr;
	});
	REQUIRE(Fading > 30);
	CHECK((Empty == 0) == bBelow);
	CHECK((WithField == Fading) == bBelow);
}
