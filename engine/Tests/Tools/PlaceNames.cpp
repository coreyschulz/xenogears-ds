// Finds the place each field map is part of, and prints it as the rows of the table the second screen names them by
// (Private/SecondScreen/PlaceNames.cpp). The game keeps no such thing: Support/PlaceSurvey.cpp says how it is found.
//
//   WeltallPlaceNames                      the table's rows
//   WeltallPlaceNames maps [FIRST [LAST]]  each map with the names it has, how it came by them, where its ways out lead and
//                                          the first it has to say, to judge them by
//   WeltallPlaceNames ways                 every way out that leads from one place to another
//
// The disc is the checkout's first, in its Games folder. Names are printed for whoever judges them; the table has numbers alone.

#include "Field/FieldMap.h"
#include "Game/ChapterTitles.h"
#include "Media/DiscIdentification.h"
#include "Media/GameFileIndex.h"
#include "Media/GameLibrary.h"
#include "SecondScreen/PlaceNames.h"
#include "Support/PlaceSurvey.h"
#include "Text/MesCharacters.h"
#include "Text/MesText.h"
#include "Text/MessageTable.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>

using namespace Weltall;
using namespace Weltall::Testing;

namespace
{
	int Fail(const std::string& Why)
	{
		std::fprintf(stderr, "%s\n", Why.c_str());
		return 1;
	}

	const char* NameOf(EPlaceText Text)
	{
		constexpr const char* Names[] = {"None", "World", "Atlas", "Chapter", "City"};
		return Names[static_cast<std::size_t>(Text)];
	}

	const char* NameOf(EPlaceClue Clue)
	{
		constexpr const char* Names[] = {"", "from the world map", "by its ways", "by its number", "by hand"};
		return Names[static_cast<std::size_t>(Clue)];
	}

	std::string StoryText(int16 Value)
	{
		return Value == FPlaceRow::End ? "End" : std::to_string(Value);
	}

	FPlaceRow RowOf(int32 Map, const FSurveyedPlace& Place)
	{
		return {static_cast<int16>(Map), static_cast<int16>(Map), Place.From, Place.Until, Place.Text, Place.Name};
	}

	void PrintRows(const FPlaceSurvey& Survey)
	{
		for (const FPlaceRow& Row : Survey.Rows())
		{
			std::printf("\t\t\t{%d, %d, %d, %s, %s, %d},\n", Row.First, Row.Last, Row.From, StoryText(Row.Until).c_str(), NameOf(Row.Text), Row.Name);
		}
	}

	/** The first the map has to say, on one line. */
	std::string FirstWords(const FIso9660& Disc, const FGameFileIndex& Index, int32 Map)
	{
		constexpr std::size_t Most = 160;
		const auto Bytes = LoadFieldMapMessages(Disc.Image(), Index, Map);
		const auto Messages = Bytes ? FMessageTable::Parse(*Bytes) : Bytes.Error();
		std::string Words;
		for (int32 Message = 0; Messages && Message < Messages->Count() && Words.size() < Most; ++Message)
		{
			Words += (Words.empty() ? "" : " | ") + MesTextOfCodes(Messages->String(Message), FMesCharacters::Font());
		}
		std::ranges::replace(Words, '\n', ' ');
		return Words.substr(0, Most);
	}

	void PrintMaps(const FPlaceSurvey& Survey, const FPlaceNames& Names, const FIso9660& Disc, const FGameFileIndex& Index, int32 First, int32 Last)
	{
		for (int32 Map = std::max(First, 0); Map <= std::min(Last, FieldMapCount - 1); ++Map)
		{
			std::printf("%d", Map);
			for (const FSurveyedPlace& Place : Survey.Places[static_cast<std::size_t>(Map)])
			{
				const std::string Name(Names.Of(RowOf(Map, Place)));
				std::printf("  [%s-%s %s%s%s]", StoryText(Place.From).c_str(), StoryText(Place.Until).c_str(), Place.IsNamed() ? Name.c_str() : "-",
					Place.IsNamed() ? ", " : "", NameOf(Place.Clue));
			}
			std::printf("  to");
			for (const int16 Way : Survey.Ways[static_cast<std::size_t>(Map)])
			{
				std::printf(" %d", Way);
			}
			std::printf("\n\t%s\n", FirstWords(Disc, Index, Map).c_str());
		}
	}

	void PrintWays(const FPlaceSurvey& Survey, const FPlaceNames& Names)
	{
		for (int32 Map = 0; Map < FieldMapCount; ++Map)
		{
			for (const int16 Way : Survey.Ways[static_cast<std::size_t>(Map)])
			{
				for (const FSurveyedPlace& Here : Survey.Places[static_cast<std::size_t>(Map)])
				{
					for (const FSurveyedPlace& There : Survey.Places[static_cast<std::size_t>(Way)])
					{
						if (There.IsSame(Here) || std::max(Here.From, There.From) >= std::min(Here.Until, There.Until))
						{
							continue;
						}
						std::printf("%d (%s) to %d (%s), story %s to %s\n", Map, std::string(Names.Of(RowOf(Map, Here))).c_str(), Way,
							std::string(Names.Of(RowOf(Way, There))).c_str(), StoryText(std::max(Here.From, There.From)).c_str(),
							StoryText(std::min(Here.Until, There.Until)).c_str());
					}
				}
			}
		}
	}
}

int main(int ArgumentCount, char** Arguments)
{
	const std::string_view What = ArgumentCount > 1 ? Arguments[1] : "rows";
	if (What != "rows" && What != "maps" && What != "ways")
	{
		return Fail("usage: WeltallPlaceNames [maps [FIRST [LAST]] | ways]");
	}
	const FGameLibrary Library = FGameLibrary::Scan(std::filesystem::path(WELTALL_GAMES_DIR));
	const FIso9660* Disc = Library.Find(EDiscRelease::UsaDisc1);
	if (Disc == nullptr)
	{
		return Fail("the first disc is not in the Games folder");
	}
	const auto Index = FGameFileIndex::ReadFrom(*Disc);
	if (!Index)
	{
		return Fail(Index.Error().Message);
	}
	const auto Survey = SurveyPlaces(*Disc);
	if (!Survey)
	{
		return Fail(Survey.Error().Message);
	}
	const auto Chapters = FChapterTitles::Read(Disc->Image(), *Index);
	if (!Chapters)
	{
		return Fail(Chapters.Error().Message);
	}
	FPlaceNames Names;
	Names.Read(Disc->Image(), *Index, FMesCharacters::Font(), *Chapters);
	if (What == "maps")
	{
		const int32 First = ArgumentCount > 2 ? std::atoi(Arguments[2]) : 0;
		PrintMaps(*Survey, Names, *Disc, *Index, First, ArgumentCount > 3 ? std::atoi(Arguments[3]) : ArgumentCount > 2 ? First : FieldMapCount - 1);
	}
	else if (What == "ways")
	{
		PrintWays(*Survey, Names);
	}
	else
	{
		PrintRows(*Survey);
	}
	return 0;
}
