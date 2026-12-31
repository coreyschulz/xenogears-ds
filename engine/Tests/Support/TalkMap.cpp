#include "Support/TalkMap.h"

#include "Field/EventMachine.h"
#include "Support/ByteWriter.h"
#include "Text/MesCharacters.h"
#include "Text/MesText.h"

#include <catch_amalgamated.hpp>

#include <utility>

namespace Weltall::Testing
{
	std::vector<uint8> FTalkScript::Done() const
	{
		std::vector<uint8> Bytes = Code;
		const std::size_t Here = Bytes.size();
		Bytes.insert(Bytes.end(), {0xC3, 0x01, static_cast<uint8>(Here), static_cast<uint8>(Here >> 8)});
		return Bytes;
	}

	FTalkMap::FTalkMap(std::vector<uint8> Code, const std::vector<std::string>& Messages)
	{
		// Every variable signed, one actor, and each of their 32 scripts at the code's start.
		FByteWriter Writer;
		for (int32 Word = 0; Word < 32; ++Word)
		{
			Writer.U32(0);
		}
		Writer.U32(1);
		for (int32 Script = 0; Script < 32; ++Script)
		{
			Writer.U16(0);
		}
		Writer.Bytes.insert(Writer.Bytes.end(), Code.begin(), Code.end());
		auto Parsed = FEventScripts::Parse(Writer.Bytes);
		REQUIRE(Parsed);
		Scripts = std::make_unique<FEventScripts>(std::move(*Parsed));

		std::vector<FAddedMessage> Added;
		for (const std::string& Message : Messages)
		{
			auto Written = MesMessageOfText(Message);
			REQUIRE(Written);
			// Without a font every glyph is three units wide, where a plain one counts two of its message's.
			Written->WidthUnits = static_cast<uint8>(Written->WidthUnits / 2 * 3);
			Added.push_back(std::move(*Written));
		}
		auto Built = BuildMessageTable(Added);
		REQUIRE(Built);
		Table = std::move(*Built);
		const auto Read = FMessageTable::Parse(Table);
		REQUIRE(Read);

		Context.Scripts = Scripts.get();
		Context.Random = &Random;
		Context.Actors.push_back(FFieldActor{0x200});
		Context.States.emplace_back().Reset(Random.Next());
		Context.bInitDone = true;
		Context.Messages.Table = *Read;
		Context.Messages.Text.Log = &Log;
		Context.Messages.EnterMap();
	}

	void FTalkMap::Tick(uint16 Pressed, uint16 Repeated)
	{
		constexpr int32 Vblanks = 2;
		const auto Stopped = FEventMachine::Update(Context);
		INFO((Stopped ? Stopped->Message : std::string()));
		REQUIRE_FALSE(Stopped);
		Context.Messages.Tick();
		UpdateFieldMessages(Context, Pressed, Repeated, Vblanks);
	}

	void FTalkMap::Give()
	{
		FAIL("what the test waits for did not come");
	}

	std::string PlainWords(std::span<const FMesCode> Glyphs)
	{
		std::string Words;
		for (const FMesCode Code : Glyphs)
		{
			Words += FMesCharacters::Font().CharacterOf(Code);
		}
		return Words;
	}

	std::vector<FMesCode> PlainGlyphs(std::string_view Words)
	{
		std::vector<FMesCode> Glyphs;
		while (!Words.empty())
		{
			const auto Code = FMesCharacters::Font().CodeAt(Words);
			REQUIRE(Code);
			Glyphs.push_back(Code->Code);
			Words.remove_prefix(Code->Bytes);
		}
		return Glyphs;
	}
}
