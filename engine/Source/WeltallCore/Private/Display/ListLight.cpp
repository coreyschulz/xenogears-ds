#include "Display/ListLight.h"

#include "Foundation/Types.h"
#include "Presentation/DrawList.h"

#include <algorithm>

namespace Weltall
{
	void DimPrimitives(std::span<FDrawPrimitive> Primitives, float Light)
	{
		// A texel drawn as it is is one a colour of 128 leaves alone.
		constexpr FDrawColor Unchanged{128, 128, 128};
		const auto Less = [Share = std::clamp(Light, 0.0f, 1.0f)](uint8 Channel) { return static_cast<uint8>(static_cast<float>(Channel) * Share); };
		for (FDrawPrimitive& Primitive : Primitives)
		{
			const bool bAsItIs = Primitive.Texture && !Primitive.bModulate;
			for (FDrawVertex& Corner : Primitive.Corners)
			{
				const FDrawColor Colour = bAsItIs ? Unchanged : Corner.Color;
				Corner.Color = {Less(Colour.R), Less(Colour.G), Less(Colour.B)};
			}
			Primitive.bModulate = true;
		}
	}
}
