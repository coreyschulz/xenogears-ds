#pragma once

#include "Foundation/Types.h"
#include "SecondScreen/PanelGeometry.h"
#include "SecondScreen/SecondScreen.h"

#include <vector>

namespace Weltall
{
	/** What a place on the second screen does with a finger. */
	enum class EPanelZone : uint8
	{
		/** Taken as the finger lifts, if it is still there: sliding off takes it back. */
		Button,
		/** Taken as the finger touches it. */
		AtOnce,
		/** Follows a finger that moves: a list or a map pulled along. One that does not presses the button it is on, or else taps the zone. */
		Pulled,
		/** The same for letters to type. Two thumbs do not wait for each other: the next finger put down, on these or on a button, takes the one before it as lifted. */
		Keys,
	};

	/** What a finger asked for. */
	struct FPanelGesture
	{
		enum class EKind : uint8
		{
			Tapped,
			/** The finger on a Pulled zone went by ByX and ByY since the last. */
			Pulled,
			/** It let go of the zone, going on at ByX and ByY pixels a second. */
			LetGo,
		};

		EKind Kind = EKind::Tapped;
		/** The zone, by the number its page gave it. */
		int32 Zone = 0;
		/** Where the finger is, in the screen's pixels. */
		float X = 0.0f;
		float Y = 0.0f;
		float ByX = 0.0f;
		float ByY = 0.0f;
	};

	/**
	 * The fingers on the second screen. A page says where its zones are as it draws them, so a finger always meets what the
	 * player saw; what it asked for is taken before the game's next frame.
	 */
	class FPanelTouch
	{
	public:
		/** A finger, in the screen's pixels. */
		void Touch(EPanelTouch Kind, uint64 Finger, float X, float Y);
		/** The page changed, or the display went: no finger holds anything any more. */
		void Forget();

		/** A page is about to say its zones anew. */
		void BeginZones() { Zones.clear(); }
		/** A zone, over those said before it. */
		void Zone(int32 Number, const FPanelRect& Rect, EPanelZone Kind = EPanelZone::Button);
		/** Whether a finger holds the zone, a button on its way to be pressed or a Pulled one being pulled, which is then drawn so. */
		bool IsHeld(int32 Number) const;
		/** Whether a finger put down there would find something. */
		bool HasSomethingAt(float X, float Y) const { return ZoneAt(X, Y, false) != nullptr || ZoneAt(X, Y, true) != nullptr; }
		/** Whether any finger is on the screen. */
		bool IsTouched() const { return !Fingers.empty(); }
		/** Whether a finger that went down on the Pulled or Keys zone is still there, on a button of it or not. */
		bool IsOn(int32 Number) const;
		/** Where the fingers are that went down on the Pulled or Keys zone and on no button of it, moved or not: the last put down first. */
		std::vector<FPanelPoint> On(int32 Number) const;

		/** What was asked for since the last call, in order. */
		std::vector<FPanelGesture> Take(double DeltaSeconds);

	private:
		struct FZone
		{
			int32 Number;
			FPanelRect Rect;
			EPanelZone Kind;
		};

		struct FFinger
		{
			uint64 Number = 0;
			float X = 0.0f;
			float Y = 0.0f;
			float StartX = 0.0f;
			float StartY = 0.0f;
			/** Where the last gesture left it. */
			float TakenX = 0.0f;
			float TakenY = 0.0f;
			/** The button it went down on, and the zone it can pull; -1 for none. */
			int32 Button = -1;
			FPanelRect ButtonRect;
			int32 Pull = -1;
			bool bKeys = false;
			bool bPulling = false;
			bool bLifted = false;
			/** How fast it moves, in pixels a second, over the last frames. */
			float SpeedX = 0.0f;
			float SpeedY = 0.0f;
		};

		const FZone* ZoneAt(float X, float Y, bool bPulled) const;
		bool HasZone(int32 Number) const;

		std::vector<FZone> Zones;
		std::vector<FFinger> Fingers;
		std::vector<FPanelGesture> Asked;
	};
}
