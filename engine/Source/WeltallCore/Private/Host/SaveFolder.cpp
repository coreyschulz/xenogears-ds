#include "Host/SaveFolder.h"

#include "Foundation/PathText.h"
#include "Foundation/Sha1.h"
#include "Foundation/WholeFiles.h"
#include "Game/OriginalSave.h"
#include "Game/SaveStore.h"
#include "Menu/OptionsText.h"

#include <algorithm>
#include <map>
#include <set>
#include <sstream>
#include <system_error>
#include <utility>

namespace Weltall
{
	namespace
	{
		/** Beside the saves, and hidden, so that no backup holds it: it goes with them where they go. */
		constexpr const char* NotesName = ".SaveFolder.txt";
		constexpr const char* NotesHeading = "Xenogears DS save folder 1";

		/** A save as it was when both sides were last the same. */
		struct FNote
		{
			std::string Digest;
			/** The folder's was about to be written: where it is damaged, or gone, that was broken off. */
			bool bWriting = false;
		};

		/** What is noted of the saves, by their paths, for one folder. */
		struct FNotes
		{
			std::string Folder;
			std::map<std::string, FNote> Saves;
		};

		FNotes ReadNotes(const std::filesystem::path& File, const std::string& Folder)
		{
			FNotes Notes{Folder, {}};
			const auto Bytes = ReadWholeFile(File);
			if (!Bytes || !*Bytes)
			{
				return Notes;
			}
			std::istringstream Lines(std::string((*Bytes)->begin(), (*Bytes)->end()));
			std::string Line;
			if (!std::getline(Lines, Line) || Line != NotesHeading || !std::getline(Lines, Line) || Line != Folder)
			{
				// Of another folder: nothing is known of this one.
				return Notes;
			}
			std::string Digest;
			std::string Writing;
			std::string Path;
			while (Lines >> Digest >> Writing >> Path)
			{
				Notes.Saves[Path] = {Digest, Writing == "w"};
			}
			return Notes;
		}

		std::optional<FError> WriteNotes(const std::filesystem::path& File, const FNotes& Notes)
		{
			std::string Text = std::string(NotesHeading) + "\n" + Notes.Folder + "\n";
			for (const auto& [Path, Note] : Notes.Saves)
			{
				Text += Note.Digest + (Note.bWriting ? " w " : " - ") + Path + "\n";
			}
			return ReplaceWholeFile(File, std::span(reinterpret_cast<const uint8*>(Text.data()), Text.size()));
		}

		std::string DigestOf(std::span<const uint8> Bytes)
		{
			return FSha1::ToHex(FSha1::Hash(Bytes));
		}

		uint32 PlayTimeOf(std::span<const uint8> Bytes)
		{
			const TResult<FOriginalSave> Save = FOriginalSave::FromData(Bytes);
			return Save ? Save->PlayTime() : 0;
		}

		/** A save on one of the sides. */
		struct FSide
		{
			std::optional<std::vector<uint8>> Bytes;
			/** It is there, but no save, or cannot be read. */
			bool bDamaged = false;
			std::string Digest;

			bool IsThere() const { return Bytes.has_value(); }
		};

		FSide SideOf(TResult<std::optional<std::vector<uint8>>> Read)
		{
			FSide Side;
			if (!Read)
			{
				Side.bDamaged = true;
			}
			else if (*Read)
			{
				Side.bDamaged = !FOriginalSave::FromData(**Read);
				Side.Digest = DigestOf(**Read);
				Side.Bytes = std::move(**Read);
			}
			return Side;
		}
	}

	FSaveFolderSync::FSaveFolderSync(ISaveFolderStorage& InStorage, FReportLine InReport) : Storage(InStorage), Report(std::move(InReport))
	{
	}

	FSaveFolderSync::~FSaveFolderSync() = default;

	void FSaveFolderSync::Use(std::filesystem::path Saves, std::string Within)
	{
		Finish();
		{
			const std::lock_guard Lock(Access);
			Root = std::move(Saves);
			Prefix = Within.empty() ? std::string() : std::move(Within) + "/";
			Waiting.clear();
			Differing.clear();
			Chosens.clear();
			Current.Conflicts.clear();
			++Current.Revision;
		}
		Start();
	}

	FSaveFolderStatus FSaveFolderSync::Status() const
	{
		const std::lock_guard Lock(Access);
		return Current;
	}

	bool FSaveFolderSync::Choose()
	{
		{
			const std::lock_guard Lock(Access);
			if (Current.bChoosing)
			{
				return false;
			}
			Current.bChoosing = true;
			++Current.Revision;
		}
		Storage.Choose();
		return true;
	}

	void FSaveFolderSync::Chosen()
	{
		{
			const std::lock_guard Lock(Access);
			Current.bChoosing = false;
			++Current.Revision;
		}
		Start();
	}

	bool FSaveFolderSync::Sync()
	{
		if (Status().State == ESaveFolderState::None)
		{
			return false;
		}
		Start();
		return true;
	}

	bool FSaveFolderSync::Stop()
	{
		if (Status().State == ESaveFolderState::None)
		{
			return false;
		}
		Storage.Forget();
		{
			const std::lock_guard Lock(Access);
			Waiting.clear();
		}
		Start();
		return true;
	}

	bool FSaveFolderSync::Resolve(int32 Slot, bool bKeepFolders)
	{
		{
			const std::lock_guard Lock(Access);
			const auto Is = [Slot](const FDiffering& One) { return One.Told.Slot == Slot; };
			const auto Found = std::ranges::find_if(Differing, Is);
			if (Found == Differing.end())
			{
				return false;
			}
			Chosens.push_back({*Found, bKeepFolders});
			Differing.erase(Found);
			std::erase_if(Current.Conflicts, [Slot](const FSaveConflict& One) { return One.Slot == Slot; });
			ToldConflicts = Differing.size();
			++Current.Revision;
		}
		Start();
		return true;
	}

	void FSaveFolderSync::Finish()
	{
		Worker.Finish();
	}

	void FSaveFolderSync::Start()
	{
		{
			const std::lock_guard Lock(Access);
			if (Root.empty())
			{
				// No game yet: the sync comes with it.
				return;
			}
			if (bRunning)
			{
				bAgain = true;
				return;
			}
			bRunning = true;
		}
		Worker.Start([this]() { Run(); });
	}

	void FSaveFolderSync::Run()
	{
		for (;;)
		{
			std::filesystem::path Saves;
			std::string Within;
			std::vector<FChoice> Choices;
			const bool bThere = !Storage.Id().empty();
			const std::string Place = bThere ? Storage.Place() : std::string();
			{
				const std::lock_guard Lock(Access);
				bAgain = false;
				Saves = Root;
				Within = Prefix;
				Choices.swap(Chosens);
				Current.Folder = Place;
				Current.State = bThere ? ESaveFolderState::Syncing : ESaveFolderState::None;
				++Current.Revision;
			}
			FPass Done = Pass(Saves, Within, Choices);
			{
				const std::lock_guard Lock(Access);
				bAgain = bAgain || Done.bAgain;
				Differing = std::move(Done.Conflicts);
				Current.Conflicts.clear();
				for (const FDiffering& One : Differing)
				{
					Current.Conflicts.push_back(One.Told);
				}
				// Those of the last time are among them, or were for what is there no longer.
				Waiting = std::move(Done.Incoming);
				Current.State = Waiting.empty() && !bAgain ? Done.State : ESaveFolderState::Syncing;
				++Current.Revision;
				if (!bAgain)
				{
					bRunning = false;
					return;
				}
			}
		}
	}

	FSaveFolderSync::FPass FSaveFolderSync::Pass(const std::filesystem::path& Saves, const std::string& Within, const std::vector<FChoice>& Choices)
	{
		FPass Done;
		const std::filesystem::path NotesFile = Saves / NotesName;
		const std::string Folder = Storage.Id();
		if (Folder.empty())
		{
			// One chosen again later is looked at afresh: nothing is removed there for what was removed here meanwhile.
			std::error_code Ignored;
			std::filesystem::remove(NotesFile, Ignored);
			return Done;
		}
		const TResult<std::vector<std::string>> Listed = Storage.List();
		if (!Listed)
		{
			Report(EReport::Warning, "The save folder cannot be looked through: " + Listed.Error().Message);
			Done.State = ESaveFolderState::Unreachable;
			return Done;
		}
		Done.State = ESaveFolderState::Synced;
		const std::set<std::string> There(Listed->begin(), Listed->end());
		FNotes Notes = ReadNotes(NotesFile, Folder);

		/** What goes to the folder: a save, or nothing where the one there is removed. */
		struct FOutgoing
		{
			std::string Path;
			FSide Here;
			FSide Was;
		};
		std::vector<FOutgoing> Outgoing;

		const auto ReadThere = [&](const std::string& Path, bool bListed) -> FSide
		{
			if (!bListed)
			{
				return {};
			}
			TResult<std::vector<uint8>> Bytes = Storage.Read(Within + Path);
			return SideOf(Bytes ? TResult<std::optional<std::vector<uint8>>>(std::optional(std::move(*Bytes))) : Bytes.Error());
		};

		for (int32 Slot = 0; Slot < FSaveStore::SlotCount; ++Slot)
		{
			const std::string Path = FSaveStore::SlotPath(Slot);
			FSide Here = SideOf(ReadWholeFile(Saves / Path));
			FSide Other = ReadThere(Path, There.contains(Within + Path));
			const auto Noted = Notes.Saves.find(Path);
			const bool bNoted = Noted != Notes.Saves.end();
			if (Here.bDamaged)
			{
				Report(EReport::Warning, "The save " + Path + " is damaged here, and left out of the sync");
				continue;
			}
			const bool bBrokenOff = Other.bDamaged && bNoted && Noted->second.bWriting;
			if (Other.bDamaged && !bBrokenOff)
			{
				Report(EReport::Warning, "The save " + Path + " in the save folder is damaged or cannot be read, and left alone");
				Done.State = ESaveFolderState::Damaged;
				continue;
			}
			if (bBrokenOff)
			{
				Outgoing.push_back({Path, std::move(Here), std::move(Other)});
				continue;
			}
			if (Here.Digest == Other.Digest)
			{
				if (Here.IsThere())
				{
					Notes.Saves[Path] = {Here.Digest, false};
				}
				else if (bNoted)
				{
					Notes.Saves.erase(Noted);
				}
				continue;
			}
			if (!Other.IsThere())
			{
				Outgoing.push_back({Path, std::move(Here), std::move(Other)});
				continue;
			}
			const bool bOtherUnchanged = bNoted && Noted->second.Digest == Other.Digest;
			if (!Here.IsThere())
			{
				if (bOtherUnchanged)
				{
					Outgoing.push_back({Path, std::move(Here), std::move(Other)});
				}
				else
				{
					Done.Incoming.push_back({Slot, std::nullopt, std::move(*Other.Bytes)});
				}
				continue;
			}
			const auto Choice = std::ranges::find_if(Choices, [&](const FChoice& One)
			{
				return One.Of.Told.Slot == Slot && One.Of.Here == Here.Digest && One.Of.There == Other.Digest;
			});
			const bool bHereUnchanged = bNoted && Noted->second.Digest == Here.Digest;
			if (Choice != Choices.end() ? Choice->bKeepFolders : bHereUnchanged)
			{
				Done.Incoming.push_back({Slot, std::move(Here.Bytes), std::move(*Other.Bytes)});
			}
			else if (Choice != Choices.end() || bOtherUnchanged)
			{
				Outgoing.push_back({Path, std::move(Here), std::move(Other)});
			}
			else
			{
				Done.Conflicts.push_back({{Slot, PlayTimeOf(*Here.Bytes), PlayTimeOf(*Other.Bytes)}, Here.Digest, Other.Digest});
			}
		}

		// Noted before anything is written there, so that a save half written is known for what it is.
		for (const FOutgoing& One : Outgoing)
		{
			if (One.Here.IsThere())
			{
				// What both had last stays known until the new one is there.
				FNote& Note = Notes.Saves[One.Path];
				Note.Digest = Note.Digest.empty() ? std::string("-") : Note.Digest;
				Note.bWriting = true;
			}
		}
		if (const std::optional<FError> Failed = WriteNotes(NotesFile, Notes))
		{
			Report(EReport::Warning, "Nothing goes to the save folder: " + Failed->Message);
			Done.State = ESaveFolderState::Unwritable;
			return Done;
		}
		int32 Sent = 0;
		for (const FOutgoing& One : Outgoing)
		{
			// Another program may have put a newer one there since it was read.
			if (One.Was.IsThere() && ReadThere(One.Path, true).Digest != One.Was.Digest)
			{
				Done.bAgain = true;
				continue;
			}
			std::optional<FError> Failed;
			if (One.Here.IsThere())
			{
				Failed = Storage.Write(Within + One.Path, *One.Here.Bytes);
				if (!Failed && ReadThere(One.Path, true).Digest != One.Here.Digest)
				{
					Failed = MakeError("it reads otherwise than it was written");
				}
			}
			else
			{
				Failed = Storage.Remove(Within + One.Path);
			}
			if (Failed)
			{
				Report(EReport::Warning, "The save " + One.Path + " in the save folder cannot be written: " + Failed->Message);
				Done.State = ESaveFolderState::Unwritable;
				continue;
			}
			++Sent;
			if (One.Here.IsThere())
			{
				Notes.Saves[One.Path] = {One.Here.Digest, false};
			}
			else
			{
				Notes.Saves.erase(One.Path);
			}
		}
		if (!Outgoing.empty())
		{
			if (const std::optional<FError> Failed = WriteNotes(NotesFile, Notes))
			{
				Report(EReport::Warning, "What went to the save folder is not noted: " + Failed->Message);
			}
		}
		if (Sent > 0 || !Done.Incoming.empty() || !Done.Conflicts.empty())
		{
			Report(EReport::Note, "Save folder: " + std::to_string(Sent) + " saves went there, " + std::to_string(Done.Incoming.size()) + " come from there, " +
				std::to_string(Done.Conflicts.size()) + " changed on both sides");
		}
		return Done;
	}

	std::optional<std::string> FSaveFolderSync::Follow(bool bHold)
	{
		namespace Text = OptionsText::Saves;
		if (bHold)
		{
			return std::nullopt;
		}
		std::vector<FIncoming> Incoming;
		std::filesystem::path Saves;
		std::optional<std::string> Line;
		{
			const std::lock_guard Lock(Access);
			Incoming.swap(Waiting);
			Saves = Root;
			if (Current.State != ESaveFolderState::Syncing && Current.State != ToldState)
			{
				ToldState = Current.State;
				if (ToldState == ESaveFolderState::Unreachable)
				{
					Line = std::string(Text::UnreachableNotice);
				}
				else if (ToldState == ESaveFolderState::Unwritable)
				{
					Line = std::string(Text::UnwritableNotice);
				}
			}
			if (const std::size_t Count = Differing.size(); std::exchange(ToldConflicts, Count) < Count)
			{
				Line = std::string(Text::ConflictNotice);
			}
		}
		if (Incoming.empty())
		{
			return Line;
		}
		int32 Count = 0;
		bool bFailed = false;
		for (const FIncoming& One : Incoming)
		{
			const std::filesystem::path File = Saves / FSaveStore::SlotPath(One.Slot);
			const auto Now = ReadWholeFile(File);
			if (!Now || *Now != One.Was)
			{
				// Saved to meanwhile: the next sync sees what becomes of it.
				continue;
			}
			if (const std::optional<FError> Failed = ReplaceWholeFile(File, One.Bytes))
			{
				Report(EReport::Warning, "A save of the save folder's cannot be put in its place: " + Failed->Message);
				bFailed = true;
				continue;
			}
			++Count;
		}
		if (bFailed)
		{
			// Not tried again by itself, which would go on for ever.
			const std::lock_guard Lock(Access);
			Current.State = ESaveFolderState::Unwritable;
			++Current.Revision;
		}
		else
		{
			Start();
		}
		if (Count > 0 && !Line)
		{
			Line = OptionsText::Fill(Text::GotSaves, {OptionsText::Counted(Text::OneSave, Text::ManySaves, Count)});
		}
		return Line;
	}
}
