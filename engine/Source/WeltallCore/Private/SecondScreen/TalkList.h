#pragma once

#include "Foundation/Types.h"
#include "SecondScreen/PanelCanvas.h"
#include "SecondScreen/PanelGeometry.h"
#include "SecondScreen/TalkText.h"

#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace Weltall
{
	class FTalkHistory;
	struct FTalkEntry;

	/**
	 * What was said as the talk page lists it: the newest message at the bottom, every speech under its speaker's name and
	 * beside their face, the conversations before the latest fainter and behind a line. A finger pulls it back; a new message
	 * takes it to its end again.
	 */
	class FTalkList
	{
	public:
		/** Shown from its end, nothing on its way there. */
		void Open();

		/** A finger pulled it by so many pixels, then let go of it at so many a second. */
		void Pull(float ByY);
		void LetGo(float Speed) { Run = Speed; }
		/** Whether it still goes on from a pull. */
		bool Runs() const { return Run != 0.0f; }
		void Stop() { Run = 0.0f; }

		/** A display frame's time passes; bPulled: a finger has hold of it. */
		void Update(bool bPulled, double DeltaSeconds);

		/** Names: the characters' (FTalkText::Of), by their numbers. */
		void Draw(FPanelCanvas& Canvas, const FPanelRect& Area, const FTalkHistory& History, std::span<const std::string> Names);

	private:
		struct FRow
		{
			int32 Paragraph = 0;
			FTalkRow Glyphs;
			/** From its message's top. */
			float Y = 0.0f;
		};

		/** A message set for the list's width. */
		struct FBlock
		{
			FTalkText Text;
			/** Its paragraphs' words. */
			std::vector<FTalkWords> Words;
			/** The state of the entry (FTalkEntry::State) it was made from; -1 for none yet. */
			int32 Read = -1;
			int32 Laid = -1;
			/** Its speaker's name and face stand above it: another spoke before. */
			bool bHeaded = false;
			std::vector<FRow> Rows;
			float Height = 0.0f;
			/** The rows from this one on came last, and when, on the canvas's clock. */
			std::size_t FirstNew = 0;
			double Came = 0.0;
		};

		/** Where a message lies: how far its top is above the list's end. */
		struct FPlace
		{
			const FTalkEntry* Entry = nullptr;
			const FBlock* Block = nullptr;
			float Depth = 0.0f;
			/** The first of a conversation, with one before it. */
			bool bBegins = false;
		};

		FBlock& Read(const FTalkEntry& Entry, const FMesFont& Font, std::span<const std::string> Names);
		/** Lays Entry out under Before, the message above it (null for none), for a list so wide. */
		const FBlock& LayOut(FPanelCanvas& Canvas, float Width, const FTalkEntry& Entry, const FTalkEntry* Before, std::span<const std::string> Names);
		/** Finds where the messages lie, as many as are in view and a few more each time. */
		void Arrange(FPanelCanvas& Canvas, const FPanelRect& Area, const FTalkHistory& History, std::span<const std::string> Names);
		/** Draws a message with its top there; bLatest: it is of the latest conversation. */
		void DrawBlock(FPanelCanvas& Canvas, const FPanelRect& Area, const FPlace& Place, float Top, bool bLatest) const;

		std::unordered_map<uint64, FBlock> Blocks;
		/** The state of the player's buttons (FPanelArt::ButtonsState) that Blocks are laid out with. */
		uint32 Buttons = 0;
		std::vector<FPlace> Places;

		/** How far it is pulled back from its end, and the most it can be. */
		float Back = 0.0f;
		float MostBack = 0.0f;
		/** Its speed after a pull, in pixels a second. */
		float Run = 0.0f;
		bool bHeld = false;
		/** Something new came: it goes to its end once no finger holds it. */
		bool bReturns = false;
		/** What a new message or an answer added to its end is still on its way to its place by. */
		float Rise = 0.0f;
		/** The newest message of the last frame and how far its top was above the end; bOpened: there was no last frame. */
		uint64 Newest = 0;
		float NewestDepth = 0.0f;
		bool bOpened = true;
		/** The light of the bar that shows where it was pulled to. */
		float Bar = 0.0f;
	};
}
