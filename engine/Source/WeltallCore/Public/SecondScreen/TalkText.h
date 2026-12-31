#pragma once

#include "Foundation/Types.h"
#include "Text/MesFont.h"

#include <functional>
#include <span>
#include <string>
#include <vector>

namespace Weltall
{
	class FMesCharacters;
	struct FLoggedMessage;
	struct FMesPlacedGlyph;

	/** What a message's window knew of its lines, which are counted from the message's first through all its pages. */
	struct FTalkShape
	{
		/** The first line of every page after the first. */
		std::vector<int32> Pages;
		/** The lines of the question it asked, each an answer. */
		int32 FirstAnswer = 0;
		int32 Answers = 0;
		/** Somebody's face was beside them. */
		bool bFace = false;

		bool IsAnswer(int32 Line) const { return Line >= FirstAnswer && Line < FirstAnswer + Answers; }
		bool operator==(const FTalkShape&) const = default;
	};

	/**
	 * A message as the second screen sets it: who speaks, and what they say in paragraphs, which its wider lines break anew.
	 * The message itself is broken for the narrow windows of the first screen.
	 */
	struct FTalkText
	{
		struct FParagraph
		{
			std::vector<FMesCode> Glyphs;
			/** The answer the player gave. */
			bool bChosen = false;
		};

		/** Who speaks, as the message's own first line says; empty where it does not. */
		std::vector<FMesCode> Speaker;
		/** The first of the known names that the speaker's is, or -1. */
		int32 KnownName = -1;
		std::vector<FParagraph> Paragraphs;

		/**
		 * Message set anew. Of the answers its shape knows of, only the one given is there: until then they are the player's to
		 * touch. Names are the ones a line may consist of to be a speaker's whatever follows it, as UTF-8.
		 */
		WELTALLCORE_API static FTalkText Of(const FLoggedMessage& Message, const FTalkShape& Shape, const FMesCharacters& Characters,
			std::span<const std::string> Names);
	};

	/** Words of a message with the buttons they show or name, each of which is one glyph among theirs. */
	struct FTalkWords
	{
		struct FButton
		{
			EPadButton Button = EPadButton::Cross;
			/** The message's own glyphs of it. */
			std::vector<FMesCode> Written;
		};

		/** The lead byte of a button's glyph, which no font's has; its code is the button's place in Buttons. */
		static constexpr uint8 ButtonLead = 0x01;

		std::vector<FMesCode> Glyphs;
		std::vector<FButton> Buttons;

		/**
		 * The buttons are found as the first screen finds them: the face buttons by Font's glyphs of them, the others where words
		 * name them. The directional ones stay in words, which are as true of any controller.
		 */
		WELTALLCORE_API static FTalkWords Of(std::span<const FMesCode> Written, const FMesFont& Font);
	};

	/** The glyphs of a paragraph that stand on one of its rows. */
	struct FTalkRow
	{
		int32 First = 0;
		int32 Count = 0;

		bool operator==(const FTalkRow&) const = default;
	};

	/** Glyphs broken into rows of at most Width, as WidthOf measures them: between words, and within one only where it is wider than a row. */
	WELTALLCORE_API std::vector<FTalkRow> BreakTalk(std::span<const FMesCode> Glyphs, const FMesCharacters& Characters, float Width,
		const std::function<float(std::span<const FMesCode>)>& WidthOf);

	/** A line's glyphs without the spaces before and after them. */
	WELTALLCORE_API std::vector<FMesCode> TalkLine(std::span<const FMesPlacedGlyph> Line, const FMesCharacters& Characters);
}
