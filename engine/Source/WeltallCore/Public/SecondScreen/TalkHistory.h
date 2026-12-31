#pragma once

#include "Foundation/Types.h"
#include "SecondScreen/TalkText.h"
#include "Text/MessageLog.h"

#include <array>
#include <deque>

namespace Weltall
{
	struct FFieldMessages;

	/** A message in the second screen's list of what was said. */
	struct FTalkEntry
	{
		static constexpr int32 NoFace = -1;

		/** Its number in the message log (FMessageLog::FirstKept). */
		uint64 Number = 0;
		/** Its lines as far as they were whole on the first screen. */
		FLoggedMessage Message;
		FTalkShape Shape;
		/** The character whose face its window had beside it, NoFace for one of somebody who is no member of any party. */
		int32 Face = NoFace;
		/** The conversation it was said in, counted from the first. */
		int32 Conversation = 0;
		/** Another number for every state of any entry: a page or an answer was added to it. */
		int32 State = 0;
	};

	/**
	 * What was said, for the second screen to show: the message log's messages, each once the player could have read it on the
	 * first. A page the first screen still types is not there, so that the words to follow are in one place only; a question's
	 * is, without its answers. What people say to themselves while no conversation is under way (FTalkScene) is left out: some
	 * say the same for ever. So is a figure over somebody's head (IsFieldFigure).
	 */
	class FTalkHistory
	{
	public:
		static constexpr std::size_t MostEntries = FMessageLog::MostMessages;
		/** The ticks a whole page rests before it is taken: as many as the first screen's arrow waits to show (FFieldMessageWindow::MoreCursorDelay). */
		static constexpr int32 RestTicks = 2;

		/** Takes what a tick of the field left in its windows and in the log they type into; whether there is more to read since. */
		WELTALLCORE_API bool Follow(const FMessageLog& Log, const FFieldMessages& Messages, bool bUnderWay);
		/** The field's windows are gone with the console. What was said stays, as an earlier conversation. */
		WELTALLCORE_API void StartConsole();

		/** The oldest first. */
		const std::deque<FTalkEntry>& Entries() const { return Said; }
		/** The latest conversation, which the one under way is. */
		int32 Conversation() const { return Conversations; }

	private:
		/** One of the field's windows typing a message. */
		struct FTyping
		{
			bool bTypes = false;
			bool bFigure = false;
			uint64 Number = 0;
			int32 PageFirst = 0;
			FTalkShape Shape;
			int32 Face = FTalkEntry::NoFace;
			int32 Rested = 0;
		};

		void FollowWindow(const FMessageLog& Log, const FFieldMessages& Messages, uint8 Index, bool bUnderWay);
		/** The log's message Number as it is now, new to the list or gone on. */
		void Take(const FMessageLog& Log, uint64 Number, const FTalkShape& Shape, int32 Face);

		std::deque<FTalkEntry> Said;
		std::array<FTyping, 4> Typing;
		/** The log's messages from here on were not seen yet. */
		uint64 Next = 0;
		int32 Conversations = 0;
		int32 States = 0;
		bool bWasUnderWay = false;
		bool bTook = false;
	};
}
