#pragma once

#include "Battle/BattleRuntime.h"
#include "Game/GameState.h"
#include "Game/PsxRandom.h"
#include "Input/KernelPad.h"
#include "Input/PadState.h"
#include "Support/BattleStepShow.h"
#include "Text/MesResident.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Weltall
{
	class FBattleEventArchive;
	class FBattleGrowthTable;
	class FBattleProgramTables;
	class FBattleTables;
	class FGameFileIndex;
	class FGameStateNames;
	class FIso9660;
	class FPsxExecutable;
	struct FGteArctangents;
}

namespace Weltall::Testing
{
	/** What the battles of a test read from the disc, read once for all of them. */
	struct FSteppedBattleDisc
	{
		explicit FSteppedBattleDisc(const FIso9660& InDisc);
		~FSteppedBattleDisc();

		const FIso9660& Disc;
		std::unique_ptr<FPsxExecutable> Executable;
		std::unique_ptr<FGameFileIndex> Index;
		std::unique_ptr<FBattleTables> Tables;
		std::unique_ptr<FBattleProgramTables> Program;
		std::unique_ptr<FBattleGrowthTable> Growth;
		std::unique_ptr<FBattleEventArchive> Events;
		std::unique_ptr<FGteArctangents> Arctangents;
		FMesResident Resident;
		std::optional<FGameState> NewGame;
	};

	/** The battle to begin. */
	struct FSteppedBattleStart
	{
		/** The field map whose encounters it is one of, and which of them. */
		int32 Map = 0;
		int32 Formation = 0;
		/** Changes the new game it is begun from. */
		std::function<void(FGameState&)> Stage;
		/** The frames its playback takes and those the rules wait for: a few, as the real show's are many. */
		uint8 PlaybackFrames = 3;
		uint8 BlockFrames = 2;
	};

	/**
	 * A battle run frame by frame by its rules, the pad and the step oracle's show: nothing in it draws rand() but the rules,
	 * and none of its figures count the frames a turn takes. Two begun alike and given the same choices stay alike to the last
	 * number, however long making them takes.
	 */
	class FSteppedBattle
	{
	public:
		/** Begun, its transition over. The formation's own bars on boarding and on escaping are lifted. */
		FSteppedBattle(const FSteppedBattleDisc& Disc, const FSteppedBattleStart& Start);
		~FSteppedBattle();

		void Frame(FPadState Held = {});
		/** Frames until Done, asked before each; the frames run. The test fails after Limit. */
		int32 RunUntil(const std::function<bool()>& Done, int32 Limit = 600);
		/** A button pressed for a frame, and the frame after it, whose rules read the press. */
		void Tap(EPadButton Button);

		FBattleRuntime& Runtime() { return *Battle; }
		/** The rules' memory, which a test also stages. */
		FBattleContext& Context();

		/** Everything the rules keep but the menus' own state, with the game's state and rand()'s seed. */
		std::string Digest() const;
		/** The numbers of the sounds the rules asked for since the last call. */
		std::vector<uint8> TakeSounds();

	private:
		FGameState Game;
		std::unique_ptr<FGameStateNames> Names;
		FPsxRandom Random{0x1234};
		FKernelPad Pad;
		FMesContext Text;
		std::unique_ptr<FBattleStepShow> Show;
		std::unique_ptr<FBattleRuntime> Battle;
		uint32 Vblanks = 0;
	};
}
