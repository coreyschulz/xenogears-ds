#include "SecondScreen/PlaceNames.h"

#include "Field/FieldMap.h"
#include "Game/ChapterTitles.h"
#include "Game/GameSession.h"
#include "Media/DiscAssets.h"
#include "Media/GameFileIndex.h"
#include "Support/GameDiscs.h"
#include "Support/GameLoopSession.h"
#include "Support/GameText.h"
#include "Support/PlaceSurvey.h"
#include "Support/PortStory.h"
#include "Text/MesCharacters.h"
#include "Text/MessageOverrides.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

using namespace Weltall;

namespace
{
	FPlaceNames NamesOf(const FIso9660& Disc)
	{
		const auto Index = FGameFileIndex::ReadFrom(Disc);
		REQUIRE(Index);
		const auto Chapters = FChapterTitles::Read(Disc.Image(), *Index);
		REQUIRE(Chapters);
		const FMesResident Text = Testing::LoadMesResident(Disc);
		FPlaceNames Names;
		Names.Read(Disc.Image(), *Index, FMesCharacters::Of(Text.Font.Encoding()), *Chapters);
		return Names;
	}

	/** The second disc has neither the city that is seen from above nor what its messages name. */
	bool IsLeftOut(const FPlaceRow& Row, const FIso9660& Disc)
	{
		const auto Index = FGameFileIndex::ReadFrom(Disc);
		REQUIRE(Index);
		return Row.Text == EPlaceText::City && !LoadFieldMapMessages(Disc.Image(), *Index, Row.First);
	}

	/** Each row of the table has a name on the disc, written as one line of words. */
	void CheckNames(const FIso9660& Disc)
	{
		const FPlaceNames Names = NamesOf(Disc);
		for (const FPlaceRow& Row : FPlaceNames::Rows())
		{
			if (IsLeftOut(Row, Disc))
			{
				continue;
			}
			const std::string Name(Names.Of(Row));
			INFO("field maps " << Row.First << " to " << Row.Last << " from " << Row.From << ": " << Name);
			REQUIRE_FALSE(Name.empty());
			CHECK(Name.front() != ' ');
			CHECK(Name.back() != ' ');
			CHECK(Name.find_first_of("{}\n") == std::string::npos);
			CHECK(Name.find("  ") == std::string::npos);
		}
	}
}

TEST_CASE("The places' table is what the disc's world map and scripts tell", "[SecondScreen][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const auto Survey = Testing::SurveyPlaces(*Disc);
	REQUIRE(Survey);
	const std::vector<FPlaceRow> Rows = Survey->Rows();
	CHECK(std::ranges::equal(Rows, FPlaceNames::Rows()));
}

TEST_CASE("The places' table gives a field map one place at a time", "[SecondScreen]")
{
	std::map<int32, int32> Until;
	for (const FPlaceRow& Row : FPlaceNames::Rows())
	{
		INFO("field maps " << Row.First << " to " << Row.Last << " from " << Row.From);
		CHECK(Row.Text != EPlaceText::None);
		CHECK((Row.First >= 0 && Row.First <= Row.Last && Row.Last < FieldMapCount));
		CHECK((Row.From >= 0 && Row.From < Row.Until));
		for (int32 Map = Row.First; Map <= Row.Last; ++Map)
		{
			CHECK((!Until.contains(Map) || Until[Map] <= Row.From));
			CHECK_FALSE(FPlaceNames::IsShared(Map));
			Until[Map] = Row.Until;
		}
	}
}

TEST_CASE("Every place has its name on the USA release's discs", "[SecondScreen][Content]")
{
	SECTION("the first")
	{
		REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
		CheckNames(*Disc);
	}
	SECTION("the second")
	{
		REQUIRE_DISC(Disc, EDiscRelease::UsaDisc2);
		CheckNames(*Disc);
	}
}

TEST_CASE("Every place has its name on the undub's discs", "[SecondScreen][Content]")
{
	SECTION("the first")
	{
		REQUIRE_DISC(Disc, EDiscRelease::UndubDisc1);
		CheckNames(*Disc);
	}
	SECTION("the second")
	{
		REQUIRE_DISC(Disc, EDiscRelease::UndubDisc2);
		CheckNames(*Disc);
	}
}

TEST_CASE("Every place has its name on the Japanese release's discs", "[SecondScreen][Content][Japanese]")
{
	SECTION("the first")
	{
		REQUIRE_DISC(Disc, EDiscRelease::JapanDisc1);
		CheckNames(*Disc);
	}
	SECTION("the second")
	{
		REQUIRE_DISC(Disc, EDiscRelease::JapanDisc2);
		CheckNames(*Disc);
	}
}

TEST_CASE("Every place has its name on the translations' discs", "[SecondScreen][Content][Mods]")
{
	struct FTranslation
	{
		const char* Language;
		const FIso9660* (*Find)(EDiscRelease);
	};
	constexpr std::array<FTranslation, 6> Translations = {{{"French", &Testing::FindPatchedDisc}, {"Italian", &Testing::FindItalianDisc},
		{"Italian, the commands Japanese", &Testing::FindItalianJapaneseCommandsDisc}, {"Brazilian", &Testing::FindBrazilianDisc},
		{"Russian", &Testing::FindRussianDisc}, {"German", &Testing::FindGermanDisc}}};
	int32 Found = 0;
	for (const FTranslation& Translation : Translations)
	{
		for (const EDiscRelease Release : {EDiscRelease::UsaDisc1, EDiscRelease::UsaDisc2})
		{
			if (const FIso9660* const Disc = Translation.Find(Release))
			{
				INFO(Translation.Language << ", disc " << int32{DiscNumberOfRelease(Release)});
				CheckNames(*Disc);
				++Found;
			}
		}
	}
	if (Found == 0)
	{
		WARN("no translation's disc found (WELTALL_PATCHED_GAMES and its like)");
	}
}

TEST_CASE("Both discs have the same names", "[SecondScreen][Content]")
{
	REQUIRE_DISC(First, EDiscRelease::UsaDisc1);
	REQUIRE_DISC(Second, EDiscRelease::UsaDisc2);
	const FPlaceNames Names = NamesOf(*First);
	const FPlaceNames Others = NamesOf(*Second);
	CHECK(std::ranges::all_of(FPlaceNames::Rows(), [&](const FPlaceRow& Row) { return IsLeftOut(Row, *Second) || Names.Of(Row) == Others.Of(Row); }));
}

TEST_CASE("A field map outside the places' table has no name", "[SecondScreen]")
{
	const FPlaceNames Unread;
	for (const FPlaceRow& Row : FPlaceNames::Rows())
	{
		CHECK(Unread.Of(Row).empty());
	}
	CHECK(Unread.OfWorldMap(1).empty());
	for (const int32 Map : {-1, 0, 490, 505, 728, FieldMapCount, 1023, 0x7FFF})
	{
		for (const int32 Story : {0, 100, 200, 300, 0x7FFF})
		{
			INFO("field map " << Map << " at " << Story);
			CHECK(FPlaceNames::Find(Map, Story) == nullptr);
		}
	}
	CHECK(FPlaceNames::Find(1, -1) == nullptr);
	CHECK_FALSE(FPlaceNames::IsShared(1));
	CHECK(FPlaceNames::IsShared(238));
}

TEST_CASE("A field map's place follows the story", "[SecondScreen]")
{
	const auto Name = [](int32 Map, int32 Story)
	{
		const FPlaceRow* const Row = FPlaceNames::Find(Map, Story);
		return Row != nullptr ? int32{Row->Name} : -1;
	};
	// Named from the start, and in every room.
	CHECK(Name(1, 0) == 1);
	CHECK(Name(14, 23) == 1);
	// Not before the player has been told the name.
	CHECK(Name(302, 53) == -1);
	CHECK(Name(302, 54) == 25);
	CHECK(Name(312, 140) == -1);
	CHECK(Name(312, 141) == 14);
	// Under another name from an event on.
	CHECK(Name(483, 197) == 10);
	CHECK(Name(483, 198) == 38);
	CHECK(Name(494, 197) == 26);
	CHECK(Name(494, 198) == 27);
	CHECK(Name(702, 309) == 30);
	CHECK(Name(702, 310) == 31);
	// Gone, its maps the stage of other scenes.
	CHECK(Name(101, 236) == 11);
	CHECK(Name(101, 237) == -1);
	CHECK(Name(18, 303) == -1);
	CHECK(Name(18, 330) == 3);
}

TEST_CASE("The places' names are the player's where they replace the disc's", "[SecondScreen][Content][Assets]")
{
	REQUIRE_DISC(Original, EDiscRelease::UsaDisc1);
	const FIso9660 Disc(*Original);
	const auto Index = FGameFileIndex::ReadFrom(Disc);
	REQUIRE(Index);
	const auto Store = FDiscAssetStore::Open(std::filesystem::temp_directory_path() / "WeltallPlaceNames", "usa.disc1", Disc.Image(), *Index);
	REQUIRE(Store);
	const std::array<FMessageFile, 1> Files = {{{"mine.txt", "message worldmap/0/1\n{\nMy village\n}\nmessage field/306/25\n{\nMy\nship\n}\nmessage chapters/12\n{\nMy cave\n}\n"}}};
	std::vector<std::string> Reports;
	(*Store)->SetMessages(FMessageOverrides::Parse(Files, FMesCharacters::Font(), [&Reports](const std::string& Line) { Reports.push_back(Line); }));
	(*Store)->SetEnabled(true);
	Disc.Image().SetAssetStore(*Store);
	const FPlaceNames Names = NamesOf(Disc);
	CHECK(Names.OfWorldMap(1) == "My village");
	CHECK(Names.Of(*FPlaceNames::Find(1, 0)) == "My village");
	CHECK(Names.Of(*FPlaceNames::Find(302, 100)) == "My ship");
	CHECK(Names.Of(*FPlaceNames::Find(64, 48)) == "My cave");
	CHECK(Names.OfWorldMap(2) == NamesOf(*Original).OfWorldMap(2));
	CHECK(Reports.empty());
}

TEST_CASE("A game's places are named as its story stands, a map of the port's own as the one it is made over", "[SecondScreen][Content]")
{
	REQUIRE_DISC(Disc, EDiscRelease::UsaDisc1);
	const auto Game = Testing::FGameLoopSession::Start(*Disc);
	REQUIRE(Game);
	FGameSession& Session = *Game->Session;
	FPlaceNames Names;
	Names.Read(Session);
	Session.Game().SetSavedEventVariable(0, 197);
	const std::string Before(Names.OfFieldMap(Session, 494));
	CHECK(Before == Names.OfWorldMap(26));
	Session.Game().SetSavedEventVariable(0, 198);
	CHECK(Names.OfFieldMap(Session, 494) == Names.OfWorldMap(27));
	CHECK(Names.OfFieldMap(Session, 494) != Before);
	CHECK(Names.OfFieldMap(Session, 0).empty());

	// The example's room lies over a map that has a name while the story stands before its second disc.
	Session.Game().SetSavedEventVariable(0, 200);
	CHECK(Names.OfFieldMap(Session, 732).empty());
	Session.SetStory(&Testing::PortStory());
	Session.Game().SetStoryMode(EStoryMode::Expanded);
	CHECK(Names.OfFieldMap(Session, 732) == Names.OfFieldMap(Session, 382));
	CHECK_FALSE(Names.OfFieldMap(Session, 732).empty());
}
