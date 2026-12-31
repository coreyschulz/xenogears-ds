#include "SecondScreen/FieldMarks.h"

#include "Field/EventActorState.h"
#include "Field/EventContext.h"
#include "Field/EventInstructionSet.h"
#include "Field/EventScripts.h"
#include "Field/EventVariables.h"
#include "Field/FieldActor.h"
#include "Field/FieldCutscenes.h"
#include "Field/FieldMessages.h"
#include "Text/MesCharacters.h"
#include "Text/MesText.h"

#include <algorithm>
#include <initializer_list>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace Weltall
{
	namespace
	{
		constexpr int32 TalkScript = 2;
		constexpr int32 TouchScript = 3;

		/** In a value operand: a constant in its low bits rather than a variable's address. */
		constexpr int32 ConstantValue = 0x8000;
		/** In the number of a map to go to: the party goes there in its gears. */
		constexpr int32 InGears = 0x4000;
		/** From it up a map's number is a place on the world map. */
		constexpr int32 FirstWorldMapPlace = 0x400;
		/** From it up the world map's scenes are its own and nobody travels there: what a telescope shows, and what the story does. */
		constexpr int32 FirstShownScene = 8;

		/** Variables by their addresses: the story's progress, and the leader's place, which the field writes every tick. */
		constexpr int32 StoryProgress = 0x000;
		constexpr int32 LeaderX = 0x01E;
		constexpr int32 LeaderZ = 0x020;
		/** The story's own lie between those the field writes and the map's scratch (FEventVariables). */
		constexpr int32 FirstOfStory = 0x048;
		constexpr int32 FirstOfMap = FEventVariables::SavedCount * 2;

		/** The flags byte of a test, of what sets a variable and of the way to the world map: the operands that are constants, and which test it is. */
		constexpr int32 ConstantSides = 0xF0;
		constexpr int32 SecondIsConstant = 0x40;
		constexpr int32 FourthIsConstant = 0x10;
		constexpr int32 TestBits = 0x0F;

		/** The bit of a message's style that leaves the window around its letters out. */
		constexpr int32 NoBackground = 0x40;

		/** How many instructions of a script are looked at: a door's are a dozen, and what comes later is a scene. */
		constexpr int32 InstructionsRead = 160;
		constexpr std::size_t JumpBytes = 3;
		/** An instruction's script operand: the script's number below its priority. */
		constexpr int32 ScriptBits = 0x1F;

		/** What a figure is written with, narrow and, as the Japanese script has them, wide. */
		constexpr std::string_view Digits = "0123456789０１２３４５６７８９";
		constexpr std::string_view Signs = "+-＋－ー ";

		bool IsNamed(const FEventInstruction& Instruction, std::initializer_list<std::string_view> Names)
		{
			return std::ranges::find(Names, Instruction.Shape->Name) != Names.end();
		}

		std::optional<int32> Constant(const FEventInstruction& Instruction, std::size_t Operand)
		{
			const int32 Value = Instruction.Values[Operand] & 0xFFFF;
			return (Value & ConstantValue) != 0 ? std::optional(Value & ~ConstantValue) : std::nullopt;
		}

		bool IsWay(const FFieldMark& Mark)
		{
			return Mark.Kind == EFieldMark::Exit || Mark.Kind == EFieldMark::WorldMap;
		}

		/** A variable against a constant. */
		struct FComparison
		{
			int32 Variable = 0;
			int32 Constant = 0;
			int32 Test = 0;
		};

		/** What an If compares, where it is a variable with a constant. */
		std::optional<FComparison> ComparisonOf(const FEventInstruction& Instruction)
		{
			if (Instruction.Shape->Opcode != EventOpcode::If || (Instruction.Flags() & ConstantSides) != SecondIsConstant)
			{
				return std::nullopt;
			}
			return FComparison{Instruction.Values[0], static_cast<int16>(Instruction.Values[1]), Instruction.Flags() & TestBits};
		}

		/** The If instruction's tests, by their numbers (EventTestName). */
		bool Holds(int32 A, int32 Test, int32 B)
		{
			switch (Test)
			{
			case 0:
				return A == B;
			case 1:
			case 7:
				return A != B;
			case 2:
				return A > B;
			case 3:
				return A < B;
			case 4:
				return A >= B;
			case 5:
				return A <= B;
			case 6:
			case 9:
				return (A & B) != 0;
			case 8:
				return (A | B) != 0;
			case 10:
				return (~A & B) != 0;
			default:
				return false;
			}
		}

		/** Narrows Stretch to where a test of the leader's place holds; false for any other instruction. */
		bool Narrow(const FEventInstruction& Instruction, FFieldStretch& Stretch)
		{
			const std::optional<FComparison> Asked = ComparisonOf(Instruction);
			if (!Asked || (Asked->Variable != LeaderX && Asked->Variable != LeaderZ) || Asked->Test < 2 || Asked->Test > 5)
			{
				return false;
			}
			const bool bX = Asked->Variable == LeaderX;
			const bool bAbove = Asked->Test % 2 == 0;
			(bX ? bAbove ? Stretch.Left : Stretch.Right : bAbove ? Stretch.Near : Stretch.Far) = Asked->Constant;
			return true;
		}

		/** Where the scripts begin: behind the table of the map's entrances, whose places read as instructions would hide the first of them. */
		std::size_t FirstScript(const FEventScripts& Scripts)
		{
			if (!Scripts.Entrance(0))
			{
				return 0;
			}
			std::size_t First = Scripts.CodeSize();
			for (int32 Actor = 0; Actor < Scripts.ActorCount(); ++Actor)
			{
				for (int32 Script = 0; Script < FEventScripts::ScriptsPerActor; ++Script)
				{
					const std::size_t Entry = Scripts.EntryPoint(Actor, Script);
					First = Entry != 0 ? std::min(First, Entry) : First;
				}
			}
			return First;
		}

		/** Reads scripts for marks. */
		class FReader
		{
		public:
			FReader(const FEventScripts& InScripts, const FEventVariables* InStory)
				: Scripts(InScripts), Story(InStory), Code(InScripts.Code(), InScripts.CodeSize()), Seen(InScripts.CodeSize(), 0)
			{
				FindBareWindows();
			}

			/** What the script from Entry on does for a player who starts it, an exit before anything else it may do: as the story stands, or else at another time. */
			std::optional<FFieldMark> Read(std::size_t Entry, int32 Actor)
			{
				bJudges = Story != nullptr;
				std::optional<FFieldMark> Found = ReadOrHear(Entry);
				if (!Found && bJudges)
				{
					bJudges = false;
					Found = ReadOrHear(Entry);
					if (Found)
					{
						Found->bOpen = false;
					}
				}
				if (Found)
				{
					Found->Actor = Actor;
				}
				return Found;
			}

			std::vector<std::pair<uint32, uint16>> TakeJudgedBy() { return std::move(JudgedBy); }

		private:
			/** An instruction to be read, and what comes before it. */
			struct FStep
			{
				std::size_t Offset = 0;
				/** It is another actor's, which the script started. */
				bool bStarted = false;
				/** How many lines the player has been told, and whether people spoke any: a machine's stand in the middle of the screen. */
				int32 Told = 0;
				bool bSpoken = false;
				/** The message told, if it is the only one and only a name (FFieldMark::Label). */
				int32 Label = FFieldMark::None;
				/** The player has been asked to press a button or to choose. */
				bool bAsked = false;
			};

			/** A variable of the map given a value. */
			struct FSignal
			{
				int32 Variable = 0;
				int32 Value = 0;

				bool operator==(const FSignal&) const = default;
			};

			/**
			 * What the script does by itself, or by other actors' it starts, or, where all it does is to tell the map's by a
			 * variable that the leader is there, what those do then.
			 */
			std::optional<FFieldMark> ReadOrHear(std::size_t Entry)
			{
				std::optional<FFieldMark> Found = ReadFrom(Entry, false);
				if (!Found)
				{
					Found = ReadFrom(Entry, true);
				}
				if (Found || !bOnlySignals)
				{
					return Found;
				}
				for (const FSignal& Signal : std::exchange(Signals, {}))
				{
					for (std::size_t Offset = FirstScript(Scripts); Offset < Code.size();)
					{
						const std::optional<FEventInstruction> Instruction = ReadEventInstruction(Code, Offset);
						Offset += Instruction ? Instruction->Length : 1;
						const std::optional<FComparison> Asked = Instruction ? ComparisonOf(*Instruction) : std::nullopt;
						if (Asked && Asked->Test == 0 && FSignal{Asked->Variable, Asked->Constant} == Signal)
						{
							if (std::optional<FFieldMark> Heard = ReadFrom(Offset, false); Heard && IsWay(*Heard))
							{
								return Heard;
							}
						}
					}
				}
				return std::nullopt;
			}

			/** Reads from Entry on, and, with bStarts, the scripts that starts. */
			std::optional<FFieldMark> ReadFrom(std::size_t Entry, bool bStarts)
			{
				++Pass;
				Pending.assign(1, {.Offset = Entry});
				Signals.clear();
				bOnlySignals = true;
				std::optional<FFieldMark> Found;
				for (int32 Left = InstructionsRead; Left > 0 && !Pending.empty(); --Left)
				{
					FStep Step = Pending.back();
					Pending.pop_back();
					if (Step.Offset >= Code.size() || Seen[Step.Offset] == Pass)
					{
						continue;
					}
					Seen[Step.Offset] = Pass;
					const std::optional<FEventInstruction> Instruction = ReadEventInstruction(Code, Step.Offset);
					if (!Instruction)
					{
						continue;
					}
					if (std::optional<FFieldMark> Mark = MarkOf(*Instruction))
					{
						// What another actor does once it has said something is a scene, unless the player was asked for it.
						if (Step.bStarted && Step.Told > 0 && !Step.bAsked)
						{
							continue;
						}
						if (IsWay(*Mark))
						{
							// So is where people take the party after a talk: whoever keeps a door has a line to say, no more.
							if (Story != nullptr && Step.Told > 1 && Step.bSpoken && !Step.bAsked)
							{
								continue;
							}
							Mark->Label = Step.Label;
							return Mark;
						}
						Found = Found ? Found : Mark;
						continue;
					}
					if (!EndsReading(*Instruction))
					{
						Follow(*Instruction, Step, bStarts);
					}
				}
				return Found;
			}

			/** Where actors have their windows without anything around the letters from then on, each to the end of its scripts. */
			void FindBareWindows()
			{
				for (std::size_t Offset = FirstScript(Scripts); Offset < Code.size();)
				{
					const std::optional<FEventInstruction> Instruction = ReadEventInstruction(Code, Offset);
					if (Instruction && IsNamed(*Instruction, {"SetWindowLayoutVar"}) && (Constant(*Instruction, 4).value_or(0) & NoBackground) != 0)
					{
						std::size_t End = Code.size();
						for (int32 Actor = 0; Actor < Scripts.ActorCount(); ++Actor)
						{
							const std::size_t First = Scripts.EntryPoint(Actor, 0);
							End = First > Offset ? std::min(End, First) : End;
						}
						BareWindows.push_back({Offset, End});
					}
					Offset += Instruction ? Instruction->Length : 1;
				}
			}

			/** The message an instruction shows, if it shows it without a window around the letters. */
			std::optional<int32> BareMessageOf(const FEventInstruction& Instruction) const
			{
				for (int32 Operand = 0; Operand + 1 < Instruction.Operands->Count; ++Operand)
				{
					if (Instruction.Operands->Kinds[static_cast<std::size_t>(Operand)].Kind == EEventOperand::Message)
					{
						const int32 Style = Instruction.Values[static_cast<std::size_t>(Operand) + 1];
						const bool bBare = Style != 0 ? (Style & NoBackground) != 0
							: std::ranges::any_of(BareWindows, [&](const std::pair<std::size_t, std::size_t>& Where) { return Instruction.Offset >= Where.first && Instruction.Offset < Where.second; });
						return bBare ? std::optional(Instruction.Values[static_cast<std::size_t>(Operand)]) : std::nullopt;
					}
				}
				return std::nullopt;
			}

			static std::optional<FFieldMark> MarkOf(const FEventInstruction& Instruction)
			{
				const auto Exit = [&](std::size_t MapOperand)
				{
					FFieldMark Mark;
					const std::optional<int32> Map = Constant(Instruction, MapOperand);
					Mark.Map = Map ? *Map & ~InGears : FFieldMark::None;
					Mark.Kind = Mark.Map >= FirstWorldMapPlace ? EFieldMark::WorldMap : EFieldMark::Exit;
					Mark.Entrance = Constant(Instruction, MapOperand + 1).value_or(FFieldMark::None);
					return Mark;
				};
				if (IsNamed(Instruction, {"ChangeMap", "ChangeMapTransition"}))
				{
					return Exit(0);
				}
				if (IsNamed(Instruction, {"EnterDoor", "DoorExit"}))
				{
					return Exit(1);
				}
				if (IsNamed(Instruction, {"ExitToWorldMap"}) && ((Instruction.Flags() & FourthIsConstant) == 0 || Instruction.Values[3] < FirstShownScene))
				{
					return FFieldMark{.Kind = EFieldMark::WorldMap, .Entrance = (Instruction.Flags() & SecondIsConstant) != 0 ? Instruction.Values[1] : FFieldMark::None};
				}
				if (IsNamed(Instruction, {"OpenMainMenu"}))
				{
					return FFieldMark{.Kind = EFieldMark::Save};
				}
				if (IsNamed(Instruction, {"OpenShop"}))
				{
					return FFieldMark{.Kind = EFieldMark::Shop};
				}
				if (IsNamed(Instruction, {"OpenGearShop"}))
				{
					return FFieldMark{.Kind = EFieldMark::GearShop};
				}
				return std::nullopt;
			}

			/** What the player is shown or met with ends what a place does by itself. A shop's keeper asks before it opens. */
			static bool EndsReading(const FEventInstruction& Instruction)
			{
				return IsNamed(Instruction, {"Battle", "BattleThenMap", "PlayMovie", "ExitToWorldMap"});
			}

			/** What a variable of the story holds. */
			int32 Held(int32 Address)
			{
				const std::pair Known(static_cast<uint32>(Address), Story->Raw(static_cast<uint32>(Address)));
				if (std::ranges::find(JudgedBy, Known) == JudgedBy.end())
				{
					JudgedBy.push_back(Known);
				}
				return Story->Get(static_cast<uint32>(Address), Scripts);
			}

			static bool IsOfStory(int32 Address) { return Address == StoryProgress || (Address >= FirstOfStory && Address < FirstOfMap); }

			/** Whether a test of the story's holds, so that the script goes on, or not, so that it jumps; none for one of anything else. */
			std::optional<bool> Judge(const FEventInstruction& Instruction)
			{
				if (IsNamed(Instruction, {"IfAccLess", "IfAccGreater", "IfAccEqual"}))
				{
					const std::optional<int32> Than = Constant(Instruction, 0);
					const int32 Progress = Held(StoryProgress);
					const int32 Test = IsNamed(Instruction, {"IfAccEqual"}) ? 0 : IsNamed(Instruction, {"IfAccGreater"}) ? 2 : 3;
					return Than ? std::optional(Holds(Progress, Test, *Than)) : std::nullopt;
				}
				if (IsNamed(Instruction, {"IfFlag"}))
				{
					const int32 Address = Instruction.Values[0] >> 4;
					return IsOfStory(Address) ? std::optional((Held(Address) >> (Instruction.Values[0] & 0xF) & 1) != 0) : std::nullopt;
				}
				const std::optional<FComparison> Asked = ComparisonOf(Instruction);
				if (!Asked || !IsOfStory(Asked->Variable))
				{
					return std::nullopt;
				}
				const bool bUnsigned = Scripts.IsVariableUnsigned(static_cast<uint32>(Asked->Variable));
				return Holds(Held(Asked->Variable), Asked->Test, bUnsigned ? Asked->Constant & 0xFFFF : Asked->Constant);
			}

			void Follow(const FEventInstruction& Instruction, FStep Step, bool bStarts)
			{
				const std::size_t Next = Instruction.Offset + Instruction.Length;
				const auto GoTo = [&](std::size_t Offset)
				{
					Step.Offset = Offset;
					Pending.push_back(Step);
				};
				const bool bTest = Instruction.Shape->Name.starts_with("If");
				if (IsNamed(Instruction, {"SetVar"}) && (Instruction.Flags() & SecondIsConstant) != 0 && Instruction.Values[0] >= FirstOfMap)
				{
					Signals.push_back({Instruction.Values[0], static_cast<int16>(Instruction.Values[1])});
				}
				else
				{
					bOnlySignals &= bTest || IsNamed(Instruction, {"Jump", "End", "ExtendBudget"});
				}
				Step.bAsked |= IsNamed(Instruction, {"MessageChoice", "IfButtonHeld", "IfButtonLatched"});
				if (Instruction.Shape->Name.starts_with("Message"))
				{
					++Step.Told;
					Step.bSpoken |= !IsNamed(Instruction, {"MessageCentered"});
					Step.Label = Step.Told == 1 ? BareMessageOf(Instruction).value_or(FFieldMark::None) : FFieldMark::None;
				}
				if (bStarts && IsNamed(Instruction, {"StartScript", "StartScriptWaitStart", "StartScriptWaitEnd"}) && Instruction.Values[0] < Scripts.ActorCount())
				{
					if (const uint16 Entry = Scripts.EntryPoint(Instruction.Values[0], Instruction.Values[1] & ScriptBits); Entry != 0)
					{
						const bool bWasStarted = std::exchange(Step.bStarted, true);
						GoTo(Entry);
						Step.bStarted = bWasStarted;
					}
				}
				if (Instruction.Shape->Opcode == EventOpcode::JumpTable)
				{
					for (std::size_t Entry = Next; Entry + JumpBytes <= Code.size() && Code[Entry] == EventOpcode::Jump; Entry += JumpBytes)
					{
						GoTo(Entry);
					}
				}
				const std::optional<bool> bHolds = bTest && bJudges ? Judge(Instruction) : std::nullopt;
				for (int32 Operand = 0; Operand < Instruction.Operands->Count && !bHolds.value_or(false); ++Operand)
				{
					if (Instruction.Operands->Kinds[static_cast<std::size_t>(Operand)].Kind == EEventOperand::Jump)
					{
						GoTo(static_cast<std::size_t>(Instruction.Values[static_cast<std::size_t>(Operand)]));
					}
				}
				if (!Instruction.Shape->bEndsThread && bHolds.value_or(true))
				{
					GoTo(Next);
				}
			}

			const FEventScripts& Scripts;
			const FEventVariables* Story;
			std::span<const uint8> Code;
			/** The stretches of the code whose messages have no window around them unless they ask for one. */
			std::vector<std::pair<std::size_t, std::size_t>> BareWindows;
			/** The last reading that came by each offset. */
			std::vector<uint16> Seen;
			uint16 Pass = 0;
			std::vector<FStep> Pending;
			/** Whether this reading goes by the story, and what it has gone by. */
			bool bJudges = false;
			std::vector<std::pair<uint32, uint16>> JudgedBy;
			/** What this reading's scripts set of the map's variables, and whether they do nothing else. */
			std::vector<FSignal> Signals;
			bool bOnlySignals = true;
		};

		/** An actor's own pick-up: its talk script gives what a variable holds and takes the actor out of the map. */
		bool IsFind(std::span<const uint8> Code, std::size_t Entry, int32 Actor)
		{
			bool bGives = false;
			std::size_t Offset = Entry;
			for (int32 Left = InstructionsRead; Left > 0; --Left)
			{
				const std::optional<FEventInstruction> Instruction = ReadEventInstruction(Code, Offset);
				if (!Instruction || (Instruction->Shape->bEndsThread && !IsNamed(*Instruction, {"End"})))
				{
					return false;
				}
				bGives |= IsNamed(*Instruction, {"GiveItem", "AddMoney"});
				if (bGives && IsNamed(*Instruction, {"RemoveActor"}))
				{
					return Instruction->Values[0] == Actor || Instruction->Values[0] == 0xFB;
				}
				Offset += Instruction->Length;
			}
			return false;
		}

		constexpr uint32 TalkBlocked = EventActorFlags0::NoTalk | EventActorFlags0::WalksToLeader;
	}

	bool FFieldMarks::AreStale(const FEventVariables& Story) const
	{
		return std::ranges::any_of(JudgedBy, [&](const std::pair<uint32, uint16>& Known) { return Story.Raw(Known.first) != Known.second; });
	}

	FFieldMarks FindFieldMarks(const FEventScripts& Scripts, const FEventVariables* Story)
	{
		std::vector<FFieldMark> Marks;
		const std::span<const uint8> Code(Scripts.Code(), Scripts.CodeSize());
		FReader Reader(Scripts, Story);
		for (int32 Actor = 0; Actor < Scripts.ActorCount(); ++Actor)
		{
			for (const int32 Script : {TalkScript, TouchScript})
			{
				const uint16 Entry = Scripts.EntryPoint(Actor, Script);
				if (Entry == 0)
				{
					continue;
				}
				if (Script == TalkScript && IsFind(Code, Entry, Actor))
				{
					Marks.push_back({.Kind = EFieldMark::Find, .Actor = Actor});
					break;
				}
				if (const std::optional<FFieldMark> Mark = Reader.Read(Entry, Actor))
				{
					Marks.push_back(*Mark);
					break;
				}
			}
		}
		// The areas are tested by scripts that run all the time: their tests stand among whatever else those do.
		for (std::size_t Offset = FirstScript(Scripts); Offset < Code.size();)
		{
			const std::optional<FEventInstruction> Instruction = ReadEventInstruction(Code, Offset);
			if (!Instruction)
			{
				++Offset;
				continue;
			}
			Offset += Instruction->Length;
			FFieldStretch Stretch;
			if (Narrow(*Instruction, Stretch))
			{
				// A side after the other, and what comes after the last is done within them all.
				for (std::optional<FEventInstruction> Next = ReadEventInstruction(Code, Offset); Next && Narrow(*Next, Stretch); Next = ReadEventInstruction(Code, Offset))
				{
					Offset += Next->Length;
				}
				if (std::optional<FFieldMark> Mark = Reader.Read(Offset, FFieldMark::None); Mark && IsWay(*Mark))
				{
					Mark->Stretch = Stretch;
					Marks.push_back(*Mark);
				}
				continue;
			}
			const bool bCalls = IsNamed(*Instruction, {"CallIfLeaderInArea", "CallIfLeaderInAreaHeight"});
			if (!bCalls && !IsNamed(*Instruction, {"IfLeaderInArea", "IfLeaderInAreaHeight"}))
			{
				continue;
			}
			// One calls where the leader is inside, the other goes on.
			const std::size_t Entry = bCalls ? static_cast<std::size_t>(Instruction->Values[1]) : Offset;
			if (std::optional<FFieldMark> Mark = Reader.Read(Entry, FFieldMark::None))
			{
				Mark->Zone = Instruction->Values[0];
				Mark->bOneStorey = IsNamed(*Instruction, {"CallIfLeaderInAreaHeight", "IfLeaderInAreaHeight"});
				if (std::ranges::none_of(Marks, [&](const FFieldMark& Other) { return Other.Zone == Mark->Zone && Other.Kind == Mark->Kind; }))
				{
					Marks.push_back(*Mark);
				}
			}
		}
		return {std::move(Marks), Reader.TakeJudgedBy()};
	}

	bool IsFieldActorThere(const FEventContext& Context, int32 Actor)
	{
		const FEventActorState* const State = Context.StateOf(Actor);
		return State != nullptr && (State->Flags1 & EventActorFlags1::Removed) == 0 && (State->Flags0 & EventActorFlags0::Frozen) == 0
			&& Context.Actors[static_cast<std::size_t>(Actor)].TakesPartInEvents();
	}

	bool IsFieldLabel(const FEventContext& Context, const FFieldMessageWindow& Window)
	{
		return Window.bOpen && (Window.Flags & FieldMessageWindowFlags::NoBackground) != 0 && !Window.bPortrait && !Window.bChoice
			&& Context.PlayerLock == 0 && Context.bPlayerControlled && !FieldTalkUnderWay(Context);
	}

	bool IsFieldFigure(const FFieldMessages& Messages, const FFieldMessageWindow& Window)
	{
		// In a window of its own a number is something to read: a code, an answer.
		if (!Window.bOpen || (Window.Flags & FieldMessageWindowFlags::NoBackground) == 0 || Window.bPortrait || Window.bChoice)
		{
			return false;
		}
		const FMesEncoding& Encoding = Messages.Text.Font != nullptr ? Messages.Text.Font->Encoding() : FMesEncoding::Usa();
		const FMesCharacters& Characters = FMesCharacters::Of(Encoding);
		bool bDigits = false;
		for (const FMesCode Code : MesGlyphsOfCodes(Window.Message, Encoding))
		{
			const std::string_view Character = Characters.CharacterOf(Code);
			const bool bDigit = !Character.empty() && Digits.find(Character) != std::string_view::npos;
			if (!bDigit && (Character.empty() || Signs.find(Character) == std::string_view::npos))
			{
				return false;
			}
			bDigits |= bDigit;
		}
		return bDigits;
	}

	bool IsFieldPerson(const FEventContext& Context, int32 Actor)
	{
		if (!IsFieldActorThere(Context, Actor) || Actor == Context.LeaderActor)
		{
			return false;
		}
		const FEventActorState& State = *Context.StateOf(Actor);
		const bool bMember = std::ranges::find(Context.PartyActors, static_cast<uint8>(Actor)) != Context.PartyActors.end();
		// What has a model of the map's own answers as people do, but is a valve, a boulder, a door on its hinge.
		return (Context.Actors[static_cast<std::size_t>(Actor)].Flags & FieldActorFlag::NoModel) != 0
			&& (State.Flags0 & EventActorFlags0::MapSprite) != 0 && (State.Flags0 & TalkBlocked) == 0
			&& (State.Flags1 & (EventActorFlags1::NoTalkScript | EventActorFlags1::SpriteHidden)) == 0
			&& (Context.Actors[static_cast<std::size_t>(Actor)].Flags & FieldActorFlag::Hidden) == 0 && !(bMember && (State.Flags0 & EventActorFlags0::PartyFollower) != 0);
	}
}
