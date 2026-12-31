#include "SecondScreen/PanelTouch.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Weltall
{
	namespace
	{
		/** How far a finger may wander and still have meant what it went down on; how far beside a button it still means it. */
		constexpr float Slop = 6.0f;
		constexpr float Beside = 5.0f;

		/** How far At lies outside From to To. */
		float Outside(float At, float From, float To)
		{
			return At < From ? From - At : At > To ? At - To : 0.0f;
		}

		bool FollowsFingers(EPanelZone Kind)
		{
			return Kind == EPanelZone::Pulled || Kind == EPanelZone::Keys;
		}

		float DistanceTo(const FPanelRect& Rect, float X, float Y)
		{
			return std::hypot(Outside(X, Rect.X, Rect.Right()), Outside(Y, Rect.Y, Rect.Bottom()));
		}
	}

	void FPanelTouch::Zone(int32 Number, const FPanelRect& Rect, EPanelZone Kind)
	{
		Zones.push_back({Number, Rect, Kind});
	}

	bool FPanelTouch::HasZone(int32 Number) const
	{
		return std::ranges::any_of(Zones, [Number](const FZone& Zone) { return Zone.Number == Number; });
	}

	const FPanelTouch::FZone* FPanelTouch::ZoneAt(float X, float Y, bool bPulled) const
	{
		// The last said lies on top. A finger that misses the buttons by a little means the nearest.
		const FZone* Nearest = nullptr;
		float NearestDistance = bPulled ? 0.0f : Beside;
		for (auto Zone = Zones.rbegin(); Zone != Zones.rend(); ++Zone)
		{
			if (FollowsFingers(Zone->Kind) != bPulled)
			{
				continue;
			}
			const float Distance = DistanceTo(Zone->Rect, X, Y);
			if (Distance <= 0.0f)
			{
				return &*Zone;
			}
			if (Distance < NearestDistance)
			{
				Nearest = &*Zone;
				NearestDistance = Distance;
			}
		}
		return Nearest;
	}

	void FPanelTouch::Touch(EPanelTouch Kind, uint64 Number, float X, float Y)
	{
		const auto Known = std::ranges::find_if(Fingers, [Number](const FFinger& Finger) { return Finger.Number == Number && !Finger.bLifted; });
		if (Kind == EPanelTouch::Down)
		{
			if (Known != Fingers.end())
			{
				Fingers.erase(Known);
			}
			FFinger Finger;
			Finger.Number = Number;
			Finger.X = Finger.StartX = Finger.TakenX = X;
			Finger.Y = Finger.StartY = Finger.TakenY = Y;
			if (const FZone* Zone = ZoneAt(X, Y, false))
			{
				if (Zone->Kind == EPanelZone::AtOnce)
				{
					Asked.push_back({FPanelGesture::EKind::Tapped, Zone->Number, X, Y});
				}
				Finger.Button = Zone->Number;
				Finger.ButtonRect = Zone->Rect;
			}
			if (const FZone* Zone = ZoneAt(X, Y, true))
			{
				Finger.Pull = Zone->Number;
				Finger.bKeys = Zone->Kind == EPanelZone::Keys && Finger.Button < 0;
			}
			if (Finger.Button >= 0 || Finger.Pull >= 0)
			{
				for (FFinger& Before : Fingers)
				{
					Before.bLifted = Before.bLifted || Before.bKeys;
				}
			}
			Fingers.push_back(Finger);
			return;
		}
		if (Known == Fingers.end())
		{
			return;
		}
		Known->X = X;
		Known->Y = Y;
		if (!Known->bPulling && Known->Pull >= 0 && std::hypot(X - Known->StartX, Y - Known->StartY) > Slop)
		{
			Known->bPulling = true;
			Known->Button = -1;
			// What it wandered before it was known to pull is not made up for with a jump.
			Known->TakenX = X;
			Known->TakenY = Y;
		}
		if (Kind == EPanelTouch::Cancelled)
		{
			Fingers.erase(Known);
		}
		else if (Kind == EPanelTouch::Lifted)
		{
			// It goes with the next Take, which has the last of its movement to tell.
			Known->bLifted = true;
		}
	}

	void FPanelTouch::Forget()
	{
		Fingers.clear();
		Asked.clear();
		Zones.clear();
	}

	bool FPanelTouch::IsHeld(int32 Number) const
	{
		return std::ranges::any_of(Fingers, [Number](const FFinger& Finger) {
			return !Finger.bLifted && (Finger.bPulling ? Finger.Pull == Number : Finger.Button == Number && DistanceTo(Finger.ButtonRect, Finger.X, Finger.Y) <= Slop);
		});
	}

	bool FPanelTouch::IsOn(int32 Number) const
	{
		return std::ranges::any_of(Fingers, [Number](const FFinger& Finger) { return !Finger.bLifted && Finger.Pull == Number; });
	}

	std::vector<FPanelPoint> FPanelTouch::On(int32 Number) const
	{
		std::vector<FPanelPoint> Places;
		for (auto Finger = Fingers.rbegin(); Finger != Fingers.rend(); ++Finger)
		{
			if (!Finger->bLifted && Finger->Pull == Number && Finger->Button < 0)
			{
				Places.push_back({Finger->X, Finger->Y});
			}
		}
		return Places;
	}

	std::vector<FPanelGesture> FPanelTouch::Take(double DeltaSeconds)
	{
		const float Seconds = static_cast<float>(std::max(DeltaSeconds, 1.0 / 1000.0));
		for (FFinger& Finger : Fingers)
		{
			if (Finger.bPulling)
			{
				const float ByX = Finger.X - Finger.TakenX;
				const float ByY = Finger.Y - Finger.TakenY;
				Finger.TakenX = Finger.X;
				Finger.TakenY = Finger.Y;
				if (ByX != 0.0f || ByY != 0.0f)
				{
					Asked.push_back({FPanelGesture::EKind::Pulled, Finger.Pull, Finger.X, Finger.Y, ByX, ByY});
				}
				// The touch panel tells of a finger less often than the display draws: its speed is what it did over a few frames.
				const float Follow = std::min(Seconds * 20.0f, 1.0f);
				Finger.SpeedX += (ByX / Seconds - Finger.SpeedX) * Follow;
				Finger.SpeedY += (ByY / Seconds - Finger.SpeedY) * Follow;
				if (Finger.bLifted)
				{
					Asked.push_back({FPanelGesture::EKind::LetGo, Finger.Pull, Finger.X, Finger.Y, Finger.SpeedX, Finger.SpeedY});
				}
			}
			else if (Finger.bLifted && Finger.Button >= 0 && DistanceTo(Finger.ButtonRect, Finger.X, Finger.Y) <= Slop && HasZone(Finger.Button))
			{
				// One taken at once was told as the finger went down.
				const auto Zone = std::ranges::find_if(Zones, [&Finger](const FZone& Said) { return Said.Number == Finger.Button; });
				if (Zone->Kind == EPanelZone::Button)
				{
					Asked.push_back({FPanelGesture::EKind::Tapped, Finger.Button, Finger.X, Finger.Y});
				}
			}
			else if (Finger.bLifted && Finger.Button < 0 && Finger.Pull >= 0 && HasZone(Finger.Pull))
			{
				// It neither pulled the zone nor meant a button on it: the zone itself was tapped, there.
				Asked.push_back({FPanelGesture::EKind::Tapped, Finger.Pull, Finger.X, Finger.Y});
			}
		}
		std::erase_if(Fingers, [](const FFinger& Finger) { return Finger.bLifted; });
		return std::exchange(Asked, {});
	}
}
