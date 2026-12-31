#pragma once

#include <span>

namespace Weltall
{
	struct FDrawPrimitive;

	/** Leaves what is drawn no more than Light, 0 to 1, of its light: every way the GPU blends, it goes down with what is under it. */
	void DimPrimitives(std::span<FDrawPrimitive> Primitives, float Light);
}
