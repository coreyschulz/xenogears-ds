#include "Battle/BattlePanelFigures.h"

#include "Battle/BattleContext.h"
#include "Battle/BattleDeathblowList.h"
#include "Battle/BattleGameState.h"
#include "Battle/BattleIdsForm.h"
#include "Battle/BattleOffer.h"
#include "Battle/BattlePartySteps.h"
#include "Battle/BattlePendingTouch.h"
#include "Battle/BattleProgram.h"
#include "Battle/BattleProgramShow.h"
#include "Battle/BattleResultState.h"
#include "Battle/BattleRuntime.h"
#include "Battle/BattleSteps.h"
#include "Battle/BattleTurnMachine.h"
#include "Battle/Show/BattleHudLists.h"
#include "Battle/Show/BattleRegurus.h"
#include "Foundation/LittleEndian.h"
#include "Game/BattleGameFiles.h"
#include "Game/BattleGameProgram.h"
#include "Game/CharacterSkills.h"
#include "Game/GameLoop.h"
#include "Game/GameRun.h"
#include "Game/GameSession.h"
#include "Game/IdsPictures.h"
#include "Menu/OptionsText.h"
#include "Text/MesCharacters.h"
#include "Text/MesText.h"
#include "Text/MessageTable.h"

#include <algorithm>
#include <limits>
#include <numeric>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace Weltall
{
	namespace
	{
		using namespace BattleParty;

		constexpr std::size_t PartySlots = FBattleContext::PartySlotCount;
		constexpr std::size_t AllSlots = FBattleContext::SlotCount;
		constexpr std::size_t EnemySlots = FBattleContext::EnemySlotCount;

		/** A combatant has fallen; the same bits in a gear's status word. */
		constexpr uint16 Fallen = 0xC000;
		/** An enemy the game never names, though its scene has a name for them. */
		constexpr uint16 Nameless = 0x0400;
		/** Both of these have none but the girl who stands behind the party, among the enemies for the rules alone. */
		constexpr uint16 StandsByParty = 0x0200 | Nameless;
		constexpr uint16 BoosterBuff = 0x8000;
		constexpr uint16 WeaknessBits = 0x3F;
		constexpr uint8 NeverReady = 0xFF;
		constexpr uint8 NoDeathblow = 0xFF;
		/** A member wears what makes every enemy leave the first of its two things for certain (FBattleCombatant::EquipmentFlags). */
		constexpr uint16 AlwaysDrops = 0x0800;

		/** Where a scene's file keeps the offset of its names. */
		constexpr std::size_t SceneNamesOffset = 0x30;

		/** The kernel's tables of names (FMesNameTables), and how many entries each owner has in them. */
		constexpr int32 AccessoryNames = 17;
		/** The lists' abbreviations, from this entry of the table on (BattleHudLists.h numbers them). */
		constexpr int32 LabelNames = 18;
		constexpr int32 FirstLabel = 10;
		constexpr int32 AbilityNames = 20;
		constexpr int32 ItemNames = 22;
		constexpr int32 WeaponNames = 23;
		constexpr int32 GearAttackNames = 28;
		constexpr int32 GearAbilityNames = 48;
		constexpr int32 GearPartNames = 50;
		constexpr int32 GearWeaponNames = 51;
		constexpr int32 SpecialNames = 52;
		/** The lists' help (FBattleHudResources::HelpTexts): two lines an entry. */
		constexpr int32 AbilityHelp = 0;
		constexpr int32 GearAbilityHelp = 1;
		constexpr int32 SpecialHelp = 2;
		constexpr int32 HelpLines = 2;

		/** The Combo menu's cell with the word to go, after its seven Deathblows. */
		constexpr uint8 ComboGoCell = 7;
		/** No press, after the last of a pattern and for the one that Infinity makes of its own accord as it opens. */
		constexpr uint8 NoButton = 0xFF;

		/** The table of names for a kind of thing that enemies leave (BattleDropKinds); -1 for none. */
		int32 DropNames(uint8 Kind)
		{
			switch (Kind)
			{
			case BattleDropKinds::Weapon: return WeaponNames;
			case BattleDropKinds::Accessory: return AccessoryNames;
			case BattleDropKinds::Item: return ItemNames;
			case BattleDropKinds::GearWeapon: return GearWeaponNames;
			case BattleDropKinds::GearPart: return GearPartNames;
			default: return -1;
			}
		}

		std::string TextOf(const FGameSession& Session, std::span<const uint8> Codes)
		{
			std::string Text = MesTextOfCodes(Codes, FMesCharacters::Of(Session.Text().Font.Encoding()));
			Text.erase(Text.find_last_not_of(' ') + 1);
			return Text;
		}

		/** The disc's words as a page writes them: each read from its table once in a battle, in which none of them change. */
		class FWords
		{
		public:
			void Forget() { Read.clear(); }

			const std::string& Entry(const FGameSession& Session, int32 Table, int32 Number)
			{
				return Keep(ESource::Tables, Table, Number, [&] { return TextOf(Session, Session.Text().NameTables.String(Table, Number)); });
			}

			/** One of the battle's messages, its words for the statuses among them. */
			const std::string& Message(const FGameSession& Session, int32 Number)
			{
				return Keep(ESource::Messages, 0, Number, [&] { return InTable(Session, Session.BattleFiles().HudResources.Messages, Number); });
			}

			/** A line of a list's help. */
			const std::string& Help(const FGameSession& Session, int32 List, int32 Number)
			{
				return Keep(ESource::Help, List, Number,
					[&] { return InTable(Session, Session.BattleFiles().HudResources.HelpTexts[static_cast<std::size_t>(List)], Number); });
			}

			const std::string& ItemHelp(const FGameSession& Session, int32 Item)
			{
				return Keep(ESource::ItemHelp, 0, Item, [&] { return InTable(Session, Session.BattleFiles().HudResources.ItemHelp, Item); });
			}

			/** A name from the scene's file: its enemies'. */
			const std::string& SceneName(const FGameSession& Session, const FBattleContext& Battle, int32 Number)
			{
				return Keep(ESource::Scene, 0, Number, [&] {
					const std::span<const uint8> Scene = Battle.SceneFile;
					const std::size_t At = Scene.size() >= SceneNamesOffset + 2 ? LittleEndian::ReadU16(Scene, SceneNamesOffset) : Scene.size();
					return At < Scene.size() ? InTable(Session, Scene.subspan(At), Number) : std::string{};
				});
			}

			/** The name a member or a gear goes by, which the player may have given them: by FGameState::Name's numbers. */
			const std::string& Given(const FGameSession& Session, int32 Number)
			{
				return Keep(ESource::Given, 0, Number, [&] { return TextOf(Session, Session.Game().Name(Number)); });
			}

			/** The name of the first member's other look, and with a word before it that of what it makes of a gear's Infinity. */
			const std::string& Id(const FGameSession& Session)
			{
				return Keep(ESource::Id, 0, 0, [&] { return TextOf(Session, IdsPictures::Name(Session.Text().Font.Encoding())); });
			}
			const std::string& TrueId(const FGameSession& Session)
			{
				return Keep(ESource::Id, 0, 1, [&] { return (Session.Text().Font.Encoding().IsJapanese() ? "真" : "True ") + Id(Session); });
			}

			const std::string& Deathblow(const FGameSession& Session, const FBattleContext& Battle, uint8 Slot, uint8 Number)
			{
				// One look's names or another's, which a member may change in the battle.
				const bool bFighter = Battle.IsIdsFighter(Slot);
				return Keep(bFighter ? ESource::Fighter : ESource::Tables, bFighter ? 0 : Battle.PartyLooks().Drawn(Battle.PartyCharacters[Slot]), Number,
					[&] { return TextOf(Session, DeathblowName(Battle, Session.Text().NameTables, Slot, Number)); });
			}

		private:
			enum class ESource : uint8
			{
				Tables,
				Messages,
				Help,
				ItemHelp,
				Scene,
				Given,
				Id,
				Fighter,
			};

			template <typename FReading>
			const std::string& Keep(ESource Source, int32 Table, int32 Number, FReading&& Reading)
			{
				const uint32 Key = static_cast<uint32>(Source) << 28 | static_cast<uint32>(Table & 0xFFF) << 16 | static_cast<uint32>(Number & 0xFFFF);
				if (const auto Found = Read.find(Key); Found != Read.end())
				{
					return Found->second;
				}
				return Read.emplace(Key, Reading()).first->second;
			}

			static std::string InTable(const FGameSession& Session, std::span<const uint8> Bytes, int32 Number)
			{
				const TResult<FMessageTable> Table = FMessageTable::Parse(Bytes);
				return Table && Number < Table->Count() && !Table->StartsPastBytes(Number) ? TextOf(Session, Table->String(Number)) : std::string{};
			}

			std::unordered_map<uint32, std::string> Read;
		};

		/** Everything a combatant's statuses are read from: the words of the body that takes the blows, theirs or their gear's. */
		struct FStatusWords
		{
			bool bInGear = false;
			uint16 Status = 0;
			uint16 Mental = 0;
			uint16 GearStatus = 0;
			uint8 ArmorBreak = 0;
			/** What helps for some turns, and what the equipment gives for good. */
			uint16 Buffs = 0;
			uint16 PermanentBuffs = 0;
			uint16 EtherBuffs = 0;
			uint16 PermanentEtherBuffs = 0;
			uint16 Elements = 0;
			uint16 PermanentElements = 0;
			std::array<uint8, FBattleCombatant::DurationCount> Durations{};

			bool operator==(const FStatusWords&) const = default;
		};

		FStatusWords StatusWordsOf(const FBattleCombatant& Combatant, bool bInGear)
		{
			const FBattleGearPart& Gear = Combatant.GearPart;
			FStatusWords Words;
			Words.bInGear = bInGear;
			Words.Status = Combatant.Status;
			Words.Mental = Combatant.Mental;
			Words.Durations = Combatant.Durations;
			if (bInGear)
			{
				Words.GearStatus = Gear.Status;
				Words.ArmorBreak = Gear.ArmorBreak;
				Words.Buffs = Gear.Buffs;
				Words.PermanentBuffs = Gear.PermanentBuffs;
				Words.Elements = Gear.Elements;
				Words.PermanentElements = Gear.PermanentElements;
				return Words;
			}
			Words.Buffs = Combatant.Buffs;
			Words.PermanentBuffs = Combatant.PermanentBuffs;
			Words.EtherBuffs = Combatant.EtherBuffs;
			Words.PermanentEtherBuffs = Combatant.PermanentEtherBuffs;
			Words.Elements = Combatant.Elements;
			Words.PermanentElements = Combatant.PermanentElements;
			return Words;
		}

		/** Writes a combatant's statuses over the list of the time before, whose memory it keeps. */
		class FStatusWriter
		{
		public:
			FStatusWriter(std::vector<FBattlePanelStatus>& InList, const FStatusWords& InWords, const FBattleContext& InBattle, const FGameSession& InSession, FWords& InTexts)
				: List(InList)
				, Words(InWords)
				, Battle(InBattle)
				, Session(InSession)
				, Texts(InTexts)
			{
			}

			void Write()
			{
				if (Words.bInGear)
				{
					WriteGear();
				}
				else
				{
					WriteOnFoot();
				}
				List.resize(Count);
			}

		private:
			/** The place of a count among Durations that a status does not have. */
			static constexpr int32 Uncounted = -1;

			void Add(uint8 Which, bool bGood, uint8 Turns)
			{
				if (Count == List.size())
				{
					List.emplace_back();
				}
				FBattlePanelStatus& Status = List[Count++];
				Status.bGood = bGood;
				Status.Turns = Turns;
				Status.Which = Which;
				switch (Which)
				{
				case FBattlePanelStatus::EtherHitsAll: Status.Name = OptionsText::SecondScreen::EtherHitsAll; break;
				case FBattlePanelStatus::CannotAct: Status.Name = OptionsText::SecondScreen::CannotAct; break;
				default: Status.Name = Texts.Message(Session, Which); break;
				}
			}

			uint8 TurnsOf(int32 Counter) const { return Counter == Uncounted ? uint8{0} : Words.Durations[static_cast<std::size_t>(Counter)]; }

			void Bad(uint16 Word, uint16 Bits, uint8 Which, int32 Counter = Uncounted)
			{
				if ((Word & Bits) != 0)
				{
					Add(Which, false, TurnsOf(Counter));
				}
			}

			/** What helps: no count goes for what the equipment gives. */
			void Good(uint16 Passing, uint16 Permanent, uint16 Bits, uint8 Which, int32 Counter = Uncounted)
			{
				if (((Passing | Permanent) & Bits) != 0)
				{
					Add(Which, true, (Permanent & Bits) == 0 ? TurnsOf(Counter) : uint8{0});
				}
			}

			/** The attack's element and the guard's, the same words on foot and in a gear. */
			void WriteElements(int32 AttackCounter, int32 GuardCounter)
			{
				constexpr std::array<std::pair<uint16, uint8>, 4> Attack{{{0x8000, 27}, {0x4000, 28}, {0x2000, 29}, {0x1000, 30}}};
				constexpr std::array<std::pair<uint16, uint8>, 4> Guard{{{0x0400, 31}, {0x0800, 32}, {0x0100, 33}, {0x0200, 34}}};
				for (const auto& [Bits, Which] : Attack)
				{
					Good(Words.Elements, Words.PermanentElements, Bits, Which, AttackCounter);
				}
				for (const auto& [Bits, Which] : Guard)
				{
					Good(Words.Elements, Words.PermanentElements, Bits, Which, GuardCounter);
				}
			}

			void WriteOnFoot()
			{
				const bool bRebalanced = Battle.Rebalanced();
				const uint16 Status = Words.Status;
				Bad(Status, 0x2000, 1);
				Bad(Status, 0x1000, 2, 1);
				Bad(Status, 0x0800, 3);
				Bad(Status, 0x0400, 4);
				Bad(Status, 0x0200, 5);
				Bad(Status, 0x0100, 6);
				if (bRebalanced)
				{
					Bad(Status, 0x0040, 0x28);
				}
				Bad(Status, 0x0001, 8);
				const uint16 Mental = Words.Mental;
				Bad(Mental, 0x2000, 9);
				Bad(Mental, 0x1000, 10, 2);
				if (bRebalanced)
				{
					Bad(Mental, 0x0800, 13);
				}
				else
				{
					Bad(Mental, 0x0800, 11, 3);
				}
				Bad(Mental, 0x0400, 12);
				Bad(Mental, 0x0200, 0x25);
				Bad(Mental, 0x0020, 7);
				Bad(Mental, 0x0001, 13);

				// Lying low is the member's own choice.
				Good(Status, 0, 0x0002, 0x31);
				const uint16 Buffs = Words.Buffs;
				const uint16 Always = Words.PermanentBuffs;
				const bool bAllCounted = Battle.RuleOptions.bEveryBuffExpires;
				Good(Buffs, Always, 0x8000, 14, 4);
				Good(Buffs, Always, 0x4000, 15, bRebalanced ? Uncounted : 5);
				Good(Buffs, Always, 0x2000, 16, bAllCounted ? 6 : Uncounted);
				Good(Buffs, Always, 0x1000, 17, bAllCounted ? 7 : Uncounted);
				Good(Buffs, Always, 0x0800, 18, bAllCounted ? 8 : Uncounted);
				const uint16 Ether = Words.EtherBuffs;
				const uint16 AlwaysEther = Words.PermanentEtherBuffs;
				Good(Ether, AlwaysEther, 0x8000, 21, 9);
				Good(Ether, AlwaysEther, 0x4000, 22, 10);
				Good(Ether, AlwaysEther, 0x1000, 24, 11);
				Good(Ether, AlwaysEther, 0x000A, 25);
				Good(Ether, AlwaysEther, 0x0005, 26);
				Good(Ether, AlwaysEther, 0x0400, FBattlePanelStatus::EtherHitsAll);
				WriteElements(12, 13);
			}

			void WriteGear()
			{
				const uint16 Status = Words.GearStatus;
				// The pilot's that reach the gear too: asleep, or not their own master, neither can do anything about it.
				if ((Status & 0x1000) != 0 || (Words.Mental & 0x2000) != 0)
				{
					Add(9, false, 0);
				}
				Bad(Words.Mental, 0x1000, 10);
				if ((Status & 0x0400) != 0 || (Words.Status & 0x2000) != 0)
				{
					Add(0x24, false, 0);
				}
				Bad(Status, 0x0200, 0x25, 1);
				Bad(Status, 0x0100, 0x26, 2);
				Bad(Status, 0x0080, 0x27, 3);
				if (Words.ArmorBreak != 0 || (Status & 0x0040) != 0)
				{
					Add(0x28, false, 0);
				}
				Bad(Status, 0x0020, 0x29, 4);
				Bad(Status, 0x0010, 0x2A, 5);
				Bad(Status, 0x0004, 0x2B);
				Bad(Status, 0x0001, FBattlePanelStatus::CannotAct);
				Bad(Words.Status, 0x0800, 3);

				// Booster and Infinity, in the same word, are figures of their own.
				const uint16 Buffs = Words.Buffs;
				const uint16 Always = Words.PermanentBuffs;
				Good(Buffs, Always, 0x1000, 0x2D, 10);
				Good(Buffs, Always, 0x0800, 0x2E);
				Good(Buffs, Always, 0x0400, 0x2F);
				Good(Buffs, Always, 0x0040, 0x15, 11);
				Good(Buffs, Always, 0x0020, 0x16, 12);
				Good(Buffs, Always, 0x000A, 0x19);
				Good(Buffs, Always, 0x0005, 0x1A);
				Good(Buffs, Always, 0x2000, FBattlePanelStatus::EtherHitsAll);
				const bool bExpire = Battle.RuleOptions.bGearElementsExpire;
				WriteElements(bExpire ? 7 : Uncounted, bExpire ? 8 : Uncounted);
			}

			std::vector<FBattlePanelStatus>& List;
			const FStatusWords& Words;
			const FBattleContext& Battle;
			const FGameSession& Session;
			FWords& Texts;
			std::size_t Count = 0;
		};

		/** The button of a press as the attack mode on foot records it. */
		EBattlePress PressOnFoot(uint8 Button)
		{
			switch (Button)
			{
			case BattleMenuEvents::Weak - BattleMenuEvents::Confirm: return EBattlePress::Weak;
			case BattleMenuEvents::Strong - BattleMenuEvents::Confirm: return EBattlePress::Strong;
			default: return EBattlePress::Fierce;
			}
		}

		/** The attack mode's presses of the turn; Lone is a gear's one press that the rules keep no record of. */
		void ListPresses(std::vector<EBattlePress>& Into, const FBattleContext& Battle, bool bInGear, std::optional<EBattlePress> Lone)
		{
			const FBattlePartyInput& Party = Battle.Party;
			Into.clear();
			for (std::size_t Press = 0; Press < std::min<std::size_t>(Party.ButtonCount, Party.Buttons.size()); ++Press)
			{
				if (Party.Buttons[Press] != NoButton)
				{
					Into.push_back(bInGear ? static_cast<EBattlePress>(Party.Buttons[Press]) : PressOnFoot(Party.Buttons[Press]));
				}
			}
			if (Lone)
			{
				Into.push_back(*Lone);
			}
		}

		EBattlePhase PhaseOf(const FBattleRuntime& Runtime)
		{
			if (Runtime.IsOver())
			{
				return EBattlePhase::Over;
			}
			if (Runtime.HasEnded())
			{
				return Runtime.Context().ResultRun.bScreen ? EBattlePhase::Result : EBattlePhase::Ended;
			}
			return Runtime.HasOpened() ? EBattlePhase::Fought : EBattlePhase::Before;
		}

		/** The frame of the HUD's sheet with a command's word, of those the battle's setup gives a member; Place is its FRingPlace::Picture. */
		int32 PictureOf(const FBattleHudTables& Tables, const FBattleContext& Battle, uint8 Slot, std::size_t Place)
		{
			constexpr uint8 NoPicture = 0xFF;
			constexpr std::size_t FirstOfGear = 8;
			constexpr std::size_t FirstOfGearsOuter = 12;
			const uint8 Character = Battle.Combatants[Slot].Character;
			uint8 Frame = NoPicture;
			if (Place >= FirstOfGearsOuter)
			{
				Frame = Tables.OuterGearIcons[Place - FirstOfGearsOuter];
			}
			else if (Place >= FirstOfGear)
			{
				Frame = (Battle.PartyCharacters[Slot] == ChuChu ? Tables.ChuChuGearIcons : Tables.GearIcons)[Place - FirstOfGear];
			}
			else if (Character < Tables.CharacterIcons.size())
			{
				Frame = Tables.CharacterIcons[Character][Place];
			}
			return Frame == NoPicture ? -1 : Frame;
		}

		/** The list that is open for what is asked: itself, or while a target is asked for the one it came from. */
		EBattleAsk ListOf(const FBattleContext& Battle, EBattleAsk Ask)
		{
			switch (Ask)
			{
			case EBattleAsk::EtherList:
			case EBattleAsk::ItemList:
			case EBattleAsk::Specials:
			case EBattleAsk::Combo: return Ask;
			case EBattleAsk::Target: break;
			default: return EBattleAsk::Nothing;
			}
			switch (Battle.Party.Routines[1].Routine)
			{
			case EBattlePartyRoutine::EtherMenu: return EBattleAsk::EtherList;
			case EBattlePartyRoutine::ItemMenu: return EBattleAsk::ItemList;
			case EBattlePartyRoutine::SpecialMenu: return EBattleAsk::Specials;
			case EBattlePartyRoutine::ComboMenu: return EBattleAsk::Combo;
			default: return EBattleAsk::Nothing;
			}
		}

		/** Asked for by one of the party's menus, not by a message or the result. */
		bool IsMenus(EBattleAsk Ask) { return Ask != EBattleAsk::Nothing && Ask != EBattleAsk::PressOn; }

		/** What a targeting word says of whom an ability is for. */
		EBattleSide SideOf(uint16 Word)
		{
			constexpr uint16 ActorAlone = 0x4000;
			constexpr uint16 Enemies = 0x1000;
			return (Word & ActorAlone) != 0 ? EBattleSide::Oneself : (Word & Enemies) != 0 ? EBattleSide::Enemies : EBattleSide::Party;
		}

		EBattleReach ReachOf(uint16 Word)
		{
			switch (Word & BattleOffer::ReachMask)
			{
			case BattleOffer::TakesAll: return EBattleReach::All;
			case BattleOffer::TakesGroup: return EBattleReach::Group;
			default: return EBattleReach::One;
			}
		}

		int32 MostHp(const FBattleContext& Battle, std::size_t Slot)
		{
			const FBattleCombatant& Combatant = Battle.Combatants[Slot];
			return Battle.Slots[Slot].InGear != 0 ? static_cast<int32>(Combatant.GearPart.MaxHp) : Combatant.MaxHp;
		}

		/** The elements that hurt a combatant more by nature. */
		uint8 WeaknessesOf(const FBattleContext& Battle, const FBattleCombatant& Combatant, bool bInGear)
		{
			uint16 Elements = Combatant.Weakness & WeaknessBits;
			if (Battle.Rebalanced())
			{
				// The data these rules are made for has weak points without the guard that brings one: to fire, water, wind and earth.
				constexpr std::array<std::pair<uint16, EBattleElement>, 4> WeakPoints{
					{{0x10, EBattleElement::Fire}, {0x20, EBattleElement::Water}, {0x40, EBattleElement::Wind}, {0x80, EBattleElement::Earth}}};
				const uint16 Word = bInGear ? Combatant.GearPart.Elements | Combatant.GearPart.PermanentElements : Combatant.Elements | Combatant.PermanentElements;
				for (const auto& [Bit, Element] : WeakPoints)
				{
					Elements |= (Word & Bit) != 0 ? static_cast<uint16>(Element) : uint16{0};
				}
			}
			return static_cast<uint8>(Elements);
		}

		/** An enemy on the stage for all to see, fallen or not. */
		bool IsOnStage(const FBattleContext& Battle, std::size_t Slot)
		{
			return Battle.InBattle[Slot] && Battle.Slots[Slot].Presence == 0 && !Battle.Escaped[Slot - PartySlots] && MostHp(Battle, Slot) != 0
				&& (Battle.Combatants[Slot].Traits & StandsByParty) != StandsByParty;
		}

		/** The member whose turn it is, for as long as the rules let them glow on the first screen: while the enemies answer it too. -1 for nobody. */
		int32 TurnOf(const FBattleContext& Battle)
		{
			if (!Battle.Turn.bRunning || !Battle.Turn.bActorGlow)
			{
				return -1;
			}
			return Battle.TurnActor < PartySlots ? Battle.TurnActor : Battle.ReactionTurnActor;
		}

		/** What Hp are to the member who fights as a giant once she has grown. */
		int32 GiantHp(uint16 Hp)
		{
			constexpr int32 Scale = 50;
			constexpr int32 Most = 99999;
			return std::min(Hp * Scale, Most);
		}

		bool HasFallen(const FBattleCombatant& Combatant, bool bInGear)
		{
			return ((bInGear ? Combatant.GearPart.Status : Combatant.Status) & Fallen) != 0;
		}

		int32 HpOf(const FBattleContext& Battle, std::size_t Slot)
		{
			const FBattleCombatant& Combatant = Battle.Combatants[Slot];
			return Battle.Slots[Slot].InGear != 0 ? static_cast<int32>(Combatant.GearPart.Hp) : Combatant.Hp;
		}

		/** Whether one of the attack mode's records is of a blow to that slot. */
		bool IsBlowTo(const FBattlePerformance& Record, std::size_t Slot)
		{
			// Codes from here on only direct the show, a walk or a wait: their records keep the results that were written there before.
			constexpr uint8 FirstDirection = 0xF3;
			return Record.Code < FirstDirection && Record.Results[Slot] != BattleResults::NoResult;
		}

		/** The first screen marks each number as it comes up. */
		bool IsNumberShown(const FBattlePerformance& Record, std::size_t Slot)
		{
			return Record.Amounts[Slot] == 0xFFFF;
		}
	}

	struct FBattlePanelReader::FState
	{
		/** What the frame at hand is read from. */
		struct FFrame
		{
			const FBattleRuntime& Runtime;
			const FBattleContext& Battle;
			const FGameSession& Session;
		};

		/** An enemy as they were first seen: when, and by which of the scene's names. */
		struct FKnownEnemy
		{
			uint8 Order = 0;
			uint8 Name = 0;
			bool bSeen = false;
			uint8 Twin = 0;
		};

		/** What a list's rows were written from; while it stays, so do they. */
		struct FRowsKey
		{
			EBattleAsk List = EBattleAsk::Nothing;
			uint8 Slot = 0;
			/** The EP, the fuel or the stored AP there are to pay with, and how many Deathblows are queued. */
			int32 Purse = 0;
			uint8 Queued = 0;

			bool operator==(const FRowsKey&) const = default;
		};

		void Follow(const FFrame& Frame);

		void FollowMember(const FFrame& Frame, std::size_t Slot, bool bRefreshes);
		void ReadMember(const FFrame& Frame, std::size_t Slot);
		void FollowSpending(const FFrame& Frame);
		void ReadEnemies(const FFrame& Frame);
		void ReadEnemy(const FFrame& Frame, FBattlePanelEnemy& Enemy, uint8 Slot);
		void ReadDrops(const FFrame& Frame, std::vector<FBattlePanelDrop>& Into, const FBattleCombatant& Combatant);
		void CountTwins(const FFrame& Frame);
		void ReadStatuses(const FFrame& Frame, std::vector<FBattlePanelStatus>& Into, std::size_t Slot, bool bInGear, bool bAnew);
		const std::string& EnemyName(const FFrame& Frame, std::size_t Slot);

		void ReadCockpit(const FFrame& Frame);
		void ReadCommands(const FFrame& Frame);
		void FollowLonePress(const FBattleContext& Battle);
		void ReadAttack(const FFrame& Frame);
		void ReadBlows(const FFrame& Frame);
		/** The enemies' HP, down to the last blow of the attack mode whose number has come up. */
		void FollowBlows(const FBattleContext& Battle);
		void ReadDeathblowsOnFoot(const FFrame& Frame, const BattleOffer::FAttack& Attack);
		/** The Deathblows whose bits Which has, as far as MostAp reach from a turn's start. */
		void WriteDeathblowsOnFoot(const FFrame& Frame, const BattleOffer::FAttack& Attack, std::vector<FBattlePanelDeathblow>& Rows, uint16 Which, int32 MostAp);
		void ReadGearDeathblows(const FFrame& Frame, const BattleOffer::FAttack& Attack);
		/** The presses of Row that are not made yet, as the rules would take them: what they cost, and whether all of them can be. */
		static void WeighPresses(const FFrame& Frame, BattleOffer::FAttack Attack, FBattlePanelDeathblow& Row);
		void ReadList(const FFrame& Frame);
		void WriteRows(const FFrame& Frame, EBattleAsk List);
		void WriteEther(const FFrame& Frame, uint8 Entry);
		void WriteItem(const FFrame& Frame, uint8 Entry);
		void WriteSpecial(const FFrame& Frame, uint8 Entry);
		void WriteComboCell(const FFrame& Frame, uint8 Entry);
		/** The row after the last one written, for an ability of that targeting word. */
		FBattlePanelRow& NextRow(uint8 Entry, uint16 Targeting);
		std::string WhomOf(const FFrame& Frame, const FBattlePanelRow& Row);
		void ReadTargets(const FFrame& Frame);

		FBattlePanelFigures Figures;
		FWords Words;
		/** The runtime's count at the last frame read, and the battle's scene. */
		uint32 FramesRun = 0;
		uint8 Scene = 0;
		/** The party's input, or what came of it, was under way at the last frame read. */
		bool bPartyActed = false;
		/** What each of the attack mode's records left the enemies of their HP, and how many records there were at the last frame read. */
		std::array<std::array<int32, FBattleContext::PerformanceCount>, EnemySlots> HpAfter{};
		std::size_t RecordCount = 0;
		/** The one press of a gear's turn that the rules keep no record of. */
		std::optional<EBattlePress> LonePress;
		std::array<FKnownEnemy, EnemySlots> Known{};
		uint8 KnownCount = 0;
		std::array<FStatusWords, AllSlots> StatusesFrom{};
		FRowsKey RowsFrom;
		std::size_t RowCount = 0;
	};

	void FBattlePanelReader::FState::Follow(const FFrame& Frame)
	{
		const FBattleContext& Battle = Frame.Battle;
		const bool bFirst = !Figures.bValid;
		const bool bEnded = Frame.Runtime.HasEnded();
		FramesRun = Frame.Runtime.FramesRun();
		Figures.bValid = true;
		Figures.Phase = PhaseOf(Frame.Runtime);
		Figures.bPaused = Frame.Runtime.Input().IsPaused() || Frame.Runtime.Input().IsWaitingForPad();
		Figures.bScene = Battle.bEventBattle && Battle.Party.InputMode == BattleInputModes::Messages;
		Figures.Ask = BattleAskOf(Battle);
		Figures.Actor = IsMenus(Figures.Ask) ? Battle.Party.Actor : -1;
		Figures.bListens = BattleListens(Battle);
		Figures.bTouchWaits = Frame.Runtime.PendingTouch().IsWaiting();

		// Between two turns all that was computed has been shown. So it has in the frame in which a member's turn has played to its
		// end, which the enemies' reactions, still to be computed, follow. Meanwhile only the member who chooses is sure to be as
		// they are shown, and the others when the first screen's panels are told of them; an enemy can be seen to fall after that.
		const bool bPartyActs = Battle.Turn.bRunning && Battle.Party.Depth > 0;
		const bool bAllShown = bFirst || (!bEnded && (!Battle.Turn.bRunning || (bPartyActed && !bPartyActs)));
		const bool bMembersShown = bAllShown || ShowsBattleTurn(Battle);
		const bool bChooses = IsMenus(Figures.Ask) && !(Figures.Ask == EBattleAsk::Attack && Battle.Party.bTargetLocked);
		bPartyActed = bPartyActs;
		if (!bEnded || bFirst)
		{
			for (std::size_t Slot = 0; Slot < PartySlots; ++Slot)
			{
				FollowMember(Frame, Slot, bMembersShown || (bChooses && Slot == Battle.Party.Actor));
			}
			FollowSpending(Frame);
		}
		if (bAllShown)
		{
			ReadEnemies(Frame);
		}
		for (std::size_t Slot = 0; Slot < PartySlots; ++Slot)
		{
			Figures.Members[Slot].bActs = TurnOf(Battle) == static_cast<int32>(Slot);
		}
		const int32 Acting = Battle.Turn.bRunning ? Battle.TurnActor : -1;
		for (FBattlePanelEnemy& Enemy : Figures.Enemies)
		{
			Enemy.bActs = Acting == Enemy.Slot;
		}

		ReadCockpit(Frame);
		ReadCommands(Frame);
		FollowLonePress(Battle);
		ReadAttack(Frame);
		ReadBlows(Frame);
		ReadList(Frame);
		ReadTargets(Frame);
	}

	void FBattlePanelReader::FState::FollowMember(const FFrame& Frame, std::size_t Slot, bool bRefreshes)
	{
		const FBattleContext& Battle = Frame.Battle;
		FBattlePanelMember& Member = Figures.Members[Slot];
		const bool bWasThere = std::exchange(Member.bThere, Battle.PartyCharacters[Slot] < FGameState::CharacterCount);
		if (!Member.bThere)
		{
			return;
		}
		if (bRefreshes || !bWasThere)
		{
			ReadMember(Frame, Slot);
		}
		Member.StoredAp = Battle.ApRecords[Slot].StoredAp;
		// As their menus close the rules let the gauge begin anew, though what they do is still to be seen.
		const bool bInTurn = TurnOf(Battle) == static_cast<int32>(Slot) && Battle.Party.Depth > 0;
		const float Full = static_cast<float>(static_cast<int16>(Battle.FullWaits[Slot]));
		const float Left = static_cast<float>(static_cast<int16>(Battle.Waits[Slot]));
		Member.Gauge = bInTurn ? 1.0f : Battle.Ready[Slot] == NeverReady || Full <= 0.0f ? 0.0f : std::clamp(1.0f - Left / Full, 0.0f, 1.0f);
	}

	void FBattlePanelReader::FState::ReadMember(const FFrame& Frame, std::size_t Slot)
	{
		const FBattleContext& Battle = Frame.Battle;
		const FBattleCombatant& Combatant = Battle.Combatants[Slot];
		// For a member without a gear the rules hold a copy of the first gear's figures.
		static const FBattleGearPart NoFigures;
		const bool bHasGear = Combatant.Gear < FGameState::GearCount;
		const FBattleGearPart& Gear = bHasGear ? Combatant.GearPart : NoFigures;
		FBattlePanelMember& Member = Figures.Members[Slot];
		const FCharacterLooks Looks = Battle.PartyLooks();
		// The rules keep the two helpers in the record of a character who has no part in it.
		const bool bHelper = Battle.bSpecialParty && Slot > 0;
		Member.Character = bHelper ? FBattlePanelMember::Helper : Battle.PartyCharacters[Slot];
		Member.Drawn = bHelper ? FBattlePanelMember::Helper : Looks.Drawn(Member.Character);
		Member.bId = Looks.IsId(Member.Character);
		Member.Twin = bHelper ? static_cast<uint8>(Slot) : uint8{0};
		Member.Level = bHelper ? 0 : Combatant.Level;
		Member.Hp = Combatant.Hp;
		Member.MaxHp = Combatant.MaxHp;
		Member.Ep = Combatant.Ep;
		Member.MaxEp = Combatant.MaxEp;
		Member.bInGear = Battle.ApRecords[Slot].InGear != 0;
		Member.bDown = HasFallen(Combatant, false) || (Member.bInGear && HasFallen(Combatant, true));
		Member.bDefending = (Combatant.BattleFlags & BattleFlags::Defending) != 0;
		Member.TurnAp = Battle.ApRecords[Slot].ApPerTurn;
		Member.Gear = bHasGear ? Combatant.Gear : FBattlePanelMember::NoGear;
		if (bHasGear)
		{
			Member.GearName = Words.Given(Frame.Session, FGameState::CharacterCount + Member.Gear);
		}
		else
		{
			Member.GearName.clear();
		}
		Member.Name = bHelper ? Member.GearName : Member.bId ? Words.Id(Frame.Session) : Words.Given(Frame.Session, Member.Character);
		Member.GearHp = static_cast<int32>(Gear.Hp);
		Member.GearMaxHp = static_cast<int32>(Gear.MaxHp);
		if (Member.Character == ChuChu && !Member.bInGear)
		{
			// Until she grows the rules have the giant that she would have been when the battle began.
			Member.GearHp = GiantHp(Combatant.Hp);
			Member.GearMaxHp = GiantHp(Combatant.MaxHp);
		}
		Member.Fuel = Gear.Fuel;
		Member.MaxFuel = Gear.MaxFuel;
		Member.bBooster = ((Battle.Rebalanced() ? Gear.PermanentBuffs : Gear.Buffs) & BoosterBuff) != 0;
		// The turn goes by the level it began at: Infinity begins with the turn after the one that brought it, and its last is under way when the count is out.
		const bool bInGearTurn = Member.bInGear && Battle.Turn.bRunning && Battle.TurnActor == Slot && IsMenus(Figures.Ask);
		Member.AttackLevel = bInGearTurn ? Battle.GearTurn.Level : Combatant.AttackLevel;
		constexpr std::size_t InfinityCounter = 6;
		Member.InfinityTurns = Member.AttackLevel != FBattlePanelMember::InfinityLevel ? 0 : Combatant.Durations[InfinityCounter] + (bInGearTurn ? 1 : 0);
		ReadStatuses(Frame, Member.Statuses, Slot, Member.bInGear, false);
	}

	void FBattlePanelReader::FState::FollowSpending(const FFrame& Frame)
	{
		const FBattlePartyInput& Party = Frame.Battle.Party;
		if (!Frame.Battle.Turn.bRunning || Party.Depth == 0 || Party.Routines[0].Routine != EBattlePartyRoutine::Turn || Party.Actor >= PartySlots)
		{
			return;
		}
		const FBattleCombatant& Combatant = Frame.Battle.Combatants[Party.Actor];
		FBattlePanelMember& Member = Figures.Members[Party.Actor];
		const bool bPerforms = Party.Depth > 2 && Party.Routines[2].Routine == EBattlePartyRoutine::PerformAbility;
		if (Party.MenuState == EState::GearAttackMode || Party.MenuState == EState::FadingGearAttackMode)
		{
			Member.Fuel = Combatant.GearPart.Fuel;
		}
		else if (Party.Depth > 1 && !bPerforms && Party.Routines[1].Routine == EBattlePartyRoutine::EtherMenu)
		{
			Member.Ep = Combatant.Ep;
		}
		else if (Party.Depth > 1 && !bPerforms && Party.Routines[1].Routine == EBattlePartyRoutine::SpecialMenu)
		{
			Member.Fuel = Combatant.GearPart.Fuel;
		}
	}

	void FBattlePanelReader::FState::ReadEnemies(const FFrame& Frame)
	{
		const FBattleContext& Battle = Frame.Battle;
		CountTwins(Frame);
		std::size_t Count = 0;
		for (std::size_t Slot = PartySlots; Slot < AllSlots; ++Slot)
		{
			if (!IsOnStage(Battle, Slot) || HasFallen(Battle.Combatants[Slot], Battle.Slots[Slot].InGear != 0))
			{
				continue;
			}
			if (Count == Figures.Enemies.size())
			{
				Figures.Enemies.emplace_back();
			}
			ReadEnemy(Frame, Figures.Enemies[Count++], static_cast<uint8>(Slot));
		}
		Figures.Enemies.resize(Count);
	}

	void FBattlePanelReader::FState::ReadEnemy(const FFrame& Frame, FBattlePanelEnemy& Enemy, uint8 Slot)
	{
		const FBattleContext& Battle = Frame.Battle;
		const FBattleCombatant& Combatant = Battle.Combatants[Slot];
		const FBattleSlot& Place = Battle.Slots[Slot];
		const bool bOther = Enemy.Slot != Slot;
		Enemy.Slot = Slot;
		Enemy.Name = EnemyName(Frame, Slot);
		Enemy.Twin = Known[Slot - PartySlots].Twin;
		Enemy.bInGear = Place.InGear != 0;
		Enemy.Hp = HpOf(Battle, Slot);
		Enemy.MaxHp = MostHp(Battle, Slot);
		Enemy.bEndless = BattleSteps::IsNotToBeBeaten(Combatant, Enemy.bInGear);
		Enemy.Weaknesses = WeaknessesOf(Battle, Combatant, Enemy.bInGear);
		Enemy.X = Place.Position.X;
		Enemy.Z = Place.Position.Z;
		ReadStatuses(Frame, Enemy.Statuses, Slot, Enemy.bInGear, bOther);
		ReadDrops(Frame, Enemy.Drops, Combatant);
	}

	void FBattlePanelReader::FState::ReadDrops(const FFrame& Frame, std::vector<FBattlePanelDrop>& Into, const FBattleCombatant& Combatant)
	{
		constexpr int32 Certain = 100;
		bool bAlways = false;
		for (std::size_t Slot = 0; Slot < PartySlots; ++Slot)
		{
			bAlways = bAlways || (Frame.Battle.Combatants[Slot].EquipmentFlags & AlwaysDrops) != 0;
		}
		// The second is only rolled for where the first was not left.
		const int32 First = bAlways ? Certain : std::min<int32>(Combatant.DropChances[0], Certain);
		const int32 Second = ((Certain - First) * std::min<int32>(Combatant.DropChances[1], Certain) + Certain / 2) / Certain;
		std::size_t Count = 0;
		const auto Add = [&](std::size_t Which, int32 Chance)
		{
			const int32 Table = DropNames(Combatant.DropKinds[Which]);
			if (Combatant.Drops[Which] == 0 || Chance <= 0 || Table < 0)
			{
				return;
			}
			const std::string& Name = Words.Entry(Frame.Session, Table, Combatant.Drops[Which]);
			if (Name.empty())
			{
				return;
			}
			if (Count > 0 && Into[0].Name == Name)
			{
				Into[0].Chance += Chance;
				return;
			}
			if (Count == Into.size())
			{
				Into.emplace_back();
			}
			Into[Count].Name = Name;
			Into[Count++].Chance = Chance;
		};
		Add(0, First);
		Add(1, Second);
		Into.resize(Count);
		if (Count == 2 && Into[1].Chance > Into[0].Chance)
		{
			std::swap(Into[0], Into[1]);
		}
	}

	const std::string& FBattlePanelReader::FState::EnemyName(const FFrame& Frame, std::size_t Slot)
	{
		static const std::string None;
		// The disc's name for some who are only there to be seen in a scene: the font's box alone, a mark in the text.
		constexpr std::string_view BoxAlone = "{box}";
		const bool bNamed = (Frame.Battle.Combatants[Slot].Traits & Nameless) == 0;
		const std::string& Name = bNamed ? Words.SceneName(Frame.Session, Frame.Battle, Frame.Battle.NameEntries[Slot]) : None;
		return Name == BoxAlone ? None : Name;
	}

	void FBattlePanelReader::FState::CountTwins(const FFrame& Frame)
	{
		const FBattleContext& Battle = Frame.Battle;
		bool bChanged = false;
		for (std::size_t Slot = PartySlots; Slot < AllSlots; ++Slot)
		{
			FKnownEnemy& Enemy = Known[Slot - PartySlots];
			if (!IsOnStage(Battle, Slot) || (Enemy.bSeen && Enemy.Name == Battle.NameEntries[Slot]))
			{
				continue;
			}
			// One who comes to the stage later goes behind those who were there: who has a number keeps it.
			Enemy.Order = Enemy.bSeen ? Enemy.Order : KnownCount++;
			Enemy.bSeen = true;
			Enemy.Name = Battle.NameEntries[Slot];
			bChanged = true;
		}
		if (!bChanged)
		{
			return;
		}
		for (std::size_t Which = 0; Which < Known.size(); ++Which)
		{
			uint8 Same = 0;
			uint8 Before = 0;
			for (std::size_t Other = 0; Known[Which].bSeen && Other < Known.size(); ++Other)
			{
				if (Known[Other].bSeen && EnemyName(Frame, Other + PartySlots) == EnemyName(Frame, Which + PartySlots))
				{
					++Same;
					Before += Known[Other].Order < Known[Which].Order ? 1 : 0;
				}
			}
			Known[Which].Twin = Same > 1 ? static_cast<uint8>(Before + 1) : uint8{0};
		}
	}

	void FBattlePanelReader::FState::ReadStatuses(const FFrame& Frame, std::vector<FBattlePanelStatus>& Into, std::size_t Slot, bool bInGear, bool bAnew)
	{
		const FStatusWords Now = StatusWordsOf(Frame.Battle.Combatants[Slot], bInGear);
		if (bAnew || Now != StatusesFrom[Slot])
		{
			StatusesFrom[Slot] = Now;
			FStatusWriter(Into, Now, Frame.Battle, Frame.Session, Words).Write();
		}
	}

	void FBattlePanelReader::FState::ReadCockpit(const FFrame& Frame)
	{
		constexpr uint16 LowFuelLamp = 0x0800;
		const FBattleContext& Battle = Frame.Battle;
		const FBattleGearTurn& Turn = Battle.GearTurn;
		FBattlePanelCockpit& Cockpit = Figures.Cockpit;
		const uint8 Slot = Battle.Party.Actor;
		if (!IsMenus(Figures.Ask) || Battle.ApRecords[Slot].InGear == 0 || Battle.PartyCharacters[Slot] == ChuChu)
		{
			Cockpit = {};
			return;
		}
		Cockpit.bThere = true;
		Cockpit.Output = Turn.ShownAttack;
		Cockpit.InfinityChance = Turn.InfinityChance;
		Cockpit.ArmorBroken = Turn.ArmorBreak;
		Cockpit.Agility = Turn.Agility;
		const FBattleGearPart& Gear = Battle.Combatants[Slot].GearPart;
		Cockpit.ChargeFuel = std::min<int32>(Turn.Charge, std::max(Gear.MaxFuel - Gear.Fuel, 0));
		Cockpit.bLowFuel = (Turn.Lamps & LowFuelLamp) != 0;
	}

	void FBattlePanelReader::FState::ReadCommands(const FFrame& Frame)
	{
		if (Figures.Ask != EBattleAsk::Ring)
		{
			Figures.Commands.clear();
			return;
		}
		const FBattleContext& Battle = Frame.Battle;
		const uint8 Slot = Battle.Party.Actor;
		const FBattleHudTables& Tables = Frame.Session.BattleFiles().HudResources.Tables;
		const std::span<const BattleOffer::FRingPlace> Ring = BattleOffer::Ring(Battle.ApRecords[Slot].InGear != 0);
		Figures.Commands.resize(Ring.size());
		for (std::size_t Index = 0; Index < Ring.size(); ++Index)
		{
			const BattleOffer::FRingPlace& Place = Ring[Index];
			FBattlePanelCommand& Command = Figures.Commands[Index];
			Command.Command = Place.Command;
			Command.bEnabled = BattleOffer::IsOffered(Battle, Slot, Place);
			Command.bChosen = Battle.Party.MenuState == Place.State || Battle.Party.MenuState == Place.OtherState;
			Command.Picture = PictureOf(Tables, Battle, Slot, static_cast<std::size_t>(Place.Picture));
		}
	}

	void FBattlePanelReader::FState::FollowLonePress(const FBattleContext& Battle)
	{
		// The rules keep no record of a gear's press that none can follow, beyond its attack level or on somebody on foot. The blow it
		// has struck is the button's own, counted from 1. An enemy who answers it strikes one of theirs: it is read as it is struck.
		const FBattlePartyInput& Party = Battle.Party;
		const bool bInGearTurn = Party.Actor < PartySlots && TurnOf(Battle) == Party.Actor && Battle.ApRecords[Party.Actor].InGear != 0;
		const int32 Struck = Battle.CurrentAttack - 1;
		if (!bInGearTurn || Party.GearHits == 0 || Party.ButtonCount != 0)
		{
			LonePress.reset();
		}
		else if (!LonePress && Party.Depth > 0 && Struck >= 0 && Struck <= static_cast<int32>(EBattlePress::Fierce))
		{
			LonePress = static_cast<EBattlePress>(Struck);
		}
	}

	void FBattlePanelReader::FState::ReadAttack(const FFrame& Frame)
	{
		FBattlePanelAttack& Attack = Figures.Attack;
		if (Figures.Ask != EBattleAsk::Attack)
		{
			// All of it but its lists' memory.
			FBattlePanelAttack None;
			None.Made.swap(Attack.Made);
			None.Deathblows.swap(Attack.Deathblows);
			None.Teachable.swap(Attack.Teachable);
			None.Made.clear();
			None.Deathblows.clear();
			None.Teachable.clear();
			Attack = std::move(None);
			return;
		}
		const FBattleContext& Battle = Frame.Battle;
		const FBattlePartyInput& Party = Battle.Party;
		const uint8 Slot = Party.Actor;
		const BattleOffer::FAttack Now = BattleOffer::AttackOf(Battle, Slot, BattleOffer::AttackTarget(Battle));
		Attack.bInGear = Now.bInGear;
		Attack.Ap = Now.bInGear ? 0 : Party.ApLeft;
		Attack.ApAtStart = Now.bInGear ? 0 : Party.ApAtStart;
		for (const EBattlePress Press : {EBattlePress::Weak, EBattlePress::Strong, EBattlePress::Fierce})
		{
			const BattleOffer::FPress Next = BattleOffer::NextPress(Battle, Now, Press);
			FBattlePanelPress& Figure = Attack.Presses[static_cast<std::size_t>(Press)];
			Figure.Cost = Next.Cost;
			Figure.bPossible = Next.bPossible;
			Figure.Shots = BattleOffer::ShotsLeft(Battle, Slot, Press);
			const uint8 Ammunition = BattleOffer::AmmunitionIn(Battle, Slot, Press);
			Figure.Ammunition = Ammunition != 0 ? Words.Entry(Frame.Session, WeaponNames, Ammunition) : std::string();
		}
		ListPresses(Attack.Made, Battle, Now.bInGear, LonePress);
		Attack.Waiting = Frame.Runtime.PendingTouch().PressesLeft();
		Attack.bWholeCombo = BattleOffer::IsWholeCombo(Battle, Slot);
		Attack.bTargetLocked = Party.bTargetLocked;
		Attack.bCancelEndsTurn = Now.bInGear ? Party.GearHits != 0 && Now.Level != InfinityLevel : Party.ApLeft != Party.ApAtStart;
		if (Now.bInGear)
		{
			ReadGearDeathblows(Frame, Now);
			Attack.Teachable.clear();
		}
		else
		{
			ReadDeathblowsOnFoot(Frame, Now);
		}
	}

	void FBattlePanelReader::FState::ReadBlows(const FFrame& Frame)
	{
		const FBattleContext& Battle = Frame.Battle;
		const FBattlePartyInput& Party = Battle.Party;
		FBattlePanelBlows& Blows = Figures.Blows;
		const bool bInTurn = Party.Actor < PartySlots && TurnOf(Battle) == Party.Actor;
		Blows.bThere = bInTurn && (Figures.Ask == EBattleAsk::Attack || (Blows.bThere && !IsMenus(Figures.Ask)));
		if (!Blows.bThere)
		{
			Blows.Ap = 0;
			Blows.ApAtStart = 0;
			Blows.Made.clear();
			RecordCount = 0;
			return;
		}
		const bool bInGear = Battle.ApRecords[Party.Actor].InGear != 0;
		Blows.Ap = bInGear ? 0 : Party.ApLeft;
		Blows.ApAtStart = bInGear ? 0 : Party.ApAtStart;
		ListPresses(Blows.Made, Battle, bInGear, LonePress);
		if (Party.Depth > 0)
		{
			FollowBlows(Battle);
		}
	}

	void FBattlePanelReader::FState::FollowBlows(const FBattleContext& Battle)
	{
		// Whoever strikes may stop when it is enough, so these do not wait for the turn's end. The rules count a blow and write
		// its record in one frame, and several of them before the first is seen.
		const std::size_t Before = RecordCount;
		RecordCount = std::min(static_cast<std::size_t>(Battle.PerformanceIndex), Battle.Performances.size());
		for (FBattlePanelEnemy& Enemy : Figures.Enemies)
		{
			std::array<int32, FBattleContext::PerformanceCount>& Left = HpAfter[Enemy.Slot - PartySlots];
			for (std::size_t Index = 0; Index < RecordCount; ++Index)
			{
				Left[Index] = Index < Before ? Left[Index] : HpOf(Battle, Enemy.Slot);
				const FBattlePerformance& Record = Battle.Performances[Index];
				if (IsBlowTo(Record, Enemy.Slot) && IsNumberShown(Record, Enemy.Slot))
				{
					Enemy.Hp = Left[Index];
				}
			}
		}
	}

	void FBattlePanelReader::FState::ReadDeathblowsOnFoot(const FFrame& Frame, const BattleOffer::FAttack& Attack)
	{
		const FBattleContext& Battle = Frame.Battle;
		const FBattleCombatant& Combatant = Battle.Combatants[Attack.Slot];
		if (Figures.Attack.bWholeCombo || Battle.Program == nullptr || Combatant.Character >= FBattleProgramTables::DeathblowListCount)
		{
			Figures.Attack.Deathblows.clear();
			Figures.Attack.Teachable.clear();
			return;
		}
		constexpr int32 AnyAp = std::numeric_limits<int32>::max();
		const uint16 Learned = BattleOffer::Learned(Battle, Attack.Slot, GameStateLayout::Skills::Deathblows);
		WriteDeathblowsOnFoot(Frame, Attack, Figures.Attack.Deathblows, Learned, AnyAp);
		// Who fights as Id has his Deathblows, and learns none.
		const uint16 Teachable = Battle.GameState == nullptr || Battle.IsIdsFighter(Attack.Slot) ? uint16{0}
			: TeachableDeathblowMask(Combatant.Character, Combatant.Level, Learned, IsUpperDeathblowTierOpen(*Battle.GameState), Battle.Balance.bDeathblowLevels, Battle.Growth);
		WriteDeathblowsOnFoot(Frame, Attack, Figures.Attack.Teachable, Teachable, Battle.Party.ApAtStart);
	}

	void FBattlePanelReader::FState::WriteDeathblowsOnFoot(const FFrame& Frame, const BattleOffer::FAttack& Attack, std::vector<FBattlePanelDeathblow>& Rows, uint16 Which, int32 MostAp)
	{
		const FBattleContext& Battle = Frame.Battle;
		const FBattlePartyInput& Party = Battle.Party;
		const uint8 Character = Battle.Combatants[Attack.Slot].Character;
		const auto ApOf = [](EBattlePress Press) { return static_cast<int32>(Press) + 1; };
		// The patterns of buttons that the presses so far begin and a Fierce one ends, by the Deathblow each performs.
		struct FReachable
		{
			uint8 Deathblow = NoDeathblow;
			uint8 Pattern = 0;
		};
		std::array<FReachable, FBattleProgramTables::PatternCount> Reachable{};
		std::size_t Count = 0;
		for (uint8 Pattern = 0; Pattern < FBattleProgramTables::PatternCount; ++Pattern)
		{
			const auto& Buttons = Battle.Program->Patterns[Pattern];
			const uint8 Deathblow = Battle.Program->Deathblows[Character][Pattern];
			const auto Made = std::span<const uint8>(Party.Buttons).first(Party.ButtonCount);
			const int32 Ap = std::accumulate(Buttons.begin(), std::find(Buttons.begin(), Buttons.end(), NoButton), ApOf(EBattlePress::Fierce),
				[&ApOf](int32 Sum, uint8 Button) { return Sum + ApOf(PressOnFoot(Button)); });
			if (BattleOffer::HasLearned(Which, Deathblow) && Ap <= MostAp && std::equal(Made.begin(), Made.end(), Buttons.begin()))
			{
				Reachable[Count++] = {Deathblow, Pattern};
			}
		}
		std::sort(Reachable.begin(), Reachable.begin() + static_cast<std::ptrdiff_t>(Count),
			[](const FReachable& Left, const FReachable& Right) { return Left.Deathblow != Right.Deathblow ? Left.Deathblow < Right.Deathblow : Left.Pattern < Right.Pattern; });
		Rows.resize(Count);
		for (std::size_t Index = 0; Index < Count; ++Index)
		{
			FBattlePanelDeathblow& Row = Rows[Index];
			Row.Name = Words.Deathblow(Frame.Session, Battle, Attack.Slot, Reachable[Index].Deathblow);
			Row.PressCount = 0;
			for (const uint8 Button : Battle.Program->Patterns[Reachable[Index].Pattern])
			{
				if (Button == NoButton || Row.PressCount + 1u >= Row.Presses.size())
				{
					break;
				}
				Row.Presses[Row.PressCount++] = PressOnFoot(Button);
			}
			Row.Presses[Row.PressCount++] = EBattlePress::Fierce;
			Row.Done = Party.ButtonCount;
			Row.Level = 0;
			WeighPresses(Frame, Attack, Row);
		}
	}

	void FBattlePanelReader::FState::ReadGearDeathblows(const FFrame& Frame, const BattleOffer::FAttack& Attack)
	{
		const FBattleContext& Battle = Frame.Battle;
		std::vector<FBattlePanelDeathblow>& Rows = Figures.Attack.Deathblows;
		std::size_t Count = 0;
		const int32 Names = GearAttackNames + BattleRegurus::NamingGear(Battle.PartyLooks().PerformingGear(Battle.Combatants[Attack.Slot].Gear));
		const auto Add = [&](uint8 At, std::span<const EBattlePress> Presses, uint8 Done, int32 Level) {
			if (!BattleOffer::HasGearAttack(Battle, Attack.Slot, At))
			{
				return;
			}
			if (Count == Rows.size())
			{
				Rows.emplace_back();
			}
			FBattlePanelDeathblow& Row = Rows[Count++];
			Row.Name = Words.Entry(Frame.Session, Names, Battle.Program->GearAttacks[At]);
			std::copy(Presses.begin(), Presses.end(), Row.Presses.begin());
			Row.PressCount = static_cast<uint8>(Presses.size());
			Row.Done = Done;
			Row.Level = Level;
			WeighPresses(Frame, Attack, Row);
		};
		constexpr std::array<EBattlePress, 3> Buttons{EBattlePress::Weak, EBattlePress::Strong, EBattlePress::Fierce};
		if (Attack.Level == InfinityLevel)
		{
			for (const EBattlePress Press : Buttons)
			{
				Add(BattleOffer::InfinityAttack(Press), std::array{Press}, 0, FBattlePanelMember::InfinityLevel);
			}
		}
		else
		{
			const bool bBegun = Attack.First != BattleOffer::FAttack::NoPress;
			for (const EBattlePress First : Buttons)
			{
				// Some gears never rise to the levels that their pilot has learned Deathblows for.
				const int32 Level = static_cast<int32>(First) + 1;
				if (Level > Battle.Combatants[Attack.Slot].MaxAttackLevel || (bBegun && Attack.First != static_cast<uint8>(First)))
				{
					continue;
				}
				for (const EBattlePress Second : Buttons)
				{
					Add(BattleOffer::FollowUp(First, Second), std::array{First, Second}, bBegun ? 1 : 0, Level);
				}
			}
		}
		Rows.resize(Count);
	}

	void FBattlePanelReader::FState::WeighPresses(const FFrame& Frame, BattleOffer::FAttack Attack, FBattlePanelDeathblow& Row)
	{
		Row.Cost = 0;
		Row.bPossible = true;
		for (const EBattlePress Press : Row.Left())
		{
			const BattleOffer::FPress Next = BattleOffer::NextPress(Frame.Battle, Attack, Press);
			Row.Cost += Next.Cost;
			Row.bPossible = Row.bPossible && Next.bPossible;
			Attack = BattleOffer::After(Attack, Press, Next);
		}
	}

	void FBattlePanelReader::FState::ReadList(const FFrame& Frame)
	{
		const FBattlePartyInput& Party = Frame.Battle.Party;
		FBattlePanelCombo& Combo = Figures.Combo;
		const EBattleAsk List = ListOf(Frame.Battle, Figures.Ask);
		Figures.List = List;
		Combo.Queue.clear();
		Figures.Cursor = -1;
		if (List == EBattleAsk::Nothing)
		{
			Figures.Rows.clear();
			RowsFrom = {};
			Combo.Pool = 0;
			Combo.bGoChosen = false;
			return;
		}
		const bool bCombo = List == EBattleAsk::Combo;
		const FBattleCombatant& Payer = Frame.Battle.Combatants[Party.Actor];
		FRowsKey From{List, Party.Actor, 0, bCombo ? Party.Combo.Queued : uint8{0}};
		switch (List)
		{
		case EBattleAsk::EtherList: From.Purse = Payer.Ep; break;
		case EBattleAsk::Specials: From.Purse = Payer.GearPart.Fuel; break;
		case EBattleAsk::Combo: From.Purse = Party.Combo.Pool; break;
		default: break;
		}
		if (From != RowsFrom)
		{
			RowsFrom = From;
			WriteRows(Frame, List);
		}
		// The Specials' list has no rows to scroll, and leaves the count of those another list scrolled as it was.
		const int32 Cursor = bCombo ? Party.Combo.Cursor : Party.List.Cell + (List == EBattleAsk::Specials ? 0 : Party.List.TopRow * 2);
		Figures.Cursor = Cursor;
		for (FBattlePanelRow& Row : Figures.Rows)
		{
			Row.bChosen = Row.Entry == Cursor;
		}
		Combo.Pool = bCombo ? Party.Combo.Pool : 0;
		Combo.bGoChosen = bCombo && Cursor == ComboGoCell;
		if (bCombo)
		{
			const std::size_t Queued = std::min<std::size_t>(Party.Combo.Queued, Party.ComboCells.size());
			Combo.Queue.assign(Party.ComboCells.begin(), Party.ComboCells.begin() + static_cast<std::ptrdiff_t>(Queued));
		}
	}

	void FBattlePanelReader::FState::WriteRows(const FFrame& Frame, EBattleAsk List)
	{
		RowCount = 0;
		switch (List)
		{
		case EBattleAsk::EtherList:
			for (uint8 Entry = 0; Entry < BattleOffer::EtherEntries; ++Entry)
			{
				WriteEther(Frame, Entry);
			}
			break;
		case EBattleAsk::ItemList:
			for (uint8 Entry = 0; Entry < BattleOffer::ItemEntries; ++Entry)
			{
				WriteItem(Frame, Entry);
			}
			break;
		case EBattleAsk::Specials:
			for (uint8 Entry = 0; Entry < BattleOffer::SpecialEntries; ++Entry)
			{
				WriteSpecial(Frame, Entry);
			}
			break;
		case EBattleAsk::Combo:
			for (uint8 Entry = 0; Entry < ComboGoCell; ++Entry)
			{
				WriteComboCell(Frame, Entry);
			}
			break;
		default: break;
		}
		Figures.Rows.resize(RowCount);
	}

	FBattlePanelRow& FBattlePanelReader::FState::NextRow(uint8 Entry, uint16 Targeting)
	{
		if (RowCount == Figures.Rows.size())
		{
			Figures.Rows.emplace_back();
		}
		FBattlePanelRow& Row = Figures.Rows[RowCount++];
		Row.Entry = Entry;
		Row.Cost = 0;
		Row.Count = 0;
		Row.Chance = BattleOffer::NoChance;
		Row.Side = SideOf(Targeting);
		Row.Reach = ReachOf(Targeting);
		Row.Help[0].clear();
		Row.Help[1].clear();
		Row.Whom.clear();
		return Row;
	}

	std::string FBattlePanelReader::FState::WhomOf(const FFrame& Frame, const FBattlePanelRow& Row)
	{
		using namespace BattleHudLists;
		const int32 Side = Row.Side == EBattleSide::Oneself ? GearKindLabel : Row.Side == EBattleSide::Enemies ? AllKindLabel : OneKindLabel;
		const int32 Reach = Row.Reach == EBattleReach::One ? OneTargetLabel : Row.Reach == EBattleReach::All ? AllTargetsLabel : PartyTargetLabel;
		return Words.Entry(Frame.Session, LabelNames, FirstLabel + Side) + ' ' + Words.Entry(Frame.Session, LabelNames, FirstLabel + Reach);
	}

	void FBattlePanelReader::FState::WriteEther(const FFrame& Frame, uint8 Entry)
	{
		const FBattleContext& Battle = Frame.Battle;
		const uint8 Slot = Battle.Party.Actor;
		if (!BattleOffer::HasEther(Battle, Slot, Entry))
		{
			return;
		}
		const FBattleCombatant& Combatant = Battle.Combatants[Slot];
		const FBattleCommand& Command = BattleOffer::EtherCommand(Battle, Slot, Entry);
		const bool bOnFoot = Battle.ApRecords[Slot].InGear == 0;
		FBattlePanelRow& Row = NextRow(Entry, Command.Targeting);
		Row.Whom = WhomOf(Frame, Row);
		Row.Cost = Command.EpCost;
		Row.bUsable = Command.EpCost <= Combatant.Ep && BattleOffer::HasTarget(Battle, Command.Targeting);
		Row.Chance = BattleOffer::EtherChance(Battle, Slot, Entry);
		if (BattleIdsForm::IsAddedEntry(Battle, Slot, Entry))
		{
			// The port's own, which no disc has words for: those the first screen has.
			const std::string& Form = Words.Id(Frame.Session);
			Row.Name = Form;
			if (Frame.Session.Text().Font.Encoding().IsJapanese())
			{
				Row.Help = {"3ターンのあいだ", Form + "になる"};
			}
			else
			{
				Row.Help = {Words.Given(Frame.Session, Battle.PartyCharacters[Slot]) + " becomes " + Form + " for", "three turns."};
			}
			return;
		}
		Row.Name = bOnFoot ? Words.Entry(Frame.Session, AbilityNames, Combatant.Character * BattleOffer::EtherEntries + Entry)
						   : Words.Entry(Frame.Session, GearAbilityNames, Combatant.Gear * BattleOffer::EtherEntries + Entry);
		const uint8 Character = Battle.PartyCharacters[Slot];
		const int32 Owner = bOnFoot ? Character : BattleGameState::CharacterRecord(*Battle.GameState, Character)[GameStateLayout::Character::Gear];
		for (std::size_t Line = 0; Line < Row.Help.size(); ++Line)
		{
			Row.Help[Line] = Words.Help(Frame.Session, bOnFoot ? AbilityHelp : GearAbilityHelp,
				(Owner * BattleOffer::EtherEntries + Entry) * HelpLines + static_cast<int32>(Line));
		}
	}

	void FBattlePanelReader::FState::WriteItem(const FFrame& Frame, uint8 Entry)
	{
		const FBattleContext& Battle = Frame.Battle;
		const uint8 Item = Battle.ListedItems[Entry];
		if (Item == 0 || Item >= Battle.Items.size())
		{
			return;
		}
		const uint16 Targeting = Battle.Items[Item].Targeting;
		FBattlePanelRow& Row = NextRow(Entry, Targeting);
		Row.Whom = WhomOf(Frame, Row);
		Row.Name = Words.Entry(Frame.Session, ItemNames, Item);
		Row.Count = Battle.ListedCounts[Entry];
		Row.bUsable = BattleOffer::HasTarget(Battle, Targeting);
		Row.Help[0] = Words.ItemHelp(Frame.Session, Item);
	}

	void FBattlePanelReader::FState::WriteSpecial(const FFrame& Frame, uint8 Entry)
	{
		const FBattleContext& Battle = Frame.Battle;
		const uint8 Slot = Battle.Party.Actor;
		if (!BattleOffer::HasSpecial(Battle, Slot, Entry))
		{
			return;
		}
		const FBattleCombatant& Combatant = Battle.Combatants[Slot];
		const FBattleCommand& Command = BattleOffer::SpecialCommand(Battle, Slot, Entry);
		const int32 Number = Combatant.Gear * BattleOffer::SpecialEntries + Entry;
		FBattlePanelRow& Row = NextRow(Entry, Command.Targeting);
		Row.Whom = WhomOf(Frame, Row);
		Row.Name = Battle.IsTrueId(Slot, Entry) ? Words.TrueId(Frame.Session) : Words.Entry(Frame.Session, SpecialNames, Number);
		Row.Cost = Command.FuelCost;
		Row.bUsable = Command.FuelCost <= Combatant.GearPart.Fuel && BattleOffer::HasTarget(Battle, Command.Targeting);
		for (std::size_t Line = 0; Line < Row.Help.size(); ++Line)
		{
			Row.Help[Line] = Words.Help(Frame.Session, SpecialHelp, Number * HelpLines + static_cast<int32>(Line));
		}
	}

	void FBattlePanelReader::FState::WriteComboCell(const FFrame& Frame, uint8 Entry)
	{
		const FBattleContext& Battle = Frame.Battle;
		const FBattleComboMenu& Combo = Battle.Party.Combo;
		if (Combo.Offered[Entry] == NoDeathblow)
		{
			return;
		}
		constexpr uint16 AtOneEnemy = 0x1000;
		FBattlePanelRow& Row = NextRow(Entry, AtOneEnemy);
		Row.Name = Words.Deathblow(Frame.Session, Battle, Battle.Party.Actor, Combo.Offered[Entry]);
		Row.Cost = Combo.Costs[Entry];
		Row.bUsable = Combo.Queued < Battle.Party.ComboQueue.size() && Combo.Costs[Entry] <= Combo.Pool;
	}

	void FBattlePanelReader::FState::ReadTargets(const FFrame& Frame)
	{
		const FBattleContext& Battle = Frame.Battle;
		const FBattlePartyInput& Party = Battle.Party;
		const FBattleTargeting& Targeting = Battle.Targeting;
		const auto BitOf = [](std::size_t Slot) { return Slot < AllSlots ? static_cast<uint16>(1u << Slot) : uint16{0}; };
		Figures.Reach = EBattleReach::One;
		uint16 Slots = 0;
		uint16 Chosen = 0;
		std::size_t Pointed = Targeting.Target;
		if (Figures.Ask == EBattleAsk::Attack)
		{
			Pointed = BattleOffer::AttackTarget(Battle);
			Chosen = BitOf(Pointed);
			Slots = Chosen;
			// Until the first press and once the mode has listed whom it can reach, the others too.
			if (!Party.bTargetLocked && BattleOffer::PlaceOf(Party.MenuState) == nullptr)
			{
				for (std::size_t Index = 0; Index < std::min<std::size_t>(Targeting.Count, Targeting.List.size()); ++Index)
				{
					Slots |= BitOf(Targeting.List[Index]);
				}
			}
		}
		else if (Figures.Ask == EBattleAsk::Target)
		{
			Slots = Targeting.Candidates;
			Chosen = BitOf(Targeting.Target);
			Figures.Reach = ReachOf(Party.Select.Word);
			if (Figures.Reach == EBattleReach::All)
			{
				Chosen = Slots;
			}
			else if (Figures.Reach == EBattleReach::Group)
			{
				for (std::size_t Slot = 0; Slot < AllSlots && Targeting.Target < AllSlots; ++Slot)
				{
					Chosen |= Battle.Slots[Slot].Group == Battle.Slots[Targeting.Target].Group ? BitOf(Slot) : uint16{0};
				}
			}
		}
		std::size_t Count = 0;
		for (std::size_t Slot = 0; Slot < AllSlots; ++Slot)
		{
			// The rules' cursor also finds those who are there for an event's sake alone, whom nobody sees.
			const bool bUnseen = Slot >= PartySlots && Slot != Pointed && !IsOnStage(Battle, Slot);
			if ((Slots & BitOf(Slot)) == 0 || bUnseen)
			{
				continue;
			}
			if (Count == Figures.Targets.size())
			{
				Figures.Targets.emplace_back();
			}
			FBattlePanelTarget& Target = Figures.Targets[Count++];
			Target.Slot = static_cast<uint8>(Slot);
			Target.bEnemy = Slot >= PartySlots;
			Target.Name = Target.bEnemy ? EnemyName(Frame, Slot) : Figures.Members[Slot].Name;
			Target.Twin = Target.bEnemy ? Known[Slot - PartySlots].Twin : Figures.Members[Slot].Twin;
			Target.bChosen = (Chosen & BitOf(Slot)) != 0;
			Target.bUnseen = Target.bEnemy && MostHp(Battle, Slot) == 0;
		}
		Figures.Targets.resize(Count);
	}

	const FBattlePanelEnemy* FBattlePanelFigures::EnemyIn(uint8 Slot) const
	{
		const auto Found = std::find_if(Enemies.begin(), Enemies.end(), [Slot](const FBattlePanelEnemy& Enemy) { return Enemy.Slot == Slot; });
		return Found != Enemies.end() ? &*Found : nullptr;
	}

	const FBattlePanelRow* FBattlePanelFigures::ChosenRow() const
	{
		const auto Found = std::find_if(Rows.begin(), Rows.end(), [](const FBattlePanelRow& Row) { return Row.bChosen; });
		return Found != Rows.end() ? &*Found : nullptr;
	}

	const FBattlePanelTarget* FBattlePanelFigures::ChosenTarget() const
	{
		const auto Found = std::find_if(Targets.begin(), Targets.end(), [](const FBattlePanelTarget& Target) { return Target.bChosen; });
		return Found != Targets.end() ? &*Found : nullptr;
	}

	FBattlePanelReader::FBattlePanelReader() : State(std::make_unique<FState>()) {}

	FBattlePanelReader::~FBattlePanelReader() = default;

	void FBattlePanelReader::Follow(const FGameRun& Game)
	{
		const FGameSession* const Session = Game.Session();
		if (Session == nullptr || Game.Loop() == nullptr)
		{
			Forget();
			return;
		}
		Follow(Game.Loop()->Battle(), *Session);
	}

	void FBattlePanelReader::Follow(const FBattleGameProgram* Program, const FGameSession& Session)
	{
		if (Program == nullptr || Program->Runtime().IsInTransition())
		{
			Forget();
			return;
		}
		const FBattleRuntime& Runtime = Program->Runtime();
		const FBattleContext& Battle = Runtime.Context();
		// Another battle, or frames of this one that were not followed.
		if (Runtime.FramesRun() - State->FramesRun > 1 || Battle.Formation.Scene != State->Scene)
		{
			Forget();
			State->Scene = Battle.Formation.Scene;
		}
		State->Follow({Runtime, Battle, Session});
	}

	const FBattlePanelFigures& FBattlePanelReader::Figures() const
	{
		return State->Figures;
	}

	void FBattlePanelReader::Forget()
	{
		if (State->Figures.bValid)
		{
			// In its place, where whoever reads the figures finds them.
			*State = FState{};
		}
	}
}
