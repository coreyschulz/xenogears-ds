#pragma once

#include "Foundation/Types.h"
#include "Game/CharacterLooks.h"
#include "Graphics/TextureRegion.h"
#include "Graphics/Vram.h"
#include "Input/PadState.h"
#include "Menu/MenuResources.h"
#include "Presentation/DrawList.h"
#include "Text/MesFont.h"

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Weltall
{
	class FCdImage;
	class FGameRun;
	class FMenuSpriteSheet;
	class IButtonGlyphs;
	class IDisplayDevice;
	class IDisplayVram;
	struct FDisplayFrame;
	struct FMenuSpritePart;
	struct FMesResident;

	/** Which of the game's sheets a picture is of. */
	enum class EPanelSheet : uint8
	{
		/** The menus' (FMenuResources::Sheet): the orbs and their labels, the small faces, the silver figures. */
		Menu,
		/** The battle HUD's (FBattleHudResources::Sheet): the commands, the written figures, the buttons, the bars. */
		Hud,
		/** The battle's result screen's (FBattleHudResources::ResultSheet). */
		Result,
	};

	/** How a window looks. */
	enum class EPanelWindow : uint8
	{
		/** The game's own: a white line, a glow of dull gold about it, which wants 8 pixels free around the window. */
		Plain,
		/** Its line alone, for windows close to one another. */
		Slim,
		/** With a red glow, red within: chosen, or under a finger. */
		Lit,
		/** A grey line alone, dark within: something not to be had now. */
		Faint,
	};
	inline constexpr int32 PanelWindowLooks = 4;

	/** A glyph among the letters' pictures: where its cell lies and its inked columns. */
	struct FPanelGlyph
	{
		uint8 U = 0;
		uint8 V = 0;
		/** Which of the two glyphs that share the cell's texels it is, and so its palette. */
		uint8 Plane = 0;
		/** The first inked column and the last; First past Last for a glyph without ink (the space). */
		int8 First = 0;
		int8 Last = -1;
	};

	/**
	 * The game's own pictures as the second screen draws with them, read from the disc in play: the menus' sheet, the battle
	 * HUD's and the result's, the members' portraits, and the message font, whose glyphs are added as they are first
	 * written. They share one VRAM, so that a page is one draw list, its pictures and words in any order: the menus' sheet lies
	 * where the menus have it, the battle's where the battle has it but for its palettes, which the menus' would cover.
	 */
	class FPanelArt
	{
	public:
		explicit FPanelArt(IDisplayDevice& Device);
		~FPanelArt();
		FPanelArt(const FPanelArt&) = delete;
		FPanelArt& operator=(const FPanelArt&) = delete;

		/** The console started: what its session's disc has. */
		void StartConsole(const FGameRun& Game);
		/** The members' pictures as the player has them look now (FCharacterLooks). */
		void FollowLooks(const FCharacterLooks& Looks);

		/** Whether there is anything to draw with. */
		bool IsReady() const { return Font != nullptr; }

		/** The menus' tables and texts; null where the disc's cannot be read. */
		const FMenuResources* Menus() const { return Menu ? &*Menu : nullptr; }
		/** A sheet; null for one that could not be read. */
		const FMenuSpriteSheet* Sheet(EPanelSheet Which) const;
		/** Where a part of a sheet's frame has its texels here. */
		static FDrawTexture TextureOf(EPanelSheet Which, const FMenuSpritePart& Part);

		/** The same for a piece of the battle windows' frame, in the colours of Look. */
		static FDrawTexture WindowTexture(EPanelWindow Look, const FMenuSpritePart& Part);

		static constexpr int32 PortraitSize = 48;
		/** A character's large portrait, 48 x 48 texels from U and V on. */
		struct FPortrait
		{
			FDrawTexture Texture;
			uint8 U = 0;
			uint8 V = 0;
			/** How many texels it has along each side. */
			int32 Size = PortraitSize;
		};
		/**
		 * The number that the battle's own small faces, 24 x 24, have for the two who fight beside the first member in a few of
		 * the story's battles: the menus know nothing of them.
		 */
		static constexpr int32 HelperPortrait = 11;
		/** None for a character without one. */
		std::optional<FPortrait> Portrait(int32 Character) const;

		/** A picture of one of the player's buttons, MenuIconTexelsPerPixel texels a pixel. */
		struct FButtonPicture
		{
			FDrawTexture Texture;
			uint8 U = 0;
			uint8 V = 0;
			/** 0 for none. */
			int32 Width = 0;
			int32 Height = 0;
		};
		/** The buttons as the controller or keyboard in the player's hands shows them now; null for the PlayStation's. */
		void FollowButtons(const IButtonGlyphs* Player);
		/** Null for a button that is as the game's own letters show it, or that the player has on no key. */
		const FButtonPicture* Button(EPadButton Button) const;
		/** Another number each time a button's picture may be another. */
		uint32 ButtonsState() const { return ButtonChanges; }

		/** The font the glyphs are of; only while IsReady. */
		const FMesFont& Letters() const { return *Font; }
		/** The glyph of Code, drawn among the letters' pictures the first time. */
		const FPanelGlyph& Glyph(FMesCode Code);
		static FDrawTexture LettersTexture(uint8 Plane);

		/**
		 * Texels a page made itself, put into the VRAM's port rows (FVram::PortRows), where none of the game's pictures above
		 * lie. The world map's page has them (FWorldGround).
		 */
		void UploadToPortRows(const FVramImage& Image) { Vram.UploadToPortRows(Image); }

		/** The VRAM as it is now, for the frame about to be drawn. */
		std::shared_ptr<IDisplayVram> Follow();
		/** Finds what the player's texture packs have for what Frame draws with it. */
		void FollowPictures(const FDisplayFrame& Frame);

	private:
		void ForgetLetters();
		void UploadWindowColours();
		void UploadMenus();
		void UploadPortraits();
		void UploadHelper(std::span<const uint8> BattleFaces);
		void UploadSmallFace(uint8 Character);

		FVram Vram;
		std::shared_ptr<IDisplayVram> Shown;
		std::optional<FMenuResources> Menu;
		/** The pictures of the battle's two sheets where they lie here: no TIMs, whose places the VRAM would know by itself. */
		std::vector<FTextureRegion> BattlePictures;
		const FMenuSpriteSheet* Hud = nullptr;
		const FMenuSpriteSheet* Result = nullptr;
		const FMesFont* Font = nullptr;
		FCharacterLooks Worn;
		uint32 Portraits = 0;
		/** By EPadButton; made of these glyphs at this revision. */
		std::array<FButtonPicture, 16> Buttons{};
		const IButtonGlyphs* ButtonsOf = nullptr;
		uint32 ButtonsRevision = 0;
		uint32 ButtonChanges = 0;
		std::unordered_map<uint16, FPanelGlyph> Glyphs;
		/** The next free place for a glyph: two to a cell's texels. */
		int32 NextGlyph = 0;
		/** The row of cells the next glyph is typed into. */
		FVramImage LetterRow;
	};
}
