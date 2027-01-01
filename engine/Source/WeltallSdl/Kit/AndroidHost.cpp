#include "Kit/AndroidHost.h"

#if defined(SDL_PLATFORM_ANDROID)
#include "Kit/Gpu/SecondWindow.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_system.h>

#include <android/native_window_jni.h>
#include <jni.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <mutex>
#include <utility>

/** The name Java looks for the native method of the app's class NativeGame by. */
#define NATIVE_GAME(Method) Java_com_xenogearsds_app_NativeGame_##Method

namespace SdlKit
{
	namespace
	{
		/** The activity's method Name, called with what follows; the objects made on the way let go after. */
		class FActivityCall
		{
		public:
			FActivityCall(const char* Name, const char* Signature) : Env(static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv()))
			{
				if (Env == nullptr || Env->PushLocalFrame(16) != 0)
				{
					Env = nullptr;
					return;
				}
				Activity = static_cast<jobject>(SDL_GetAndroidActivity());
				Method = Activity != nullptr ? Env->GetMethodID(Env->GetObjectClass(Activity), Name, Signature) : nullptr;
				Cleared();
			}

			~FActivityCall()
			{
				if (Env != nullptr)
				{
					Env->PopLocalFrame(nullptr);
				}
			}

			FActivityCall(const FActivityCall&) = delete;
			FActivityCall& operator=(const FActivityCall&) = delete;

			bool IsReady() const { return Method != nullptr; }

			/** Words in Java's own form of UTF-8 would lose what lies past the first plane, so they go as bytes. */
			jbyteArray Bytes(const std::string& Words) const
			{
				const jbyteArray Array = Env->NewByteArray(static_cast<jsize>(Words.size()));
				if (Array != nullptr)
				{
					Env->SetByteArrayRegion(Array, 0, static_cast<jsize>(Words.size()), reinterpret_cast<const jbyte*>(Words.data()));
				}
				return Array;
			}

			template <typename... TArguments>
			void Void(TArguments... Arguments)
			{
				if (IsReady())
				{
					Env->CallVoidMethod(Activity, Method, Arguments...);
					Cleared();
				}
			}

			/** The numbers a method answers; none where it answers null. */
			std::vector<int> AnsweredNumbers()
			{
				std::vector<int> Answer;
				if (IsReady())
				{
					const jintArray Array = static_cast<jintArray>(Env->CallObjectMethod(Activity, Method));
					if (!Cleared() && Array != nullptr)
					{
						Answer.resize(static_cast<std::size_t>(Env->GetArrayLength(Array)));
						Env->GetIntArrayRegion(Array, 0, static_cast<jsize>(Answer.size()), Answer.data());
					}
				}
				return Answer;
			}

			/** The bytes a method answers; nothing where it answers null. */
			template <typename... TArguments>
			std::optional<std::string> AnsweredBytesIfAny(TArguments... Arguments)
			{
				if (!IsReady())
				{
					return std::nullopt;
				}
				const jbyteArray Array = static_cast<jbyteArray>(Env->CallObjectMethod(Activity, Method, Arguments...));
				if (Cleared() || Array == nullptr)
				{
					return std::nullopt;
				}
				std::string Answer(static_cast<std::size_t>(Env->GetArrayLength(Array)), '\0');
				Env->GetByteArrayRegion(Array, 0, static_cast<jsize>(Answer.size()), reinterpret_cast<jbyte*>(Answer.data()));
				return Answer;
			}

			/** The same; none of them where it answers null. */
			template <typename... TArguments>
			std::string AnsweredBytes(TArguments... Arguments)
			{
				return AnsweredBytesIfAny(Arguments...).value_or(std::string());
			}

			/** Whether a method answers true; bUnasked where the activity has no such method. */
			template <typename... TArguments>
			bool Answered(bool bUnasked, TArguments... Arguments)
			{
				if (!IsReady())
				{
					return bUnasked;
				}
				const jboolean Answer = Env->CallBooleanMethod(Activity, Method, Arguments...);
				return !Cleared() && Answer == JNI_TRUE;
			}

			/** The number a method answers; Unasked where it cannot be asked. */
			template <typename... TArguments>
			int AnsweredNumber(int Unasked, TArguments... Arguments)
			{
				if (!IsReady())
				{
					return Unasked;
				}
				const jint Answer = Env->CallIntMethod(Activity, Method, Arguments...);
				return Cleared() ? Unasked : static_cast<int>(Answer);
			}

		private:
			/** An exception the call threw is logged and forgotten; whether there was one. */
			bool Cleared() const
			{
				if (!Env->ExceptionCheck())
				{
					return false;
				}
				Env->ExceptionDescribe();
				Env->ExceptionClear();
				return true;
			}

			JNIEnv* Env;
			jobject Activity = nullptr;
			jmethodID Method = nullptr;
		};

		std::string TextOf(JNIEnv* Env, jbyteArray Array)
		{
			std::string Text(Array != nullptr ? static_cast<std::size_t>(Env->GetArrayLength(Array)) : 0, '\0');
			if (!Text.empty())
			{
				Env->GetByteArrayRegion(Array, 0, static_cast<jsize>(Text.size()), reinterpret_cast<jbyte*>(Text.data()));
			}
			return Text;
		}

		std::string LinesOf(const std::vector<std::string>& Texts)
		{
			std::string Lines;
			for (const std::string& Text : Texts)
			{
				Lines += Text + "\n";
			}
			return Lines;
		}

		struct FChoosing
		{
			std::mutex Access;
			std::function<void(const std::string&)> Told;
		};

		FChoosing& Choosing()
		{
			static FChoosing* const Only = new FChoosing();
			return *Only;
		}

		struct FSaveFolderChoosing
		{
			std::mutex Access;
			std::function<void()> Told;
		};

		FSaveFolderChoosing& SaveFolderChoosing()
		{
			static FSaveFolderChoosing* const Only = new FSaveFolderChoosing();
			return *Only;
		}

		struct FTransfers
		{
			std::mutex Access;
			AndroidHost::FTransferEars Ears;
		};

		FTransfers& Transfers()
		{
			static FTransfers* const Only = new FTransfers();
			return *Only;
		}

		/** The setup page's last button pressed and not yet taken; -1 for none. */
		std::atomic<int> SetupAnswer{-1};
	}

	namespace AndroidHost
	{
		void ChooseFolder(std::function<void(const std::string& Folder)> Told)
		{
			{
				const std::lock_guard Lock(Choosing().Access);
				Choosing().Told = std::move(Told);
			}
			FActivityCall("chooseDiscFolder", "()V").Void();
		}

		void ShowSetup(const std::string& Text)
		{
			FActivityCall Call("showSetup", "([B)V");
			if (Call.IsReady())
			{
				Call.Void(Call.Bytes(Text));
			}
		}

		void HideSetup()
		{
			FActivityCall("hideSetup", "()V").Void();
		}

		void KeepDiscs(const std::vector<std::string>& Files)
		{
			static std::vector<std::string> Kept;
			if (Kept == Files)
			{
				return;
			}
			Kept = Files;
			FActivityCall Call("keepDiscs", "([B)V");
			if (Call.IsReady())
			{
				Call.Void(Call.Bytes(LinesOf(Files)));
			}
		}

		void LookThroughDiscs()
		{
			FActivityCall("lookThroughDiscs", "()V").Void();
		}

		std::optional<ESetupAnswer> TakeSetupAnswer()
		{
			const int Answer = SetupAnswer.exchange(-1);
			return Answer >= 0 && Answer <= static_cast<int>(ESetupAnswer::Exit) ? std::optional(static_cast<ESetupAnswer>(Answer)) : std::nullopt;
		}

		bool HasSecondDisplay()
		{
			// An activity that cannot tell is taken to have one: the player could not switch it off or on again otherwise.
			return FActivityCall("hasSecondDisplay", "()Z").Answered(true);
		}

		void UseSecondDisplay(bool bUse)
		{
			static std::optional<bool> Used;
			if (std::exchange(Used, bUse) != bUse)
			{
				FActivityCall("useSecondDisplay", "(Z)V").Void(static_cast<jboolean>(bUse ? JNI_TRUE : JNI_FALSE));
			}
		}

		void Type(ETyped What)
		{
			FActivityCall("type", "(I)V").Void(static_cast<jint>(What));
		}

		std::vector<int> DisplayRates()
		{
			return FActivityCall("displayRates", "()[I").AnsweredNumbers();
		}

		void UseDisplayRate(int Rate)
		{
			FActivityCall("useDisplayRate", "(I)V").Void(static_cast<jint>(Rate));
		}

		void SetTransferEars(FTransferEars Ears)
		{
			const bool bHears = static_cast<bool>(Ears.Told);
			{
				const std::lock_guard Lock(Transfers().Access);
				Transfers().Ears = std::move(Ears);
			}
			if (bHears)
			{
				FActivityCall("hearTransfers", "()V").Void();
			}
		}

		void StartTransfer(int Kind, const std::string& Path, const std::string& Name)
		{
			FActivityCall Call("startTransfer", "(I[B[B)V");
			if (Call.IsReady())
			{
				Call.Void(static_cast<jint>(Kind), Call.Bytes(Path), Call.Bytes(Name));
			}
		}

		int OpenPicked(const std::string& Address)
		{
			FActivityCall Call("openPicked", "([B)I");
			return Call.IsReady() ? Call.AnsweredNumber(-1, Call.Bytes(Address)) : -1;
		}

		void KeepPicked(const std::vector<std::string>& Addresses)
		{
			FActivityCall Call("keepPicked", "([B)V");
			if (Call.IsReady())
			{
				Call.Void(Call.Bytes(LinesOf(Addresses)));
			}
		}

		void SetSaveFolderChosen(std::function<void()> Told)
		{
			const std::lock_guard Lock(SaveFolderChoosing().Access);
			SaveFolderChoosing().Told = std::move(Told);
		}

		void ChooseSaveFolder()
		{
			FActivityCall("chooseSaveFolder", "()V").Void();
		}

		void ForgetSaveFolder()
		{
			FActivityCall("forgetSaveFolder", "()V").Void();
		}

		FSaveFolderChosen SaveFolder()
		{
			const std::string Answer = FActivityCall("saveFolder", "()[B").AnsweredBytes();
			const std::size_t End = Answer.find('\n');
			return End == std::string::npos ? FSaveFolderChosen{} : FSaveFolderChosen{Answer.substr(0, End), Answer.substr(End + 1)};
		}

		std::optional<std::vector<std::string>> ListSaveFolder()
		{
			const std::optional<std::string> Answer = FActivityCall("listSaveFolder", "()[B").AnsweredBytesIfAny();
			if (!Answer)
			{
				return std::nullopt;
			}
			std::vector<std::string> Files;
			for (std::size_t At = 0; At < Answer->size();)
			{
				const std::size_t End = std::min(Answer->find('\n', At), Answer->size());
				Files.push_back(Answer->substr(At, End - At));
				At = End + 1;
			}
			return Files;
		}

		std::optional<std::string> ReadSaveFolder(const std::string& Path)
		{
			FActivityCall Call("readSaveFolder", "([B)[B");
			return Call.IsReady() ? Call.AnsweredBytesIfAny(Call.Bytes(Path)) : std::nullopt;
		}

		bool WriteSaveFolder(const std::string& Path, const std::string& Bytes)
		{
			FActivityCall Call("writeSaveFolder", "([B[B)Z");
			return Call.IsReady() && Call.Answered(false, Call.Bytes(Path), Call.Bytes(Bytes));
		}

		bool RemoveSaveFolder(const std::string& Path)
		{
			FActivityCall Call("removeSaveFolder", "([B)Z");
			return Call.IsReady() && Call.Answered(false, Call.Bytes(Path));
		}

		FWebPage Fetch(const FWebQuery& Query, int Seconds)
		{
			FActivityCall Call("fetch", "([B[B[BI)[B");
			if (!Call.IsReady())
			{
				return {};
			}
			// The status in the first two bytes, the page after them.
			const std::string Answer = Call.AnsweredBytes(Call.Bytes(Query.Address), Call.Bytes(Query.Agent), Call.Bytes(Query.Form), static_cast<jint>(Seconds));
			if (Answer.size() < 2)
			{
				return {};
			}
			return {static_cast<unsigned char>(Answer[0]) << 8 | static_cast<unsigned char>(Answer[1]), Answer.substr(2)};
		}

		void VibrateForTouch()
		{
			FActivityCall("vibrateForTouch", "()V").Void();
		}
	}
}

extern "C"
{
	// The other display's presentation has a surface to draw on, or loses it; on the system's thread, as all of these.
	JNIEXPORT void JNICALL NATIVE_GAME(offerSurface)(JNIEnv* Env, jclass, jobject Surface, jint Width, jint Height, jfloat Rate)
	{
		if (ANativeWindow* const Window = ANativeWindow_fromSurface(Env, Surface))
		{
			SdlKit::SecondSurface::Offer(Window, Width, Height, Rate);
			ANativeWindow_release(Window);
		}
	}

	JNIEXPORT void JNICALL NATIVE_GAME(withdrawSurface)(JNIEnv*, jclass)
	{
		SdlKit::SecondSurface::Withdraw();
	}

	JNIEXPORT void JNICALL NATIVE_GAME(touch)(JNIEnv*, jclass, jint Kind, jint Finger, jfloat X, jfloat Y)
	{
		SdlKit::SecondSurface::Touch({static_cast<SdlKit::FSecondTouch::EKind>(Kind), static_cast<Uint64>(Finger) + 1, X, Y});
	}

	JNIEXPORT void JNICALL NATIVE_GAME(setupAnswered)(JNIEnv*, jclass, jint Button)
	{
		SdlKit::SetupAnswer = Button;
	}

	JNIEXPORT void JNICALL NATIVE_GAME(folderChosen)(JNIEnv* Env, jclass, jbyteArray Folder)
	{
		std::function<void(const std::string&)> Told;
		{
			SdlKit::FChoosing& Choosing = SdlKit::Choosing();
			const std::lock_guard Lock(Choosing.Access);
			Told = std::exchange(Choosing.Told, nullptr);
		}
		if (Told)
		{
			Told(SdlKit::TextOf(Env, Folder));
		}
	}

	JNIEXPORT void JNICALL NATIVE_GAME(saveFolderChosen)(JNIEnv*, jclass)
	{
		SdlKit::FSaveFolderChoosing& Choosing = SdlKit::SaveFolderChoosing();
		const std::lock_guard Lock(Choosing.Access);
		if (Choosing.Told)
		{
			Choosing.Told();
		}
	}

	JNIEXPORT void JNICALL NATIVE_GAME(transferTold)(JNIEnv* Env, jclass, jint Kind, jint State, jint Failure, jbyteArray Name, jint File, jint Files,
		jlong Copied, jlong Total, jbyteArray Detail)
	{
		SdlKit::FTransfers& Transfers = SdlKit::Transfers();
		const std::lock_guard Lock(Transfers.Access);
		if (Transfers.Ears.Told)
		{
			Transfers.Ears.Told({Kind, State, Failure, SdlKit::TextOf(Env, Name), File, Files, Copied, Total, SdlKit::TextOf(Env, Detail)});
		}
	}

	JNIEXPORT jboolean JNICALL NATIVE_GAME(linkPack)(JNIEnv* Env, jclass, jint Descriptor, jbyteArray Name, jbyteArray Address)
	{
		SdlKit::FTransfers& Transfers = SdlKit::Transfers();
		const std::lock_guard Lock(Transfers.Access);
		if (!Transfers.Ears.Link)
		{
			close(Descriptor);
			return JNI_FALSE;
		}
		return Transfers.Ears.Link(Descriptor, SdlKit::TextOf(Env, Name), SdlKit::TextOf(Env, Address)) ? JNI_TRUE : JNI_FALSE;
	}
}
#endif
