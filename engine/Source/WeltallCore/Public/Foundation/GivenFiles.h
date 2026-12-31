#pragma once

#include "Foundation/ByteSource.h"
#include "Foundation/Result.h"
#include "Foundation/Types.h"

#include <filesystem>
#include <memory>

namespace Weltall
{
	/**
	 * Files the system gives the program open, not by a path it may open itself: an Android player's documents. Each stands
	 * under the path of an empty file the host made in its place, so that a folder of them is looked through like any
	 * other. Safe from any thread.
	 */
	class FGivenFiles
	{
	public:
		/** Path stands for the open file from now on, which is taken (closed once another is given, or Forget); a source opened before goes on. */
		WELTALLCORE_API static void Give(const std::filesystem::path& Path, int Descriptor);

		/** No path stands for a file any more. */
		WELTALLCORE_API static void Forget();

		/** The file Path stands for, or else the one that lies there (FFileByteSource). */
		WELTALLCORE_API static TResult<std::unique_ptr<IByteSource>> Open(const std::filesystem::path& Path);
	};
}
