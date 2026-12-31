#include "SecondScreen/PartyFigures.h"

#include "Foundation/LittleEndian.h"
#include "Game/GameSession.h"
#include "Game/GameStateLayout.h"
#include "Game/IdsPictures.h"
#include "Text/MesCharacters.h"
#include "Text/MesText.h"

#include <span>

namespace Weltall
{
	std::string GameNameText(const FGameSession& Session, int32 Index)
	{
		const FMesCharacters& Characters = FMesCharacters::Of(Session.Text().Font.Encoding());
		// The Id's portrait has the name he goes by, whatever Fei is called.
		if (Index < FGameState::CharacterCount && Session.Game().CharacterLooks().IsId(static_cast<uint8>(Index)))
		{
			return MesTextOfCodes(IdsPictures::Name(Session.Text().Font.Encoding()), Characters);
		}
		return MesTextOfCodes(Session.Game().Name(Index), Characters);
	}

	std::array<FMemberFigures, 3> PartyFiguresOf(const FGameSession& Session)
	{
		namespace Layout = GameStateLayout;
		const FGameState& Game = Session.Game();
		const std::span<const uint8, FGameState::BlockSize> Block = Game.Block();
		const std::array<uint8, 3> Story = Game.Party();
		const std::array<uint8, 3> Shown = Game.PartyOrder().Shown(Story);
		std::array<FMemberFigures, 3> Party;
		for (std::size_t Place = 0; Place < Party.size(); ++Place)
		{
			const uint8 Character = Shown[Place];
			if (Character >= Layout::CharacterCount)
			{
				continue;
			}
			FMemberFigures& Member = Party[Place];
			const std::span<const uint8> Record = Block.subspan(Layout::CharacterOffset(Character), Layout::CharacterSize);
			Member.Character = Character;
			Member.Name = GameNameText(Session, Character);
			Member.Level = Record[Layout::Character::Level];
			Member.Hp = LittleEndian::ReadU16(Record, Layout::Character::Hp);
			Member.MaxHp = LittleEndian::ReadU16(Record, Layout::Character::MaxHp);
			Member.Ep = LittleEndian::ReadU16(Record, Layout::Character::Ep);
			Member.MaxEp = LittleEndian::ReadU16(Record, Layout::Character::MaxEp);
			Member.ExpToNext = static_cast<int32>(LittleEndian::ReadU32(Record, Layout::Character::ExpToNext));
			for (std::size_t Slot = 0; Slot < Story.size(); ++Slot)
			{
				Member.bRides |= Story[Slot] == Character && Game.PartySlotInGear(static_cast<int32>(Slot)) != 0;
			}
			const uint8 Gear = Record[Layout::Character::Gear];
			if (Gear >= Layout::GearCount)
			{
				continue;
			}
			const std::span<const uint8> Machine = Block.subspan(Layout::GearOffset(Gear), Layout::GearSize);
			Member.Gear = Gear;
			Member.GearName = GameNameText(Session, FGameState::CharacterCount + Gear);
			Member.GearHp = static_cast<int32>(LittleEndian::ReadU32(Machine, Layout::Gear::Hp));
			Member.GearMaxHp = static_cast<int32>(LittleEndian::ReadU32(Machine, Layout::Gear::MaxHp));
			Member.Fuel = LittleEndian::ReadU16(Machine, Layout::Gear::Fuel);
			Member.MaxFuel = LittleEndian::ReadU16(Machine, Layout::Gear::MaxFuel);
		}
		return Party;
	}
}
