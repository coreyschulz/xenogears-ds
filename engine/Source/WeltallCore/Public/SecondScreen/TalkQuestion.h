#pragma once

#include "Foundation/Types.h"
#include "Presentation/GameScreen.h"
#include "Text/MesEncoding.h"

#include <optional>
#include <vector>

namespace Weltall
{
	class FMesCharacters;
	struct FEventContext;
	struct FFieldMessages;

	/** A question of the field's that the player's button answers now: which, its answers, and the one the game's own cursor is on. */
	struct FTalkQuestion
	{
		/** The window, and its opening (FFieldMessageWindow::Openings): a window asks once while it is open. */
		int32 Window = 0;
		uint16 Opening = 0;
		std::vector<std::vector<FMesCode>> Answers{};
		int32 Cursor = 0;

		/** None without one, and for one none of whose answers has a glyph: the game has a few, whose cursor shows on the first screen alone. */
		WELTALLCORE_API static std::optional<FTalkQuestion> Of(const FFieldMessages& Messages, const FMesCharacters& Characters);

		bool IsSame(const FTalkQuestion& Other) const { return Window == Other.Window && Opening == Other.Opening; }

		/** Puts the game's cursor on Answer; false where the question is not open any more. */
		WELTALLCORE_API bool PointAt(FEventContext& Context, int32 Answer) const;
		/** Gives Answer, whatever the cursor is on, as the player's button gives the cursor's; false where the question is not open any more. */
		WELTALLCORE_API bool Choose(FEventContext& Context, int32 Answer) const;
	};

	/** The most answers that have a button each: as many as two columns have room for (the game's own questions have 13 at the most). */
	inline constexpr int32 MostTalkAnswers = 14;

	/**
	 * Where the answers of a question with Count of them are touched, on the second screen: as wide as it one above the other,
	 * or in two columns, the first from its top to its bottom before the second. bLong: answers too long for half its width,
	 * of which one column takes a few more. None for more than MostTalkAnswers.
	 */
	WELTALLCORE_API std::vector<FScreenRect> TalkAnswerPlaces(int32 Count, bool bLong = false);
}
