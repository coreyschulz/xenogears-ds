#include "Support/OptionsRows.h"

#include "Support/MenuWords.h"

#include <catch_amalgamated.hpp>

namespace Weltall::Testing
{
	void CheckOptionsRowsFit(const std::vector<FSettingsRow>& Rows, const FMesFont& Font)
	{
		for (const FSettingsRow& Row : Rows)
		{
			INFO(Row.Label << " = " << Row.Value);
			CHECK(0x28 + WordsWidth(Font, Row.Label) + 8 <= 0x128 - WordsWidth(Font, Row.Value));
			for (const std::string& Line : Row.Help)
			{
				INFO(Line);
				CHECK(WordsWidth(Font, Line) <= 0x3D * 4);
			}
		}
	}

	void CheckRowDeeds(FMenuDeeds Deeds, const std::function<bool(int32 Direction)>& Step, const std::function<bool()>& Activate)
	{
		const bool bLess = Step(-1);
		const bool bMore = Step(1);
		const bool bAccept = (Deeds & MenuDeeds({EMenuDeed::Accept})) != 0;
		CHECK((Deeds & MenuDeeds({EMenuDeed::Less, EMenuDeed::More})) == RowDeeds(bLess, bMore, false));
		if (Activate())
		{
			CHECK((bAccept || bLess || bMore));
		}
		else
		{
			CHECK_FALSE(bAccept);
		}
	}
}
