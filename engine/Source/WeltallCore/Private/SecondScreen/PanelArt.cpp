#include "SecondScreen/PanelArt.h"

#include "Battle/Show/BattleShowHud.h"
#include "Display/DisplayDevice.h"
#include "Display/DisplayFrame.h"
#include "Formats/Tim.h"
#include "Game/BattleGameFiles.h"
#include "Game/EllysHair.h"
#include "Game/GameRun.h"
#include "Game/GameSession.h"
#include "Game/GameState.h"
#include "Game/IdsPictures.h"
#include "Graphics/VramUploads.h"
#include "Input/ButtonGlyphs.h"
#include "Menu/MenuButtonIcons.h"
#include "Menu/MenuSpriteSheet.h"
#include "Text/MesRender.h"
#include "Text/MesResident.h"

#include <algorithm>
#include <utility>
#include <variant>

namespace Weltall
{
	namespace
	{
		/** The battle's sheets: how far left of the battle's place their texels lie here, and how far up their palettes. */
		constexpr int16 ResultLeft = 64;
		constexpr int16 HudClutsUp = 32;
		constexpr int16 ResultClutsUp = 64;
		constexpr int16 FirstClutRow = 480;

		/** The letters: a page of 4-bit cells, two glyphs sharing each, and their two palettes. */
		constexpr int16 LettersX = 512;
		constexpr int32 LettersAcross = 21;
		constexpr int32 LettersDown = 19;
		constexpr int32 LetterPlaces = LettersAcross * LettersDown * 2;
		constexpr int16 LetterClutY = 400;
		constexpr int16 PageUnits = 64;
		constexpr int32 TexelsAUnit = 4;

		/** The portraits: a page of 8-bit cells, a palette's row each. */
		constexpr int16 PortraitsX = 576;
		constexpr int32 PortraitsAcross = 5;
		constexpr int16 PortraitClutY = 384;
		constexpr int32 PortraitCount = 11;

		/** The player's buttons: a page of 15-bit texels in the lower half, where no sheet lies, each in a place of its own. */
		constexpr int16 ButtonsX = 768;
		constexpr int16 ButtonsY = 256;
		constexpr int32 ButtonsDown = 8;
		constexpr int32 ButtonPlaceWidth = 128;
		constexpr int32 ButtonPlaceHeight = 32;

		/** The windows' frame: its first piece, and the palettes made of its own for each look, beside the letters'. */
		constexpr int32 FrameCorner = 0x4A;
		constexpr int16 FrameColours = 16;
		constexpr int16 FrameClutX = 32;

		constexpr int32 FirstSmallFace = 0x14E;
		constexpr int32 SmallFaceSize = 24;

		uint16 KeyOf(FMesCode Code)
		{
			return static_cast<uint16>(Code.Lead << 8 | Code.Code);
		}

		FVramImage Moved(const FVramImage& Image, int16 Left, int16 ClutsUp)
		{
			FVramImage Result = Image;
			if (Image.Rect.Y >= FirstClutRow)
			{
				Result.Rect.Y = static_cast<int16>(Image.Rect.Y - ClutsUp);
			}
			else
			{
				Result.Rect.X = static_cast<int16>(Image.Rect.X - Left);
			}
			return Result;
		}

		/** Adds to Into a sheet's pictures, moved as Moved moves its images. */
		void AddMoved(std::vector<FTextureRegion>& Into, std::span<const FTextureRegion> Pictures, int32 Left, int32 ClutsUp)
		{
			for (FTextureRegion Picture : Pictures)
			{
				FTexturePage Page = TextureViewPage(Picture.View);
				FClutPosition Clut = TextureViewClut(Picture.View);
				Page.X -= Left;
				Clut.Y -= ClutsUp;
				Picture.View = PackTextureView(Page, Clut);
				Into.push_back(Picture);
			}
		}

		/**
		 * Takes the ground from behind a face of the battle's, which stands on white within a black edge, so that it lies on a
		 * panel as the large portraits do, which have none: all the light texels that hang together with the edge.
		 */
		void CutOut(FTim& Face)
		{
			constexpr uint16 Nothing = 0;
			constexpr uint32 Lightest = 27;
			constexpr std::size_t Colours = 256;
			if (Face.Clut->Units.size() < Colours)
			{
				return;
			}
			const int32 Size = Face.Image.Rect.Height;
			const auto TexelAt = [&](int32 X, int32 Y) { return static_cast<uint8>(Face.Image.Units[static_cast<std::size_t>(Y * Size / 2 + X / 2)] >> (X % 2 * 8)); };
			const auto IsGround = [&](int32 X, int32 Y)
			{
				const uint16 Colour = Face.Clut->Units[TexelAt(X, Y)];
				return (Colour & 31u) >= Lightest && (Colour >> 5 & 31u) >= Lightest && (Colour >> 10 & 31u) >= Lightest;
			};
			std::vector<uint8> Gone(static_cast<std::size_t>(Size * Size), 0);
			const auto GoneAt = [&](int32 X, int32 Y) -> uint8& { return Gone[static_cast<std::size_t>(Y * Size + X)]; };
			std::vector<std::pair<int32, int32>> Next;
			for (int32 Y = 0; Y < Size; ++Y)
			{
				for (int32 X = 0; X < Size; ++X)
				{
					if (X == 0 || Y == 0 || X == Size - 1 || Y == Size - 1)
					{
						GoneAt(X, Y) = 1;
						Next.emplace_back(X, Y);
					}
				}
			}
			while (!Next.empty())
			{
				const auto [X, Y] = Next.back();
				Next.pop_back();
				for (const auto& [ByX, ByY] : {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}})
				{
					const int32 AtX = X + ByX;
					const int32 AtY = Y + ByY;
					if (AtX >= 0 && AtY >= 0 && AtX < Size && AtY < Size && GoneAt(AtX, AtY) == 0 && IsGround(AtX, AtY))
					{
						GoneAt(AtX, AtY) = 1;
						Next.emplace_back(AtX, AtY);
					}
				}
			}
			// A colour that nothing left of the face has stands for the ground.
			std::array<bool, Colours> Used{};
			for (int32 Y = 0; Y < Size; ++Y)
			{
				for (int32 X = 0; X < Size; ++X)
				{
					Used[TexelAt(X, Y)] = Used[TexelAt(X, Y)] || GoneAt(X, Y) == 0;
				}
			}
			const auto Free = std::ranges::find(Used, false);
			if (Free == Used.end())
			{
				return;
			}
			const uint32 Ground = static_cast<uint32>(Free - Used.begin());
			Face.Clut->Units[Ground] = Nothing;
			for (int32 Y = 0; Y < Size; ++Y)
			{
				for (int32 X = 0; X < Size; ++X)
				{
					if (GoneAt(X, Y) != 0)
					{
						uint16& Unit = Face.Image.Units[static_cast<std::size_t>(Y * Size / 2 + X / 2)];
						Unit = static_cast<uint16>(X % 2 == 0 ? (Unit & 0xFF00u) | Ground : (Unit & 0x00FFu) | Ground << 8);
					}
				}
			}
		}

		/** Rect's units of the menus' archive; none where no image of it holds them all. */
		std::optional<FVramImage> CutFrom(const std::vector<FVramImage>& Archive, FVramRect Rect)
		{
			for (const FVramImage& Image : Archive)
			{
				const FVramRect& From = Image.Rect;
				if (Rect.X < From.X || Rect.Y < From.Y || Rect.X + Rect.Width > From.X + From.Width || Rect.Y + Rect.Height > From.Y + From.Height)
				{
					continue;
				}
				FVramImage Piece;
				Piece.Rect = Rect;
				Piece.Units.reserve(static_cast<std::size_t>(Rect.Width) * static_cast<std::size_t>(Rect.Height));
				for (int32 Row = 0; Row < Rect.Height; ++Row)
				{
					const auto Start = Image.Units.begin() + (Rect.Y - From.Y + Row) * From.Width + (Rect.X - From.X);
					Piece.Units.insert(Piece.Units.end(), Start, Start + Rect.Width);
				}
				return Piece;
			}
			return std::nullopt;
		}
	}

	FPanelArt::FPanelArt(IDisplayDevice& Device) : Shown(Device.MakeVram()) {}

	FPanelArt::~FPanelArt() = default;

	void FPanelArt::StartConsole(const FGameRun& Game)
	{
		Menu.reset();
		Hud = nullptr;
		Result = nullptr;
		Font = nullptr;
		const FGameSession* const Session = Game.Session();
		if (Session == nullptr || Game.BootProgram() == nullptr)
		{
			return;
		}
		const FBattleHudResources& Battle = Session->BattleFiles().HudResources;
		Hud = &Battle.Sheet;
		Result = &Battle.ResultSheet;
		BattlePictures.clear();
		AddMoved(BattlePictures, Battle.SheetRegions, 0, HudClutsUp);
		AddMoved(BattlePictures, Battle.ResultSheetRegions, ResultLeft, ResultClutsUp);
		// Which of a texture pack's pictures show, the player says by what they are of.
		const FVram::FKindScope HudKind(Vram, EVramUploadKind::MenusAndHud);
		for (const FVramImage& Image : Battle.Images)
		{
			Vram.Upload(Moved(Image, 0, HudClutsUp));
		}
		for (const FVramImage& Image : Battle.ResultImages)
		{
			Vram.Upload(Moved(Image, ResultLeft, ResultClutsUp));
		}
		UploadWindowColours();
		UploadHelper(Battle.Portraits);
		if (TResult<FMenuResources> Read = FMenuResources::Load(Session->Image(), Session->Index(), *Game.BootProgram()))
		{
			Menu.emplace(std::move(*Read));
		}
		else
		{
			Game.Report(EReport::Warning, "The second screen goes without the menus' pictures: " + Read.Error().Message);
		}
		Worn = Session->Game().CharacterLooks();
		UploadMenus();

		Font = &Session->Text().Font;
		ForgetLetters();
		// Each palette shows one of the two glyphs a cell holds, in the text's own colours.
		const std::array<uint16, 32>& Clut = Session->Text().TextClut;
		FVramImage Palettes;
		Palettes.Rect = {0, LetterClutY, static_cast<int16>(Clut.size()), 1};
		Palettes.Units.assign(Clut.begin(), Clut.end());
		{
			const FVram::FKindScope TextKind(Vram, EVramUploadKind::Text);
			Vram.Upload(Palettes);
		}
		// Typed ahead, so that no page is the first to need them.
		for (char Character = ' '; Character <= '~'; ++Character)
		{
			if (const std::optional<FMesCode> Code = Font->CodeOf(Character))
			{
				Glyph(*Code);
			}
		}
	}

	void FPanelArt::FollowLooks(const FCharacterLooks& Looks)
	{
		if (Looks == Worn)
		{
			return;
		}
		Worn = Looks;
		UploadMenus();
	}

	const FMenuSpriteSheet* FPanelArt::Sheet(EPanelSheet Which) const
	{
		switch (Which)
		{
		case EPanelSheet::Menu:
			return Menu ? &Menu->Sheet() : nullptr;
		case EPanelSheet::Hud:
			return Hud;
		case EPanelSheet::Result:
			return Result;
		}
		return nullptr;
	}

	FDrawTexture FPanelArt::TextureOf(EPanelSheet Which, const FMenuSpritePart& Part)
	{
		constexpr int32 PageMask = ~(PageUnits - 1);
		const int32 Left = Which == EPanelSheet::Result ? ResultLeft : 0;
		const int32 Up = Which == EPanelSheet::Menu ? 0 : Which == EPanelSheet::Hud ? HudClutsUp : ResultClutsUp;
		FDrawTexture Texture;
		Texture.Page = {(Part.ImageX & PageMask) - Left, Part.ImageY & 0x100, static_cast<ETextureDepth>(Part.Depth & 3), EBlendMode::Average};
		Texture.Clut = {Part.ClutX, Part.ClutY - Up};
		return Texture;
	}

	void FPanelArt::UploadWindowColours()
	{
		const std::span<const FMenuSpritePart> Parts = Hud->Frame(FrameCorner);
		if (Parts.empty())
		{
			return;
		}
		// The frame's glow has the bit that lets it blend, its line has not. The glow is halved, as it is where a menu averages
		// it over its dark, so that a page needs no blending; without a glow it is left out.
		const FClutPosition Own = TextureOf(EPanelSheet::Hud, Parts.front()).Clut;
		constexpr uint16 Blends = 0x8000;
		for (int32 Look = 0; Look < PanelWindowLooks; ++Look)
		{
			FVramImage Palette;
			Palette.Rect = {static_cast<int16>(FrameClutX + Look * FrameColours), LetterClutY, FrameColours, 1};
			for (int32 Entry = 0; Entry < FrameColours; ++Entry)
			{
				const uint16 Colour = Vram.At(Own.X + Entry, Own.Y);
				const uint32 Red = Colour & 31;
				const uint32 Green = Colour >> 5 & 31;
				const uint32 Blue = Colour >> 10 & 31;
				uint32 Made = Colour;
				if ((Colour & Blends) != 0)
				{
					switch (static_cast<EPanelWindow>(Look))
					{
					case EPanelWindow::Plain:
						Made = Red / 2 | Green / 2 << 5 | Blue / 2 << 10;
						break;
					case EPanelWindow::Lit:
						Made = Red | Green / 6 << 5 | Blue / 6 << 10;
						break;
					case EPanelWindow::Slim:
					case EPanelWindow::Faint:
						Made = 0;
						break;
					}
					// Black is a colour here, not the transparent texel.
					Made |= Made == 0 && (Look == static_cast<int32>(EPanelWindow::Plain) || Look == static_cast<int32>(EPanelWindow::Lit)) ? uint32{Blends} : 0;
				}
				else if (Look == static_cast<int32>(EPanelWindow::Faint))
				{
					Made = Red * 2 / 5 | Green * 2 / 5 << 5 | Blue * 2 / 5 << 10;
				}
				Palette.Units.push_back(static_cast<uint16>(Made));
			}
			Vram.Upload(Palette);
		}
	}

	FDrawTexture FPanelArt::WindowTexture(EPanelWindow Look, const FMenuSpritePart& Part)
	{
		FDrawTexture Texture = TextureOf(EPanelSheet::Hud, Part);
		Texture.Clut = {FrameClutX + static_cast<int32>(Look) * FrameColours, LetterClutY};
		return Texture;
	}

	void FPanelArt::UploadMenus()
	{
		if (!Menu)
		{
			return;
		}
		const FVram::FKindScope MenusKind(Vram, EVramUploadKind::MenusAndHud);
		for (const FVramImage& Image : Menu->ArchiveUploads())
		{
			Vram.Upload(Image);
		}
		if (Worn.HasPurpleHair(FCharacterLooks::Elly))
		{
			UploadSmallFace(FCharacterLooks::Elly);
		}
		if (Worn.IsId(FCharacterLooks::Fei))
		{
			UploadSmallFace(FCharacterLooks::Fei);
		}
		UploadPortraits();
	}

	void FPanelArt::UploadHelper(std::span<const uint8> BattleFaces)
	{
		constexpr std::size_t FaceBytes = 0x460;
		constexpr std::size_t At = FaceBytes * HelperPortrait;
		Portraits = 0;
		if (At + FaceBytes > BattleFaces.size())
		{
			return;
		}
		TResult<FTim> Face = ParseTim(BattleFaces.subspan(At, FaceBytes));
		if (!Face || !Face->Clut || Face->BitsPerPixel != 8 || Face->PixelWidth() != SmallFaceSize || Face->Image.Rect.Height != SmallFaceSize)
		{
			return;
		}
		CutOut(*Face);
		Face->Clut->Rect.X = 0;
		Face->Clut->Rect.Y = static_cast<int16>(PortraitClutY + HelperPortrait);
		Face->Image.Rect.X = static_cast<int16>(PortraitsX + HelperPortrait % PortraitsAcross * PortraitSize / 2);
		Face->Image.Rect.Y = static_cast<int16>(HelperPortrait / PortraitsAcross * PortraitSize);
		const FVram::FKindScope FacesKind(Vram, EVramUploadKind::Portraits);
		Vram.Upload(*Face->Clut);
		Vram.Upload(Face->Image);
		Portraits |= 1u << HelperPortrait;
	}

	void FPanelArt::UploadPortraits()
	{
		const FVram::FKindScope FacesKind(Vram, EVramUploadKind::Portraits);
		Portraits &= 1u << HelperPortrait;
		for (int32 Character = 0; Character < PortraitCount; ++Character)
		{
			const uint8 Own = static_cast<uint8>(Character);
			TResult<FTim> Portrait = Worn.IsId(Own) && !Menu->IdFace().empty() ? IdsPictures::Portrait(Menu->IdFace()) : ParseTim(Menu->Portrait(Worn.Drawn(Own)));
			if (!Portrait || !Portrait->Clut || Portrait->BitsPerPixel != 8 || Portrait->PixelWidth() != PortraitSize || Portrait->Image.Rect.Height != PortraitSize)
			{
				continue;
			}
			if (Worn.HasPurpleHair(Own))
			{
				EllysHair::RecolourTim(*Portrait);
			}
			Portrait->Clut->Rect.X = 0;
			Portrait->Clut->Rect.Y = static_cast<int16>(PortraitClutY + Character);
			Portrait->Image.Rect.X = static_cast<int16>(PortraitsX + Character % PortraitsAcross * PortraitSize / 2);
			Portrait->Image.Rect.Y = static_cast<int16>(Character / PortraitsAcross * PortraitSize);
			Vram.Upload(*Portrait->Clut);
			Vram.Upload(Portrait->Image);
			Portraits |= 1u << Character;
		}
	}

	void FPanelArt::UploadSmallFace(uint8 Character)
	{
		// As the menus do it (FMenuModule::UploadFace): the face recoloured, or Id's, over the archive's.
		const std::span<const FMenuSpritePart> Parts = Menu->Sheet().Frame(FirstSmallFace + Character);
		if (Parts.empty())
		{
			return;
		}
		const FMenuSpritePart& Part = Parts.front();
		const FVramRect Place{static_cast<int16>((Part.ImageX & ~(PageUnits - 1)) + (Part.U & 0xFF) / 2), static_cast<int16>((Part.ImageY & 0xFF00) + Part.V),
			SmallFaceSize / 2, SmallFaceSize};
		std::optional<FVramImage> Pixels = CutFrom(Menu->ArchiveUploads(), Place);
		std::optional<FVramImage> Clut = CutFrom(Menu->ArchiveUploads(), {Part.ClutX, Part.ClutY, 256, 1});
		if (!Pixels || !Clut)
		{
			return;
		}
		const FVramRect ClutPlace = Clut->Rect;
		FTim Face;
		Face.BitsPerPixel = 8;
		Face.Clut = std::move(Clut);
		Face.Image = std::move(*Pixels);
		if (Worn.HasPurpleHair(Character))
		{
			EllysHair::RecolourTim(Face);
		}
		if (Worn.IsId(Character))
		{
			if (TResult<FTim> Ids = IdsPictures::SmallFace(Menu->IdFace()))
			{
				Face = std::move(*Ids);
			}
		}
		if (!Face.Clut)
		{
			return;
		}
		Face.Clut->Rect = ClutPlace;
		Face.Image.Rect = Place;
		const FVram::FKindScope FacesKind(Vram, EVramUploadKind::Portraits);
		Vram.Upload(*Face.Clut);
		Vram.Upload(Face.Image);
	}

	std::optional<FPanelArt::FPortrait> FPanelArt::Portrait(int32 Character) const
	{
		if (Character < 0 || Character > HelperPortrait || (Portraits >> Character & 1) == 0)
		{
			return std::nullopt;
		}
		FPortrait Portrait;
		Portrait.Texture.Page = {PortraitsX, 0, ETextureDepth::Indexed8, EBlendMode::Average};
		Portrait.Texture.Clut = {0, PortraitClutY + Character};
		Portrait.U = static_cast<uint8>(Character % PortraitsAcross * PortraitSize);
		Portrait.V = static_cast<uint8>(Character / PortraitsAcross * PortraitSize);
		Portrait.Size = Character == HelperPortrait ? SmallFaceSize : PortraitSize;
		return Portrait;
	}

	void FPanelArt::FollowButtons(const IButtonGlyphs* Player)
	{
		const uint32 Revision = Player != nullptr ? Player->Revision() : 0;
		if (Player == ButtonsOf && Revision == ButtonsRevision)
		{
			return;
		}
		ButtonsOf = Player;
		ButtonsRevision = Revision;
		++ButtonChanges;
		// The symbols and names the game's texts have.
		FControlBindings Written;
		Written.bOriginalButtonIcons = true;
		for (int32 Index = 0; Index < static_cast<int32>(Buttons.size()); ++Index)
		{
			FButtonPicture& Made = Buttons[static_cast<std::size_t>(Index)];
			Made = {};
			const EPadButton Button = static_cast<EPadButton>(Index);
			const FButtonGlyph Glyph = Player != nullptr ? Player->Glyph(Button) : FButtonGlyph();
			if (Glyph.Icon.empty() || (Glyph.Set == EButtonIconSet::PlayStation && Glyph.Icon == ButtonGlyph(Button, Written, Glyph.Set).Icon))
			{
				continue;
			}
			FMenuIconPicture Picture = DrawMenuButtonIcon(Glyph.Set, Glyph.Icon, EMenuIconSlot::FaceButton);
			if (Picture.Width > ButtonPlaceWidth || Picture.Height > ButtonPlaceHeight)
			{
				continue;
			}
			Made.Texture.Page = {ButtonsX, ButtonsY, ETextureDepth::Direct15, EBlendMode::Average};
			Made.U = static_cast<uint8>(Index / ButtonsDown * ButtonPlaceWidth);
			Made.V = static_cast<uint8>(Index % ButtonsDown * ButtonPlaceHeight);
			Made.Width = Picture.Width;
			Made.Height = Picture.Height;
			Vram.Upload({{static_cast<int16>(ButtonsX + Made.U), static_cast<int16>(ButtonsY + Made.V), static_cast<int16>(Picture.Width), static_cast<int16>(Picture.Height)},
				std::move(Picture.Texels)});
		}
	}

	const FPanelArt::FButtonPicture* FPanelArt::Button(EPadButton Button) const
	{
		const FButtonPicture& Made = Buttons[static_cast<std::size_t>(Button)];
		return Made.Width > 0 ? &Made : nullptr;
	}

	void FPanelArt::ForgetLetters()
	{
		Glyphs.clear();
		NextGlyph = 0;
	}

	const FPanelGlyph& FPanelArt::Glyph(FMesCode Code)
	{
		if (const auto Known = Glyphs.find(KeyOf(Code)); Known != Glyphs.end())
		{
			return Known->second;
		}
		if (NextGlyph >= LetterPlaces)
		{
			ForgetLetters();
		}
		const int32 Cell = NextGlyph / 2;
		const int32 Column = Cell % LettersAcross;
		const int32 Row = Cell / LettersAcross;
		FPanelGlyph Glyph;
		Glyph.Plane = static_cast<uint8>(NextGlyph % 2);
		++NextGlyph;
		if (Column == 0 && Glyph.Plane == 0)
		{
			LetterRow.Rect = {LettersX, static_cast<int16>(Row * FMesFont::CellHeight), PageUnits, FMesFont::CellHeight};
			LetterRow.Blank(static_cast<std::size_t>(PageUnits) * FMesFont::CellHeight);
		}
		const int32 Left = Column * FMesFont::CellWidth;
		DrawMesGlyph(Font, Code, MesImageOf(Font, LetterRow), Font->IsVariableWidth() ? Left : Left / TexelsAUnit, Glyph.Plane);
		const FVram::FKindScope TextKind(Vram, EVramUploadKind::Text);
		Vram.Upload(LetterRow);
		Glyph.U = static_cast<uint8>(Left);
		Glyph.V = static_cast<uint8>(Row * FMesFont::CellHeight);
		const auto IsInked = [&](int32 X)
		{
			for (int32 Y = 0; Y < FMesFont::CellHeight; ++Y)
			{
				const uint16 Unit = LetterRow.Units[static_cast<std::size_t>(Y * PageUnits + (Left + X) / TexelsAUnit)];
				if ((Unit >> ((Left + X) % TexelsAUnit * 4 + Glyph.Plane * 2) & 3) != 0)
				{
					return true;
				}
			}
			return false;
		};
		int32 First = 0;
		int32 Last = FMesFont::CellWidth - 1;
		while (First <= Last && !IsInked(First))
		{
			++First;
		}
		while (Last >= First && !IsInked(Last))
		{
			--Last;
		}
		Glyph.First = static_cast<int8>(First);
		Glyph.Last = static_cast<int8>(Last);
		return Glyphs.emplace(KeyOf(Code), Glyph).first->second;
	}

	FDrawTexture FPanelArt::LettersTexture(uint8 Plane)
	{
		FDrawTexture Texture;
		Texture.Page = {LettersX, 0, ETextureDepth::Indexed4, EBlendMode::Average};
		Texture.Clut = {Plane * 16, LetterClutY};
		return Texture;
	}

	std::shared_ptr<IDisplayVram> FPanelArt::Follow()
	{
		Shown->Follow(Vram);
		return Shown;
	}

	void FPanelArt::FollowPictures(const FDisplayFrame& Frame)
	{
		FDisplayTextureUses Uses;
		Uses.Sheets = BattlePictures;
		std::size_t Count = 0;
		for (const FDisplayLayer& Layer : Frame.Layers)
		{
			const FDisplayListPart* const Part = std::get_if<FDisplayListPart>(&Layer);
			if (Part != nullptr && Part->List->Vram == Shown && Count < Uses.Lists.size())
			{
				Uses.Lists[Count++] = &Part->List->Latest;
			}
		}
		Shown->FollowPictures(Vram, Uses);
	}
}
