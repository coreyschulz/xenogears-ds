#pragma once

#include "Menu/MenuSettingsPages.h"
#include "Text/MesFont.h"

#include <functional>
#include <vector>

namespace Weltall::Testing
{
	/** Checks that each row's label and value fit side by side in the options screen's list and each help line in its strip, and that the font has their letters. */
	void CheckOptionsRowsFit(const std::vector<FSettingsRow>& Rows, const FMesFont& Font);

	/**
	 * Checks what a page says can be done with a row (its Deeds) against what does something there: Step and Activate, each
	 * tried on a page of its own, tell whether they did. Of a value that Confirm steps as well only the steps are said.
	 */
	void CheckRowDeeds(FMenuDeeds Deeds, const std::function<bool(int32 Direction)>& Step, const std::function<bool()>& Activate);
}
