#include "SecondScreen/WorldPlaces.h"

#include "SecondScreen/WorldGround.h"
#include "Text/MesCharacters.h"
#include "Text/MesText.h"
#include "Text/MessageTable.h"
#include "WorldMap/WorldMapScene.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>

namespace Weltall
{
	namespace
	{
		/** The small map's scale, the world's units a pixel, and its dots' side in pixels (DrawWorldMapMinimap). */
		constexpr float UnitsAcross = 315.0f;
		constexpr float UnitsDown = 341.0f;
		constexpr float DotSide = 2.0f;

		/** The ground that enters a place is no further from the middle of its dot, which is only as fine as the small map. */
		constexpr float Reach = 450.0f;
		/** A place of the story's own (FWorldMapPatch) is shown by whichever of the dots lies nearest: up to a block away. */
		constexpr float StoryReach = 2048.0f;

		/** The kinds of record below this enter a place by its name; the others are the story's detours and notices. */
		constexpr int16 FirstOtherKind = 3;

		/** Whether a text is nothing but spaces, the Japanese fonts' wide one among them. */
		bool IsBlank(std::string_view Text)
		{
			constexpr std::string_view WideSpace = "\xE3\x80\x80";
			while (!Text.empty())
			{
				const std::size_t Space = Text.front() == ' ' ? 1 : Text.starts_with(WideSpace) ? WideSpace.size() : 0;
				if (Space == 0)
				{
					return false;
				}
				Text.remove_prefix(Space);
			}
			return true;
		}
	}

	std::vector<FWorldPlace> FindWorldPlaces(const FWorldMapScene& Scene, std::span<const std::array<int16, 2>> Dots, const FMesEncoding& Encoding)
	{
		std::vector<FWorldPlace> Places;
		for (int32 Dot = 0; Dot < WorldPlaceDots && static_cast<std::size_t>(Dot) < Dots.size(); ++Dot)
		{
			const std::array<int16, 2>& Corner = Dots[static_cast<std::size_t>(Dot)];
			Places.push_back({Dot, (static_cast<float>(Corner[0]) + DotSide * 0.5f) * UnitsAcross, (static_cast<float>(Corner[1]) + DotSide * 0.5f) * UnitsDown, {}});
		}
		const TResult<FMessageTable> Messages = Scene.Messages();
		if (!Messages)
		{
			return Places;
		}
		// Gives a place the name and the middle of the nearest ground that enters one, if any is so near and no other dot's.
		const auto FindGround = [&](FWorldPlace& Place, float Within)
		{
			const float DotX = Place.X;
			const float DotZ = Place.Z;
			float Nearest = Within;
			for (const std::optional<std::vector<FWorldMapTrigger>>& List : Scene.TriggerLists)
			{
				for (const FWorldMapTrigger& Record : List ? std::span<const FWorldMapTrigger>(*List) : std::span<const FWorldMapTrigger>())
				{
					const float X = static_cast<float>(Record.X) + static_cast<float>(Record.Width) * 0.5f;
					const float Z = static_cast<float>(Record.Z) + static_cast<float>(Record.Height) * 0.5f;
					const float Away = std::hypot(FWorldGround::Way(DotX, X), FWorldGround::Way(DotZ, Z));
					const auto HasIt = [&](const FWorldPlace& Other) { return &Other != &Place && !Other.Name.empty() && Other.X == X && Other.Z == Z; };
					if (Record.Kind >= FirstOtherKind || Away >= Nearest || std::ranges::any_of(Places, HasIt))
					{
						continue;
					}
					if (std::vector<uint8> Name = WorldPlaceName(*Messages, Record.Name, Encoding); !Name.empty())
					{
						Nearest = Away;
						Place.X = X;
						Place.Z = Z;
						Place.Name = std::move(Name);
					}
				}
			}
		};
		for (FWorldPlace& Place : Places)
		{
			FindGround(Place, Reach);
		}
		for (FWorldPlace& Place : Places)
		{
			if (Place.Name.empty() && Place.IsKnown(Scene.StoryDots))
			{
				FindGround(Place, StoryReach);
			}
		}
		return Places;
	}

	std::vector<uint8> WorldPlaceName(const FMessageTable& Messages, int32 Number, const FMesEncoding& Encoding)
	{
		std::vector<uint8> Name;
		for (const FMesCode& Glyph : MesGlyphsOfCodes(Messages.String(Number), Encoding))
		{
			if (Glyph.Lead != 0)
			{
				Name.push_back(Glyph.Lead);
			}
			Name.push_back(Glyph.Code);
		}
		// A record without a name has a blank one.
		return IsBlank(MesTextOfCodes(Name, FMesCharacters::Of(Encoding))) ? std::vector<uint8>() : Name;
	}
}
