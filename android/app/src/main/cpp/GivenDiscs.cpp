#include "Foundation/GivenFiles.h"

#include <jni.h>

#include <filesystem>
#include <string>

/**
 * A disc image the player keeps where only the system reaches it, opened by the system: it stands for the empty file at
 * Path, which the game finds with the others of the folder (DiscFolder.java). The descriptor is the game's from now on.
 */
extern "C" JNIEXPORT void JNICALL Java_com_xenogearsds_app_NativeGame_giveFile(JNIEnv* Env, jclass, jbyteArray Path, jint Descriptor)
{
	std::u8string Text(static_cast<std::size_t>(Env->GetArrayLength(Path)), u8'\0');
	Env->GetByteArrayRegion(Path, 0, static_cast<jsize>(Text.size()), reinterpret_cast<jbyte*>(Text.data()));
	Weltall::FGivenFiles::Give(std::filesystem::path(Text), Descriptor);
}
