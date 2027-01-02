#pragma once

#include "Battle/BattleTouch.h"
#include "Foundation/Types.h"

#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace Weltall
{
	class FBattleGameProgram;
	class FGameRun;
	class FGameSession;

	/** Where a battle stands. */
	enum class EBattlePhase : uint8
	{
		/** Everybody takes their places and an event may speak: nobody's time runs yet. */
		Before,
		Fought,
		/** Decided one way or the other: the last poses, an event's last words. */
		Ended,
		/** The result's screen counts up what was won. */
		Result,
		Over,
	};

	/** The elements, as the bits of FBattlePanelEnemy::Weaknesses. */
	enum class EBattleElement : uint8
	{
		Water = 0x01,
		Fire = 0x02,
		Earth = 0x04,
		Wind = 0x08,
		Dark = 0x10,
		Light = 0x20,
	};

	/** Something that ails a combatant or helps them. */
	struct FBattlePanelStatus
	{
		/** The two the disc has no words for. */
		static constexpr uint8 EtherHitsAll = 0x80;
		static constexpr uint8 CannotAct = 0x81;

		/** Which: the number of its words among the battle's messages, the same on every disc, or one of the two above. */
		uint8 Which = 0;
		bool bGood = false;
		/** How many more turns of their own it lasts; 0 for one that nothing counts, which lasts until it is healed or the battle ends. */
		uint8 Turns = 0;
		/** The disc's words for it: one or two for most, nearly thirty letters for the guards against an element, which many enemies have for good. Empty where a disc has none. */
		std::string Name;
	};

	/** A member of the party. */
	struct FBattlePanelMember
	{
		static constexpr uint8 NoGear = 0xFF;
		static constexpr int32 InfinityLevel = 4;
		/**
		 * Character of the two who fight beside the first member in a few of the story's battles, in gears of one kind. They
		 * are none of the characters and the game never names them, so Name is their gear's; of the portraits the battle's
		 * have one for them by this number, the menus' none.
		 */
		static constexpr uint8 Helper = 11;

		/** Somebody has this place; without them nothing else here means anything. */
		bool bThere = false;
		/** The character's number, and that of the one whose pictures they are drawn from as the player has them look. */
		uint8 Character = 0;
		uint8 Drawn = 0;
		/** They go by the port's other look for them (FCharacterLooks::IsId), which Name says already. */
		bool bId = false;
		std::string Name;
		/** The helpers' numbers, 1 and 2, as they have one name; 0 for everybody else. */
		uint8 Twin = 0;
		/** 0 for a helper, who has none. */
		int32 Level = 0;

		/** Their own, also while they are in their gear: its Ether takes their EP. */
		int32 Hp = 0;
		int32 MaxHp = 0;
		int32 Ep = 0;
		int32 MaxEp = 0;

		/** They fight in their gear: the blows are for it, and Statuses are its own. */
		bool bInGear = false;
		/** Their gear, whether they are in it or not. NoGear for none, as the story has it for a while: then the figures after it are 0. One member's is no gear but their own giant form. */
		uint8 Gear = NoGear;
		std::string GearName;
		int32 GearHp = 0;
		int32 GearMaxHp = 0;
		int32 Fuel = 0;
		/** 0 for the giant form, which takes none. */
		int32 MaxFuel = 0;
		/** The gear's attack level: 0 to 3, or InfinityLevel. In its own turn the one its Deathblows go by. */
		int32 AttackLevel = 0;
		/** In Infinity: its turns left, the one under way among them. */
		int32 InfinityTurns = 0;
		bool bBooster = false;

		/** How full the time gauge is, 0 to 1; full during their turn. */
		float Gauge = 0.0f;
		/** It is their turn, whoever decides what they do in it. */
		bool bActs = false;
		bool bDown = false;
		/** On guard until their next turn. */
		bool bDefending = false;
		/** The AP that a turn of theirs on foot begins with. */
		int32 TurnAp = 0;
		/** The AP kept back for the Combo menu: MostStoredAp, and any more are lost. */
		static constexpr int32 MostStoredAp = 28;
		int32 StoredAp = 0;
		/** What ails them first, then what helps. */
		std::vector<FBattlePanelStatus> Statuses;

		bool IsHelper() const { return Character == Helper; }
		bool HasGear() const { return Gear != NoGear; }
	};

	/** Something an enemy may leave behind, by its name on the disc, and how likely in percent: one enemy leaves one thing at the most. */
	struct FBattlePanelDrop
	{
		std::string Name;
		int32 Chance = 0;
	};

	/**
	 * An enemy who stands on the stage for all to see: never one that hides, has gone or has fled, nor one whose fall has been
	 * shown, nor one without any HP, who is there for an event's sake alone. The game tells nothing of them but most names:
	 * whether a page tells the rest is for the player's option to say.
	 */
	struct FBattlePanelEnemy
	{
		/** Who: their number in the battle, 3 to 10 (FBattlePanelTarget::Slot has the same). */
		uint8 Slot = 0;
		/** Empty for one whom the game itself never names, or whose name on the disc is no more than a box. */
		std::string Name;
		/** Their number among those of the same name, from 1 on, which they keep for the battle; 0 for one who is alone in it. */
		uint8 Twin = 0;
		/** One of the gears' size. */
		bool bInGear = false;
		int32 Hp = 0;
		int32 MaxHp = 0;
		/** Their HP are the most the game has, its way to keep up one who is not to be beaten, or not yet: they are no figure to show. */
		bool bEndless = false;
		/** EBattleElement bits: the elements that hurt them more by nature. Their guard against one element can make another hurt more besides: that is among Statuses, whose words say both. */
		uint8 Weaknesses = 0;
		/** Where they stand, to lay them out as the first screen does: X grows to its right and Z away from its viewer. Only their differences mean anything. */
		int32 X = 0;
		int32 Z = 0;
		/** It is their turn. */
		bool bActs = false;
		std::vector<FBattlePanelStatus> Statuses;
		/** What they leave when they are beaten, the likelier first; empty for one who has nothing. */
		std::vector<FBattlePanelDrop> Drops;

		bool IsWeakTo(EBattleElement Element) const { return (Weaknesses & static_cast<uint8>(Element)) != 0; }
	};

	/** The rest of what a gear's cockpit tells on the first screen, as its turn began. */
	struct FBattlePanelCockpit
	{
		/** There is one: the member who is asked fights in a gear. The one who fights as a giant has none. */
		bool bThere = false;
		/** Its power output. */
		int32 Output = 0;
		/** How likely a turn begun at attack level 3 is to bring Infinity, in percent. */
		int32 InfinityChance = 0;
		/** How much of its armour is broken, in percent. */
		int32 ArmorBroken = 0;
		int32 Agility = 0;
		/** The fuel that Charge adds: no more than there is room for. */
		int32 ChargeFuel = 0;
		/** Less than an eighth of its fuel is left. */
		bool bLowFuel = false;
	};

	/** A command of the acting member's rings. */
	struct FBattlePanelCommand
	{
		/** For FBattleTouch::Command. */
		EBattleRingCommand Command = EBattleRingCommand::Attack;
		/** It can be had: it is not switched off, and there is somebody to attack. The game refuses a touch on any other. */
		bool bEnabled = false;
		/** The game's cursor is on it. */
		bool bChosen = false;
		/** Its word as the rings have it, a frame of the battle HUD's sheet (EPanelSheet::Hud), other ones for some members; -1 for none. */
		int32 Picture = -1;
	};

	/** One of the attack mode's three buttons as it stands. */
	struct FBattlePanelPress
	{
		/** AP on foot, fuel in a gear (0 for the giant form): where the press would be a gear's Deathblow, the Deathblow's. */
		int32 Cost = 0;
		/** The battle would take it: there is enough left to pay for it, and nothing forbids it. */
		bool bPossible = false;
		/** For a member with guns: the shots left in the one this button fires; -1 for a button that fires none. */
		int32 Shots = -1;
		/** And what it is loaded with, by its name on the disc; empty for nothing. */
		std::string Ammunition{};
	};

	/** A Deathblow that the presses made so far still lead to. */
	struct FBattlePanelDeathblow
	{
		std::string Name;
		/** Its presses from the first, and how many of them are made: the presses of this turn are its beginning. */
		std::array<EBattlePress, FBattleTouch::MostPresses> Presses{};
		uint8 PressCount = 0;
		uint8 Done = 0;
		/** What the presses still to come cost together: AP on foot, fuel in a gear. */
		int32 Cost = 0;
		/** All of them can be made: there is enough to pay for them, in a gear its attack level is reached and the target a gear too. */
		bool bPossible = false;
		/** In a gear: the attack level it takes, 1 to 3 or FBattlePanelMember::InfinityLevel; 0 on foot. */
		int32 Level = 0;

		std::span<const EBattlePress> All() const { return std::span<const EBattlePress>(Presses).first(PressCount); }
		/** What is left of it, for FBattleTouch::Presses. */
		std::span<const EBattlePress> Left() const { return All().subspan(Done); }
	};

	/** The attack mode. */
	struct FBattlePanelAttack
	{
		/** In a gear the presses take fuel (FBattlePanelMember::Fuel), and a turn has two of them at the most. */
		bool bInGear = false;
		/** On foot: the AP left, and those the turn began with. */
		int32 Ap = 0;
		int32 ApAtStart = 0;
		/** By EBattlePress. */
		std::array<FBattlePanelPress, 3> Presses{};
		/** The presses made this turn, in order. */
		std::vector<EBattlePress> Made;
		/** The presses asked for by touch that the battle has not taken yet. */
		int32 Waiting = 0;
		/** Those learned that can still come of it, in the game's order: at first all, in a gear also those of a higher attack level than it has now. */
		std::vector<FBattlePanelDeathblow> Deathblows;
		/**
		 * On foot, the same of those not learned yet that the member could learn as they are now (TeachableDeathblowMask), as far
		 * as the AP of a turn reach: pressed, they are blows like any others, and practice. In a gear nothing is learned.
		 */
		std::vector<FBattlePanelDeathblow> Teachable;
		/** The member has no Deathblows of their own to build up to: any one press takes all the AP for a whole combo. */
		bool bWholeCombo = false;
		/** A press was made: the target stays. */
		bool bTargetLocked = false;
		/** Cancel ends the turn, a blow having been struck, the AP left being kept back; else it goes back to the ring. */
		bool bCancelEndsTurn = false;

		const FBattlePanelPress& Of(EBattlePress Press) const { return Presses[static_cast<std::size_t>(Press)]; }
	};

	/**
	 * What the attack mode's presses of the running turn have come to. It outlives the attack mode, which asks for nothing any
	 * more while the last blows fall, until the turn is over or its member is asked something else.
	 */
	struct FBattlePanelBlows
	{
		/** The turn has or had an attack mode; without it the rest is empty. */
		bool bThere = false;
		/** On foot: the AP left, and those the turn began with. */
		int32 Ap = 0;
		int32 ApAtStart = 0;
		/** The presses made, in order. */
		std::vector<EBattlePress> Made;
	};

	/** Whom an ability reaches when it is given a target. */
	enum class EBattleReach : uint8
	{
		One,
		/** All who stand together with the one chosen. */
		Group,
		/** Everybody among the targets. */
		All,
	};

	/** Whose side an ability is for, as the lists of the first screen say it. Some that are for the party can be given to an enemy too: the targets tell. */
	enum class EBattleSide : uint8
	{
		Party,
		Enemies,
		/** For whoever uses it. */
		Oneself,
	};

	/** A row of a list: an Ether, an item, a gear's Special, a Deathblow of the Combo menu. */
	struct FBattlePanelRow
	{
		/** For FBattleTouch::Row, PointAtRow and ComboCell. */
		uint8 Entry = 0;
		std::string Name;
		/** What it takes: EP, fuel, of the Combo menu the stored AP; 0 for an item. */
		int32 Cost = 0;
		/** An item's: how many there are. */
		int32 Count = 0;
		/** There is enough to pay for it, and somebody it could be for. */
		bool bUsable = false;
		/** The game's cursor is on it; while a target is asked for, it is what that is for. */
		bool bChosen = false;
		/** Whom it is for. */
		EBattleSide Side = EBattleSide::Party;
		EBattleReach Reach = EBattleReach::One;
		/** The help the first screen has for it, a line or two; none in the Combo menu. */
		std::array<std::string, 2> Help;
		/** Side and Reach in the disc's own abbreviations, as the first screen has them beside the help; none in the Combo menu. */
		std::string Whom;
		/** The percentage the first screen has beside it, for the member who has one: how surely it works. -1 for none. */
		int32 Chance = -1;
	};

	/** The Combo menu's own. */
	struct FBattlePanelCombo
	{
		/** The stored AP left to spend. */
		int32 Pool = 0;
		/** The Deathblows queued, in the order they will come, each by its row's Entry; as many as FBattleTouch::MostPresses. */
		std::vector<uint8> Queue;
		/** The cursor is not on a Deathblow but on the word to go. */
		bool bGoChosen = false;
	};

	/** Somebody who can be chosen. */
	struct FBattlePanelTarget
	{
		/** For FBattleTouch::AttackTarget, Target and PointAtTarget: a member's place (0 to 2) or an enemy's number (3 to 10). */
		uint8 Slot = 0;
		bool bEnemy = false;
		/** As the member's or the enemy's own (FBattlePanelEnemy::Name, Twin). */
		std::string Name;
		uint8 Twin = 0;
		/** Chosen as it stands: with EBattleReach::Group or All every one that it would reach. */
		bool bChosen = false;
		/** There for an event's sake alone, and nobody to be seen: only where the pad's cursor has found them. */
		bool bUnseen = false;
	};

	/**
	 * A battle as its player sees it, for a page to draw: copied from the battle's rules once a frame (FBattlePanelReader), so
	 * it can be read at any time, whatever has become of the battle since.
	 *
	 * The rules know what an action does before the first screen shows it. The figures do not run ahead of the screen: HP, EP,
	 * fuel, attack levels and statuses, and who has fallen, are as they were until the action has been played. Only what the
	 * acting member spends themselves goes down at once, as it does there, and in the attack mode an enemy's HP with each blow's number.
	 */
	struct FBattlePanelFigures
	{
		/** There is a battle to show. Not while its transition runs, nor before and after it; then nothing here means anything. */
		bool bValid = false;
		EBattlePhase Phase = EBattlePhase::Before;
		/** The game is paused: it stands as it is, and takes no touch until Start goes on. */
		bool bPaused = false;
		/**
		 * An event of the story plays: they speak or are led about, and the first screen of a console has nothing of the battle's
		 * instruments either. Some battles begin so, some end so, and a few of the story's films are nothing else.
		 */
		bool bScene = false;

		/** By their places, which the first screen's panels have too, from the left. From the battle's end on as they were last seen. */
		std::array<FBattlePanelMember, 3> Members;
		/** Those to be seen, in the order of their numbers. */
		std::vector<FBattlePanelEnemy> Enemies;

		/**
		 * What the battle asks of its player now, and what of the figures below goes with it; what does not is empty.
		 *
		 *   Ring       Commands.
		 *   Attack     Attack, and Targets: whom the presses can be for, once the first is made the one they are for.
		 *   EtherList, ItemList, Specials, Combo
		 *              Rows, with List saying which list's; for the Combo menu also Combo.
		 *   Target     Targets and Reach. List, Rows and Combo stay as they were, the row chosen being what the target is for.
		 *   PressOn    Nothing. The confirm button goes on: an event's message has been read, or in the Result phase a page of it.
		 */
		EBattleAsk Ask = EBattleAsk::Nothing;
		/** The place of the member who is asked; -1 while nobody is, as at PressOn. */
		int32 Actor = -1;
		/** The battle would take an answer in its next frame. A touch need not wait for it, but while this is false for long the first screen is busy. */
		bool bListens = false;
		/** A touch was taken and is still to be carried out. */
		bool bTouchWaits = false;

		/** The acting gear's, whatever is asked of its member. */
		FBattlePanelCockpit Cockpit;
		/** All seven of the member's two rings, those that cannot be had too: the first four stand around the inner one, the others around the outer. */
		std::vector<FBattlePanelCommand> Commands;
		FBattlePanelAttack Attack;
		/** Whatever is asked: the turn's presses so far. */
		FBattlePanelBlows Blows;
		EBattleAsk List = EBattleAsk::Nothing;
		/** What the list has, without its empty places. */
		std::vector<FBattlePanelRow> Rows;
		/** The place in the list that the game's cursor is on, numbered as the rows' Entry: it goes over the empty ones too, where no row is chosen. -1 without a list. */
		int32 Cursor = -1;
		FBattlePanelCombo Combo;
		EBattleReach Reach = EBattleReach::One;
		std::vector<FBattlePanelTarget> Targets;

		/** The enemy with that number among those to be seen; null for none. */
		WELTALLCORE_API const FBattlePanelEnemy* EnemyIn(uint8 Slot) const;
		/** The row the cursor is on; null for none. */
		WELTALLCORE_API const FBattlePanelRow* ChosenRow() const;
		/** The target the cursor is on, or the first of them where there are several; null for none. */
		WELTALLCORE_API const FBattlePanelTarget* ChosenTarget() const;
	};

	/**
	 * Keeps the figures of the battle that runs. A page has one and gives it every frame of the game's, drawn or not:
	 *
	 *     void FBattlePage::StartConsole(const FGameRun&) { Reader.Forget(); }
	 *     void FBattlePage::Follow(FGameRun& Game, bool, bool) { Reader.Follow(Game); }
	 *
	 * and draws and takes touches by Reader.Figures().
	 *
	 * It has to see each frame because the battle does not say when something has been shown; it goes by what the frames
	 * before were. Where it has missed some (the second screen was off), it takes everything as it stands once more, which
	 * in the middle of an action can be ahead of the first screen until the action is over.
	 */
	class FBattlePanelReader
	{
	public:
		WELTALLCORE_API FBattlePanelReader();
		WELTALLCORE_API ~FBattlePanelReader();
		FBattlePanelReader(const FBattlePanelReader&) = delete;
		FBattlePanelReader& operator=(const FBattlePanelReader&) = delete;

		/** The game ran a frame. */
		WELTALLCORE_API void Follow(const FGameRun& Game);
		/** The same of a battle by itself, null for none, in the session that runs it. */
		WELTALLCORE_API void Follow(const FBattleGameProgram* Program, const FGameSession& Session);

		/** The same object for as long as the reader lives; what its lists hold is written anew with each frame followed. */
		WELTALLCORE_API const FBattlePanelFigures& Figures() const;

		/** The console was started again: nothing read so far is good any more. */
		WELTALLCORE_API void Forget();

	private:
		struct FState;
		std::unique_ptr<FState> State;
	};
}
