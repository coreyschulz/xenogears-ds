#include "SecondScreen/TalkQuestion.h"

#include "Field/EventContext.h"
#include "Field/FieldMessages.h"
#include "SecondScreen/SecondScreen.h"
#include "SecondScreen/TalkText.h"
#include "Text/MesCharacters.h"

#include <algorithm>

namespace Weltall
{
	namespace
	{
		constexpr int32 Margin = 6;
		constexpr int32 Gap = 4;
		/** One above the other up to here; long ones up to where the end of the question is still in view above them. */
		constexpr int32 MostInOneColumn = 4;
		constexpr int32 MostLongInOneColumn = 6;

		/** How high a button is, by how many stand above each other: as large as leaves the question its room, and never less than a thumb needs. */
		int32 HeightOf(int32 Rows)
		{
			switch (Rows)
			{
			case 1:
			case 2:
				return 40;
			case 3:
				return 36;
			case 4:
				return 32;
			case 5:
				return 30;
			default:
				return 28;
			}
		}

		/** The window's question, if it still asks it. */
		const FFieldMessageWindow* WindowOf(const FFieldMessages& Messages, const FTalkQuestion& Question)
		{
			const FFieldMessageWindow& Window = Messages.Windows[static_cast<std::size_t>(Question.Window)];
			return Window.bOpen && Window.bChoice && Window.Openings == Question.Opening ? &Window : nullptr;
		}
	}

	std::optional<FTalkQuestion> FTalkQuestion::Of(const FFieldMessages& Messages, const FMesCharacters& Characters)
	{
		for (std::size_t Index = 0; Index < Messages.Windows.size(); ++Index)
		{
			const FFieldMessageWindow& Window = Messages.Windows[Index];
			if (!Window.bOpen || !Window.bChoice || Window.OpenTicks != 0 || !Window.Text || (Window.Age != 0 && !Window.bFocus))
			{
				continue;
			}
			FTalkQuestion Question{.Window = static_cast<int32>(Index), .Opening = Window.Openings, .Cursor = Window.ChoiceCursor};
			bool bWritten = false;
			for (int32 Answer = 0; Answer < Window.ChoiceCount; ++Answer)
			{
				// The rows as the first screen has them, whose cursor goes by them too.
				const int32 Row = Window.ChoiceFirst + Answer;
				Question.Answers.push_back(Row < Window.Text->Lines() ? TalkLine(Window.Text->Row(Row).Glyphs, Characters) : std::vector<FMesCode>());
				bWritten |= !Question.Answers.back().empty();
			}
			if (bWritten)
			{
				return Question;
			}
		}
		return std::nullopt;
	}

	bool FTalkQuestion::PointAt(FEventContext& Context, int32 Answer) const
	{
		const FFieldMessageWindow* const Asking = WindowOf(Context.Messages, *this);
		if (Asking == nullptr || Answer < 0 || Answer >= Asking->ChoiceCount)
		{
			return false;
		}
		Context.Messages.Windows[static_cast<std::size_t>(Window)].ChoiceCursor = static_cast<int16>(Answer);
		return true;
	}

	bool FTalkQuestion::Choose(FEventContext& Context, int32 Answer) const
	{
		return WindowOf(Context.Messages, *this) != nullptr && ChooseFieldMessageAnswer(Context, Window, Answer);
	}

	std::vector<FScreenRect> TalkAnswerPlaces(int32 Count, bool bLong)
	{
		std::vector<FScreenRect> Places;
		if (Count <= 0 || Count > MostTalkAnswers)
		{
			return Places;
		}
		const int32 Columns = Count <= (bLong ? MostLongInOneColumn : MostInOneColumn) ? 1 : 2;
		const int32 Rows = (Count + Columns - 1) / Columns;
		const int32 Width = (FSecondScreen::Size.Width - 2 * Margin - (Columns - 1) * Gap) / Columns;
		const int32 Height = HeightOf(Rows);
		const int32 Top = FSecondScreen::Size.Height - Margin - Rows * Height - (Rows - 1) * Gap;
		for (int32 Answer = 0; Answer < Count; ++Answer)
		{
			Places.push_back({static_cast<int16>(Margin + Answer / Rows * (Width + Gap)), static_cast<int16>(Top + Answer % Rows * (Height + Gap)),
				static_cast<int16>(Width), static_cast<int16>(Height)});
		}
		return Places;
	}
}
