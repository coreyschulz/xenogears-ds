#include "Support/SteppedBattle.h"

#include "Battle/BattleEvent.h"
#include "Battle/BattlePendingTouch.h"
#include "Battle/BattleProgram.h"
#include "Battle/BattleResult.h"
#include "Battle/BattleTables.h"
#include "Field/FieldMap.h"
#include "Game/GameStateNames.h"
#include "Graphics/GteMath.h"
#include "Media/GameFileIndex.h"
#include "Media/Iso9660.h"
#include "Media/PsxExecutable.h"
#include "Support/BattleScenario.h"
#include "Support/GameText.h"
#include "Support/OracleDigest.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <tuple>
#include <utility>

namespace Weltall::Testing
{
	namespace
	{
		template <typename T>
		std::unique_ptr<T> Loaded(TResult<T> Result)
		{
			REQUIRE(Result);
			return std::make_unique<T>(std::move(*Result));
		}

		/** The byte of a formation's record with its flags. */
		constexpr std::size_t FlagsByte = 1;

		/** How the step oracle's show records a sound's call: this, then the effect. */
		constexpr uint8 SoundCall = 8;
		/** How many bytes follow the first of each kind of call. */
		constexpr std::array<std::size_t, 17> CallBytes{0, 2, 2, 4, 0, 1, 0, 2, 1, 1, 1 + 2 * std::tuple_size_v<decltype(FBattleEventCue::Args)>, 0, 2, 2, 2, 1, 13};
	}

	FSteppedBattleDisc::FSteppedBattleDisc(const FIso9660& InDisc)
		: Disc(InDisc)
		, Executable(Loaded(ReadBootExecutable(InDisc)))
		, Index(Loaded(FGameFileIndex::Read(*Executable)))
		, Tables(Loaded(FBattleTables::Load(InDisc.Image(), *Index)))
		, Program(Loaded(FBattleProgramTables::Load(InDisc.Image(), *Index)))
		, Growth(Loaded(FBattleGrowthTable::Load(InDisc.Image(), *Index)))
		, Events(Loaded(FBattleEventArchive::Load(InDisc.Image(), *Index)))
		, Arctangents(Loaded(FGteArctangents::Read(*Executable)))
		, Resident(LoadMesResident(InDisc))
	{
		auto Game = LoadNewGameState(InDisc.Image(), *Index, Resident.NameTables);
		REQUIRE(Game);
		NewGame = std::move(*Game);
	}

	FSteppedBattleDisc::~FSteppedBattleDisc() = default;

	FSteppedBattle::FSteppedBattle(const FSteppedBattleDisc& Disc, const FSteppedBattleStart& Start) : Game(*Disc.NewGame)
	{
		if (Start.Stage)
		{
			Start.Stage(Game);
		}
		Names = std::make_unique<FGameStateNames>(Game);
		Text.Font = &Disc.Resident.Font;
		Text.Tables = &Disc.Resident.NameTables;
		Text.State = Names.get();
		Text.ButtonMap = MesKernelButtonMap;
		FBattleStepShowTimes Times;
		Times.PlaybackFrames = Start.PlaybackFrames;
		Times.BlockFrames = Start.BlockFrames;
		Show = std::make_unique<FBattleStepShow>(Text, Times);

		const auto Map = LoadFieldMap(Disc.Disc.Image(), *Disc.Index, Start.Map);
		REQUIRE(Map);
		const std::size_t At = static_cast<std::size_t>(Start.Formation) * FBattleFormation::RecordSize;
		REQUIRE(Map->Encounters.size() >= At + FBattleFormation::RecordSize);
		FBattleRequest Request;
		std::copy_n(Map->Encounters.begin() + static_cast<std::ptrdiff_t>(At), FBattleFormation::RecordSize, Request.Formation.begin());
		Request.Formation[FlagsByte] = static_cast<uint8>(Request.Formation[FlagsByte] & ~(FormationFlags::NoBoarding | FormationFlags::NoEscape));
		FBattleRuntimeServices Services;
		Services.Image = &Disc.Disc.Image();
		Services.Index = Disc.Index.get();
		Services.Game = &Game;
		Services.Random = &Random;
		Services.Pad = &Pad;
		Services.Show = Show.get();
		Services.Tables = Disc.Tables.get();
		Services.Program = Disc.Program.get();
		Services.Growth = Disc.Growth.get();
		Services.Events = Disc.Events.get();
		Services.Arctangents = Disc.Arctangents.get();
		auto Begun = FBattleRuntime::Begin(Request, Services);
		REQUIRE(Begun);
		Battle = std::move(*Begun);
		RunUntil([this] { return !Battle->IsInTransition(); });
	}

	FSteppedBattle::~FSteppedBattle() = default;

	void FSteppedBattle::Frame(FPadState Held)
	{
		// The game's own clock stands still: it is one of the state's figures, and counts the frames.
		const int32 Count = Battle->VblanksPerFrame();
		for (int32 Vblank = 0; Vblank < Count; ++Vblank)
		{
			Pad.Vblank(Held, ++Vblanks);
		}
		Battle->Frame();
		Show->EndFrame();
		INFO("fault " << static_cast<int32>(Battle->Fault()));
		REQUIRE(Battle->Fault() == EBattleFault::None);
	}

	int32 FSteppedBattle::RunUntil(const std::function<bool()>& Done, int32 Limit)
	{
		int32 Frames = 0;
		while (!Done())
		{
			if (Frames >= Limit)
			{
				const FBattlePartyInput& Party = Context().Party;
				FAIL("not done after " << Limit << " frames: it asks " << static_cast<int32>(BattleAskOf(Context())) << (BattleListens(Context()) ? ", listening" : ", not listening")
										<< ", menu state " << static_cast<int32>(Party.MenuState) << ", " << static_cast<int32>(Party.Depth) << " routines deep, "
										<< static_cast<int32>(Party.ButtonCount) << " presses, " << static_cast<int32>(Party.ApLeft) << " AP");
			}
			Frame();
			++Frames;
		}
		return Frames;
	}

	void FSteppedBattle::Tap(EPadButton Button)
	{
		Frame(FPadState{FPadState::Bit(Button)});
		Frame();
	}

	FBattleContext& FSteppedBattle::Context()
	{
		return const_cast<FBattleContext&>(Battle->Context());
	}

	std::string FSteppedBattle::Digest() const
	{
		FOracleDigest Digest;
		DigestBattleState(Digest, Battle->Context(), Game, Random);
		return Digest.Hex();
	}

	std::vector<uint8> FSteppedBattle::TakeSounds()
	{
		std::vector<uint8> Calls;
		FOracleDigest Digest;
		Digest.KeepIn(&Calls);
		Show->Digest(Digest);
		std::vector<uint8> Sounds;
		constexpr std::size_t CountBytes = 2;
		for (std::size_t At = CountBytes; At < Calls.size();)
		{
			REQUIRE(Calls[At] < CallBytes.size());
			if (Calls[At] == SoundCall)
			{
				Sounds.push_back(Calls[At + 1]);
			}
			At += 1 + CallBytes[Calls[At]];
		}
		return Sounds;
	}
}
