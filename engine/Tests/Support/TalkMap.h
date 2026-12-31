#pragma once

#include "Field/EventContext.h"
#include "Foundation/Types.h"
#include "Game/PsxRandom.h"
#include "Text/MessageLog.h"

#include <initializer_list>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Weltall::Testing
{
	/** The script of somebody who speaks, in the field's own codes. */
	class FTalkScript
	{
	public:
		/** Opens a window in the top band with the message of that number. */
		FTalkScript& Say(uint8 Message) { return Add({0xD2, Message, 0x00, 0x10}); }
		/** The same without a window around the letters, as the game shows figures. */
		FTalkScript& Write(uint8 Message) { return Add({0xD2, Message, 0x00, 0x50}); }
		/** Lets the player choose between the lines First to Last of what it says, once that is typed. */
		FTalkScript& Ask(int32 First, int32 Last) { return Add({0xA9, static_cast<uint8>(First << 4 | Last)}); }
		/** Waits until its window has closed, and has the chosen line in the variable FTalkMap::Choice then. */
		FTalkScript& Wait() { return Add({0x9C}); }

		/** The script, which does nothing more for ever. */
		std::vector<uint8> Done() const;

	private:
		FTalkScript& Add(std::initializer_list<uint8> Bytes)
		{
			Code.insert(Code.end(), Bytes);
			return *this;
		}

		std::vector<uint8> Code;
	};

	/** A field without a disc: one actor, whose scripts are all Code, and messages in the test's own words (MesCodesOfText). */
	class FTalkMap
	{
	public:
		/** The variable the scripts find the chosen line in. */
		static constexpr uint32 Choice = 0x014;
		/** The player's buttons, as the field reads them. */
		static constexpr uint16 Confirm = 0x20;
		static constexpr uint16 Down = 0x4000;

		FTalkMap(std::vector<uint8> Code, const std::vector<std::string>& Messages);

		/** A tick of the scripts and of the windows, with the buttons pressed in it and those that repeat. */
		void Tick(uint16 Pressed = 0, uint16 Repeated = 0);

		/** Ticks until Reached says so, which it has to within a few seconds. */
		template <typename FReached>
		void TickUntil(FReached&& Reached)
		{
			for (int32 Ticks = 0; Ticks < MostTicks; ++Ticks)
			{
				if (Reached())
				{
					return;
				}
				Tick();
			}
			Give();
		}

		const FFieldMessageWindow& Window() const { return Context.Messages.Windows.front(); }
		/** Whether the window's page is whole and waits for the button. */
		bool Waits() const { return Window().bOpen && Window().bTextWaits; }

		FEventContext Context;
		FMessageLog Log;

	private:
		static constexpr int32 MostTicks = 600;

		/** Fails the test: what it waited for did not come. */
		static void Give();

		std::unique_ptr<FEventScripts> Scripts;
		std::vector<uint8> Table;
		FPsxRandom Random;
	};

	/** Glyphs of the font as the characters they stand for, in UTF-8. */
	std::string PlainWords(std::span<const FMesCode> Glyphs);

	/** Characters, in UTF-8, as the font's glyphs. */
	std::vector<FMesCode> PlainGlyphs(std::string_view Words);
}
