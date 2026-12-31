#include "Support/PlaceSurvey.h"

#include "Field/EventScripts.h"
#include "Media/DiscIdentification.h"
#include "Media/GameFileIndex.h"
#include "Media/Iso9660.h"
#include "SecondScreen/FieldMarks.h"
#include "Text/MesText.h"
#include "Text/MessageTable.h"
#include "WorldMap/WorldMapScene.h"
#include "WorldMap/WorldMapTables.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

namespace Weltall::Testing
{
	namespace
	{
		constexpr int16 End = FPlaceRow::End;
		constexpr EPlaceText None = EPlaceText::None;
		constexpr EPlaceText World = EPlaceText::WorldMap;
		constexpr EPlaceText Atlas = EPlaceText::Atlas;
		constexpr EPlaceText Chapter = EPlaceText::Chapter;
		constexpr EPlaceText City = EPlaceText::City;

		/** Maps the world map does not lead to or has no name for, and maps of no place that lie between several: no place is followed into them. */
		constexpr FPlaceRow Closed[] = {
			// Films, dreams, the ways between places and a game of cards that is played at many.
			{0, 0, 0, End, None, 0},
			{172, 172, 0, End, None, 0},
			{178, 178, 0, End, None, 0},
			{238, 238, 0, End, None, 0},
			{308, 308, 0, End, None, 0},
			{321, 321, 0, End, None, 0},
			{496, 496, 0, End, None, 0},
			{719, 729, 0, End, None, 0},
			// The dock at the end of a road, which the world map calls the road, and the city it is by the dock.
			{96, 96, 0, End, City, 9},
			// The party's own ship, which docks at others.
			{187, 187, 0, End, Atlas, 25},
			{275, 275, 0, End, Atlas, 25},
			{282, 293, 0, End, Atlas, 25},
			{295, 307, 0, End, Atlas, 25},
			// A shelter whose name the world map writes as one word, and the atlas as two.
			{685, 701, 0, End, Atlas, 16},
			// Places the story alone leads to: one the atlas names, and three whose chapter bears their name.
			{508, 510, 0, End, Atlas, 15},
			{512, 514, 0, End, Atlas, 15},
			{516, 516, 0, End, Atlas, 15},
			{518, 554, 0, End, Atlas, 15},
			{591, 607, 0, End, Atlas, 15},
			{64, 72, 0, End, Chapter, 12},
			{333, 338, 0, End, Chapter, 36},
			{555, 590, 0, End, Chapter, 51},
		};

		/** What the rest gets wrong or misses, by what is shown and said on the maps, laid over it in this order. */
		constexpr FPlaceRow Corrections[] = {
			// A house on the way to the first place, which the world map names and has nobody enter: only its telescope tells which it is.
			{17, 21, 0, End, World, 3},
			// Maps no way of the player's leads to.
			{25, 26, 0, End, World, 4},
			{46, 46, 0, End, World, 36},
			{260, 269, 0, End, World, 13},
			{422, 422, 0, End, World, 18},
			{493, 493, 0, End, World, 10},
			{620, 626, 0, End, World, 28},
			{652, 656, 0, End, World, 25},
			{657, 657, 0, End, World, 35},
			{718, 718, 0, End, World, 31},
			// Places that are something else before the world map has their name.
			{478, 492, 0, 198, World, 10},
			{702, 718, 0, 310, World, 30},
			// Scenes elsewhere, on maps that stand among a place's own.
			{41, 42, 0, End, None, 0},
			{49, 50, 0, End, None, 0},
			{161, 161, 0, End, None, 0},
			{229, 229, 0, End, None, 0},
			{243, 243, 0, End, None, 0},
			{245, 246, 0, End, None, 0},
			{248, 249, 0, End, None, 0},
			{276, 281, 0, End, None, 0},
			{294, 294, 0, End, None, 0},
			{323, 323, 0, End, None, 0},
			{366, 366, 0, End, None, 0},
			{381, 381, 0, End, None, 0},
			{400, 401, 0, End, None, 0},
			{489, 490, 0, End, None, 0},
			{511, 511, 0, End, None, 0},
			{515, 515, 0, End, None, 0},
			{517, 517, 0, End, None, 0},
			{579, 579, 0, End, None, 0},
			// Names the player has not been told yet, a chapter's title among them until it begins.
			{64, 72, 0, 48, None, 0},
			{187, 187, 0, 54, None, 0},
			{275, 307, 0, 54, None, 0},
			{312, 320, 0, 141, None, 0},
			{333, 338, 0, 154, None, 0},
			{508, 554, 0, 209, None, 0},
			{555, 590, 0, 222, None, 0},
			{591, 607, 0, 209, None, 0},
			{614, 616, 0, 252, None, 0},
			// A map that at one point does no more than lead on to a scene elsewhere.
			{282, 282, 90, 91, None, 0},
			// Places that are gone, or done with, whose maps serve scenes elsewhere.
			{17, 21, 303, 330, None, 0},
			{101, 171, 237, End, None, 0},
			{361, 387, 237, End, None, 0},
			{508, 554, 240, End, None, 0},
			{591, 607, 240, End, None, 0},
		};

		using FPlaces = std::array<FSurveyedPlace, FieldMapCount>;

		std::size_t At(int32 Index)
		{
			return static_cast<std::size_t>(Index);
		}

		bool IsFieldMap(int32 Map)
		{
			return Map >= 0 && Map < FieldMapCount;
		}

		/** What the disc says of the places without a word being read by anyone. */
		struct FDiscFacts
		{
			/** A map entered from the world map in an era, and its name there. */
			struct FEntered
			{
				int32 Era = 0;
				int16 Map = 0;
				uint8 Name = 0;
			};

			/** The story's values at which the world map's next era begins. */
			std::vector<uint16> Eras;
			/** In the eras' order. */
			std::vector<FEntered> Entered;
			/** By the map's number: the name of the place a way out to the world map leaves. */
			std::array<std::optional<uint8>, FieldMapCount> Left;
			std::array<std::vector<int16>, FieldMapCount> Ways;
			/** The world map's names: the first message of the same words for each, none for an empty one. */
			std::vector<std::optional<uint8>> Names;

			std::optional<uint8> NameOf(int32 Message) const
			{
				return Message >= 0 && At(Message) < Names.size() ? Names[At(Message)] : std::nullopt;
			}
		};

		std::optional<FError> ReadWorldMap(const FIso9660& Disc, const FGameFileIndex& Index, FDiscFacts& Facts)
		{
			const TResult<FWorldMapTables> Tables = FWorldMapTables::Read(Disc.Image(), Index, EDiscRelease::UsaDisc1);
			const TResult<std::vector<uint8>> Bytes = ReadWorldMapMessages(Disc.Image(), Index, 0);
			const TResult<FMessageTable> Messages = Bytes ? FMessageTable::Parse(*Bytes) : Bytes.Error();
			if (!Tables || !Messages)
			{
				return Tables ? Messages.Error() : Tables.Error();
			}
			Facts.Eras = Tables->EraThresholds;
			std::vector<std::string> Words;
			for (int32 Message = 0; Message < Messages->Count(); ++Message)
			{
				const std::string& Word = Words.emplace_back(MesTextOfCodes(Messages->String(Message)));
				const auto First = std::ranges::find(Words, Word);
				Facts.Names.push_back(Word.find_first_not_of(" \n") != std::string::npos ? std::optional(static_cast<uint8>(First - Words.begin())) : std::nullopt);
			}
			const auto Enter = [&Facts](int32 Era, const FWorldMapTrigger& Place)
			{
				if (const std::optional<uint8> Name = Facts.NameOf(Place.Name); Name && IsFieldMap(Place.Map))
				{
					Facts.Entered.push_back({Era, Place.Map, *Name});
				}
			};
			for (int32 Era = 0; Era < FWorldMapTables::EraCount; ++Era)
			{
				const TResult<FWorldMapScene> Scene = ReadWorldMapScene(Disc.Image(), Index, Tables->Scenes[At(Era + 1)]);
				if (!Scene)
				{
					return Scene.Error();
				}
				for (const std::optional<std::vector<FWorldMapTrigger>>& List : Scene->TriggerLists)
				{
					for (std::size_t Place = 0; List && Place < List->size(); ++Place)
					{
						Enter(Era, (*List)[Place]);
					}
				}
				Enter(Era, Tables->ThamesPlace);
				Enter(Era, Tables->ShevatPlace);
			}
			return std::nullopt;
		}

		std::optional<FError> ReadWays(const FIso9660& Disc, const FGameFileIndex& Index, FDiscFacts& Facts)
		{
			for (int32 Map = 0; Map < FieldMapCount; ++Map)
			{
				const TResult<FFieldArchive> Archive = LoadFieldArchive(Disc.Image(), Index, Map);
				const TResult<FEventScripts> Scripts = Archive ? FEventScripts::Parse(Archive->Section(EFieldSection::EventScripts)) : Archive.Error();
				if (!Scripts)
				{
					return MakeError("field map " + std::to_string(Map) + ": " + Scripts.Error().Message);
				}
				for (const FFieldMark& Mark : FindFieldMarks(*Scripts).Marks)
				{
					if (Mark.Kind == EFieldMark::WorldMap)
					{
						const std::optional<uint8> Name = Facts.NameOf(Mark.Entrance);
						Facts.Left[At(Map)] = Name ? Name : Facts.Left[At(Map)];
					}
					else if (Mark.Kind == EFieldMark::Exit && IsFieldMap(Mark.Map) && Mark.Map != Map)
					{
						Facts.Ways[At(Map)].push_back(static_cast<int16>(Mark.Map));
					}
				}
				std::ranges::sort(Facts.Ways[At(Map)]);
				const auto Twice = std::ranges::unique(Facts.Ways[At(Map)]);
				Facts.Ways[At(Map)].erase(Twice.begin(), Twice.end());
			}
			return std::nullopt;
		}

		/** The places of one of the world map's eras, before the corrections. */
		FPlaces PlacesInEra(const FDiscFacts& Facts, int32 Era)
		{
			FPlaces Places{};
			std::array<bool, FieldMapCount> bSettled{};
			for (const FPlaceRow& Row : Closed)
			{
				for (int32 Map = Row.First; Map <= Row.Last; ++Map)
				{
					Places[At(Map)] = {.Text = Row.Text, .Name = Row.Name, .Clue = Row.Text != None ? EPlaceClue::Hand : EPlaceClue::None};
					bSettled[At(Map)] = true;
				}
			}
			std::vector<int32> Front;
			const auto Settle = [&](int32 Map, uint8 Name, EPlaceClue Clue)
			{
				if (!bSettled[At(Map)])
				{
					Places[At(Map)] = {.Text = World, .Name = Name, .Clue = Clue};
					bSettled[At(Map)] = true;
					Front.push_back(Map);
				}
			};
			// What a place is called from now on until it gets another name; before it has any, the first it will have.
			for (std::size_t Entered = Facts.Entered.size(); Entered-- > 0;)
			{
				if (const FDiscFacts::FEntered& Place = Facts.Entered[Entered]; Place.Era <= Era)
				{
					Settle(Place.Map, Place.Name, EPlaceClue::WorldMap);
				}
			}
			for (const FDiscFacts::FEntered& Place : Facts.Entered)
			{
				Settle(Place.Map, Place.Name, EPlaceClue::WorldMap);
			}
			for (int32 Map = 0; Map < FieldMapCount; ++Map)
			{
				if (Facts.Left[At(Map)])
				{
					Settle(Map, *Facts.Left[At(Map)], EPlaceClue::WorldMap);
				}
			}
			// From there on along the ways between the maps, to either side, each map to the place that is fewest maps away.
			std::array<std::vector<int32>, FieldMapCount> Beside;
			for (int32 Map = 0; Map < FieldMapCount; ++Map)
			{
				for (const int16 Other : Facts.Ways[At(Map)])
				{
					Beside[At(Map)].push_back(Other);
					Beside[At(Other)].push_back(Map);
				}
			}
			while (!Front.empty())
			{
				std::vector<int32> Reached = std::exchange(Front, {});
				std::ranges::sort(Reached);
				for (const int32 Map : Reached)
				{
					std::ranges::sort(Beside[At(Map)]);
					for (const int32 Other : Beside[At(Map)])
					{
						Settle(Other, Places[At(Map)].Name, EPlaceClue::Way);
					}
				}
			}
			// The discs keep a place's maps together: what lies between two of its own is a scene there.
			for (int32 Map = 0; Map < FieldMapCount; ++Map)
			{
				int32 Next = Map + 1;
				while (Next < FieldMapCount && !bSettled[At(Next)])
				{
					++Next;
				}
				if (Next < FieldMapCount && Next > Map + 1 && Places[At(Map)].IsNamed() && Places[At(Map)].IsSame(Places[At(Next)]))
				{
					for (int32 Between = Map + 1; Between < Next; ++Between)
					{
						Places[At(Between)] = {.Text = Places[At(Map)].Text, .Name = Places[At(Map)].Name, .Clue = EPlaceClue::Number};
					}
				}
			}
			return Places;
		}

		/** Lays Row over a map's places. */
		void Correct(std::vector<FSurveyedPlace>& Places, const FPlaceRow& Row)
		{
			std::vector<FSurveyedPlace> Corrected;
			const auto Add = [&Corrected](FSurveyedPlace Place, int16 From, int16 Until)
			{
				if (From < Until)
				{
					Place.From = From;
					Place.Until = Until;
					Corrected.push_back(Place);
				}
			};
			for (const FSurveyedPlace& Place : Places)
			{
				Add(Place, Place.From, std::min(Place.Until, Row.From));
				Add({.Text = Row.Text, .Name = Row.Name, .Clue = Row.Text != None ? EPlaceClue::Hand : EPlaceClue::None}, std::max(Place.From, Row.From),
					std::min(Place.Until, Row.Until));
				Add(Place, std::max(Place.From, Row.Until), Place.Until);
			}
			Places.clear();
			for (const FSurveyedPlace& Place : Corrected)
			{
				if (!Places.empty() && Places.back().IsSame(Place))
				{
					Places.back().Until = Place.Until;
				}
				else
				{
					Places.push_back(Place);
				}
			}
		}
	}

	TResult<FPlaceSurvey> SurveyPlaces(const FIso9660& Disc)
	{
		const TResult<FGameFileIndex> Index = FGameFileIndex::ReadFrom(Disc);
		if (!Index)
		{
			return Index.Error();
		}
		FDiscFacts Facts;
		if (std::optional<FError> Error = ReadWorldMap(Disc, *Index, Facts))
		{
			return *Error;
		}
		if (std::optional<FError> Error = ReadWays(Disc, *Index, Facts))
		{
			return *Error;
		}
		FPlaceSurvey Survey;
		Survey.Ways = Facts.Ways;
		int16 From = 0;
		for (int32 Era = 0; Era <= static_cast<int32>(Facts.Eras.size()); ++Era)
		{
			const int16 Until = At(Era) < Facts.Eras.size() ? static_cast<int16>(Facts.Eras[At(Era)]) : End;
			const FPlaces Places = PlacesInEra(Facts, Era);
			for (int32 Map = 0; Map < FieldMapCount; ++Map)
			{
				std::vector<FSurveyedPlace>& Of = Survey.Places[At(Map)];
				if (Of.empty() || !Of.back().IsSame(Places[At(Map)]))
				{
					Of.push_back(Places[At(Map)]);
					Of.back().From = From;
				}
				Of.back().Until = Until;
			}
			From = Until;
		}
		for (const FPlaceRow& Row : Corrections)
		{
			for (int32 Map = Row.First; Map <= Row.Last; ++Map)
			{
				Correct(Survey.Places[At(Map)], Row);
			}
		}
		return Survey;
	}

	std::vector<FPlaceRow> FPlaceSurvey::Rows() const
	{
		const auto IsLikeNext = [this](std::size_t Map)
		{
			return Map + 1 < Places.size() && std::ranges::equal(Places[Map], Places[Map + 1], [](const FSurveyedPlace& A, const FSurveyedPlace& B)
			{
				return A.From == B.From && A.IsSame(B);
			});
		};
		std::vector<FPlaceRow> Rows;
		std::size_t First = 0;
		for (std::size_t Map = 0; Map < Places.size(); ++Map)
		{
			if (IsLikeNext(Map))
			{
				continue;
			}
			for (const FSurveyedPlace& Place : Places[Map])
			{
				if (Place.IsNamed())
				{
					Rows.push_back({static_cast<int16>(First), static_cast<int16>(Map), Place.From, Place.Until, Place.Text, Place.Name});
				}
			}
			First = Map + 1;
		}
		return Rows;
	}
}
