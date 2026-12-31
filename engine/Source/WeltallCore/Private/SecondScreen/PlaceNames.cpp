#include "SecondScreen/PlaceNames.h"

#include "Field/FieldMap.h"
#include "Field/FieldMapStory.h"
#include "Game/ChapterTitles.h"
#include "Game/GameSession.h"
#include "Text/MesCharacters.h"
#include "Text/MesText.h"
#include "Text/MessageOverrides.h"
#include "Text/MessageTable.h"
#include "Text/MessageTableIds.h"
#include "WorldMap/WorldMapScene.h"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

namespace Weltall
{
	namespace
	{
		constexpr int16 End = FPlaceRow::End;
		constexpr EPlaceText World = EPlaceText::WorldMap;
		constexpr EPlaceText Atlas = EPlaceText::Atlas;
		constexpr EPlaceText Chapter = EPlaceText::Chapter;
		constexpr EPlaceText City = EPlaceText::City;

		/** The field map whose messages are the atlas; both discs have it. */
		constexpr int32 AtlasMap = 306;
		/** The one that shows the city whose dock is named there alone; the second disc has neither. */
		constexpr int32 CityMap = 94;
		/** Every scene of the world map has the same names: the first one's are read. */
		constexpr int32 WorldMapGroup = 0;

		/** As WeltallPlaceNames prints it (Tests/Tools/PlaceNames.cpp), which says how each map came by its place. */
		constexpr auto PlaceTable = std::to_array<FPlaceRow>({
			{1, 14, 0, End, World, 1},
			{15, 16, 0, End, World, 2},
			{17, 21, 0, 303, World, 3},
			{17, 21, 330, End, World, 3},
			{22, 26, 0, End, World, 4},
			{29, 40, 0, End, World, 6},
			{43, 45, 0, End, World, 6},
			{46, 48, 0, End, World, 36},
			{51, 52, 0, End, World, 36},
			{64, 72, 48, End, Chapter, 12},
			{74, 84, 0, End, World, 9},
			{85, 95, 0, End, World, 10},
			{96, 96, 0, End, City, 9},
			{97, 100, 0, End, World, 10},
			{101, 160, 0, 237, World, 11},
			{162, 171, 0, 237, World, 11},
			{187, 187, 54, End, Atlas, 25},
			{194, 228, 0, End, World, 12},
			{230, 237, 0, End, World, 12},
			{239, 242, 0, End, World, 12},
			{244, 244, 0, End, World, 12},
			{247, 247, 0, End, World, 12},
			{250, 259, 0, End, World, 12},
			{260, 269, 0, End, World, 13},
			{275, 275, 54, End, Atlas, 25},
			{282, 282, 54, 90, Atlas, 25},
			{282, 282, 91, End, Atlas, 25},
			{283, 293, 54, End, Atlas, 25},
			{295, 307, 54, End, Atlas, 25},
			{312, 320, 141, End, World, 14},
			{326, 331, 0, End, World, 15},
			{333, 338, 154, End, Chapter, 36},
			{339, 360, 0, End, World, 16},
			{361, 365, 0, 237, World, 17},
			{367, 380, 0, 237, World, 17},
			{382, 387, 0, 237, World, 17},
			{391, 399, 0, End, World, 19},
			{402, 404, 0, End, World, 19},
			{405, 420, 0, End, World, 18},
			{422, 422, 0, End, World, 18},
			{423, 473, 0, End, World, 29},
			{474, 477, 0, End, World, 10},
			{478, 488, 0, 198, World, 10},
			{478, 488, 198, End, World, 38},
			{491, 492, 0, 198, World, 10},
			{491, 492, 198, End, World, 38},
			{493, 493, 0, End, World, 10},
			{494, 495, 0, 198, World, 26},
			{494, 495, 198, End, World, 27},
			{508, 510, 209, 240, Atlas, 15},
			{512, 514, 209, 240, Atlas, 15},
			{516, 516, 209, 240, Atlas, 15},
			{518, 554, 209, 240, Atlas, 15},
			{555, 578, 222, End, Chapter, 51},
			{580, 590, 222, End, Chapter, 51},
			{591, 607, 209, 240, Atlas, 15},
			{614, 616, 252, End, World, 20},
			{620, 626, 0, End, World, 28},
			{628, 638, 0, End, World, 32},
			{639, 651, 0, End, World, 33},
			{652, 656, 0, End, World, 25},
			{657, 657, 0, End, World, 35},
			{684, 684, 0, End, World, 1},
			{685, 701, 0, End, Atlas, 16},
			{702, 718, 0, 310, World, 30},
			{702, 718, 310, End, World, 31},
		});

		/** One that only sends the party on to others, and the table of a game that is played at many. */
		constexpr std::array<int32, 2> SharedMaps = {238, 321};

		/** The buttons' glyphs, by their marks (MesText.h): some translations' fonts have letters there, which the marks' characters are drawn as. */
		constexpr std::array<std::pair<std::string_view, std::string_view>, 4> ButtonGlyphs = {{{"{Circle}", "○"}, {"{Square}", "□"}, {"{Triangle}", "△"}, {"{Cross}", "×"}}};

		constexpr std::string_view WideSpace = "　";

		/** Whether a mark stands for a glyph nobody has a character for: its code alone. */
		bool IsBareGlyph(std::string_view Mark)
		{
			return Mark.size() > 2 && Mark.substr(1, Mark.size() - 2).find_first_not_of("0123456789ABCDEF") == std::string_view::npos;
		}

		/** A message as words on one line, without what sets it in its window and times it; none where a glyph of it cannot be written. */
		std::string WordsOf(std::span<const uint8> Codes, const FMesCharacters& Characters)
		{
			const std::string Text = MesTextOfCodes(Codes, Characters);
			std::string Words;
			for (std::string_view Left = Text; !Left.empty();)
			{
				std::string_view Next = Left.substr(0, 1);
				std::string_view Written = Next;
				if (Left.front() == '{')
				{
					Next = Left.substr(0, std::min(Left.find('}'), Left.size() - 1) + 1);
					const auto Button = std::ranges::find(ButtonGlyphs, Next, &std::pair<std::string_view, std::string_view>::first);
					if (Button == ButtonGlyphs.end() && IsBareGlyph(Next))
					{
						return {};
					}
					Written = Button != ButtonGlyphs.end() ? Button->second : std::string_view();
				}
				else if (Left.starts_with(WideSpace))
				{
					Next = WideSpace;
					Written = " ";
				}
				Left.remove_prefix(Next.size());
				if (Written != " " && Written != "\n")
				{
					Words += Written;
				}
				else if (!Words.empty() && Words.back() != ' ')
				{
					Words += ' ';
				}
			}
			while (!Words.empty() && Words.back() == ' ')
			{
				Words.pop_back();
			}
			return Words;
		}

		std::vector<std::string> WordsOf(const TResult<std::vector<uint8>>& Bytes, const FMesCharacters& Characters)
		{
			std::vector<std::string> Words;
			const TResult<FMessageTable> Messages = Bytes ? FMessageTable::Parse(*Bytes) : Bytes.Error();
			for (int32 Message = 0; Messages && Message < Messages->Count(); ++Message)
			{
				Words.push_back(WordsOf(Messages->String(Message), Characters));
			}
			return Words;
		}

		std::string_view At(const std::vector<std::string>& Words, int32 Index)
		{
			return Index >= 0 && static_cast<std::size_t>(Index) < Words.size() ? std::string_view(Words[static_cast<std::size_t>(Index)]) : std::string_view();
		}
	}

	std::string PlaceWords(std::span<const uint8> Message, const FMesCharacters& Characters)
	{
		const std::string Text = MesTextOfCodes(Message, Characters);
		return Text.find("{close") == std::string::npos && Text.find("{auto") == std::string::npos ? WordsOf(Message, Characters) : std::string();
	}

	void FPlaceNames::Read(const FGameSession& Session)
	{
		Read(Session.Image(), Session.Index(), FMesCharacters::Of(Session.Text().Font.Encoding()), Session.Chapters());
	}

	void FPlaceNames::Read(const FCdImage& Image, const FGameFileIndex& Index, const FMesCharacters& Characters, const FChapterTitles& Titles)
	{
		TResult<std::vector<uint8>> Places = ReadWorldMapMessages(Image, Index, WorldMapGroup);
		if (Places)
		{
			if (std::optional<FAppliedMessages> Applied = ApplyMessageOverrides(Image, MessageTables::WorldMap(WorldMapGroup), *Places, EMessageWindows::Program))
			{
				Places = std::move(Applied->Table);
			}
		}
		WorldMap = WordsOf(Places, Characters);
		Atlas = WordsOf(LoadFieldMapMessages(Image, Index, AtlasMap), Characters);
		City = WordsOf(LoadFieldMapMessages(Image, Index, CityMap), Characters);
		Chapters.clear();
		for (const FChapter& Of : Titles.Chapters())
		{
			Chapters.resize(std::max(Chapters.size(), static_cast<std::size_t>(Of.Number) + 1));
			Chapters[static_cast<std::size_t>(Of.Number)] = Of.Title;
		}
	}

	std::string_view FPlaceNames::OfFieldMap(const FGameSession& Session, int32 Map) const
	{
		if (Map >= FieldMapCount)
		{
			// One of the port's own is made over a disc's, whose place it is at.
			Map = FieldMapReadFrom(Map, {Session.Story(), Session.Settings().Fixes.Field, Session.Game().StoryMode() == EStoryMode::Expanded});
		}
		const FPlaceRow* const Row = Find(Map, Session.Game().SavedEventVariable(0));
		return Row != nullptr ? Of(*Row) : std::string_view();
	}

	std::string_view FPlaceNames::OfWorldMap(int32 Message) const
	{
		return At(WorldMap, Message);
	}

	std::string_view FPlaceNames::Of(const FPlaceRow& Row) const
	{
		switch (Row.Text)
		{
		case EPlaceText::WorldMap:
			return At(WorldMap, Row.Name);
		case EPlaceText::Atlas:
			return At(Atlas, Row.Name);
		case EPlaceText::Chapter:
			return At(Chapters, Row.Name);
		case EPlaceText::City:
			return At(City, Row.Name);
		case EPlaceText::None:
			break;
		}
		return {};
	}

	std::span<const FPlaceRow> FPlaceNames::Rows()
	{
		return PlaceTable;
	}

	const FPlaceRow* FPlaceNames::Find(int32 Map, int32 Story)
	{
		const auto Row = std::ranges::find_if(PlaceTable, [Map, Story](const FPlaceRow& Of) { return Map >= Of.First && Map <= Of.Last && Story >= Of.From && Story < Of.Until; });
		return Row != PlaceTable.end() ? &*Row : nullptr;
	}

	bool FPlaceNames::IsShared(int32 Map)
	{
		return std::ranges::find(SharedMaps, Map) != SharedMaps.end();
	}
}
