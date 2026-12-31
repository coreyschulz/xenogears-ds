#include "Foundation/GivenFiles.h"

#include "Foundation/DescriptorByteSource.h"
#include "Foundation/FileByteSource.h"
#include "Foundation/PathText.h"

#if !defined(_WIN32)
#include <map>
#include <mutex>
#include <unistd.h>
#endif

namespace Weltall
{
#if !defined(_WIN32)
	namespace
	{
		struct FGiven
		{
			std::mutex Access;
			std::map<std::filesystem::path, int> Descriptors;
		};

		/** Kept to the program's end: a disc may be read until then. */
		FGiven& Given()
		{
			static FGiven* const All = new FGiven();
			return *All;
		}

		/** A descriptor of the caller's own for the file Path stands for; -1 where it stands for none, or none can be had. */
		int Duplicate(const std::filesystem::path& Path, bool& bGiven)
		{
			FGiven& All = Given();
			const std::lock_guard Lock(All.Access);
			const auto Found = All.Descriptors.find(Path.lexically_normal());
			bGiven = Found != All.Descriptors.end();
			return bGiven ? ::dup(Found->second) : -1;
		}
	}

	void FGivenFiles::Give(const std::filesystem::path& Path, int Descriptor)
	{
		FGiven& All = Given();
		const std::lock_guard Lock(All.Access);
		const auto [Place, bNew] = All.Descriptors.try_emplace(Path.lexically_normal(), Descriptor);
		if (!bNew)
		{
			::close(Place->second);
			Place->second = Descriptor;
		}
	}

	void FGivenFiles::Forget()
	{
		FGiven& All = Given();
		const std::lock_guard Lock(All.Access);
		for (const auto& [Path, Descriptor] : All.Descriptors)
		{
			::close(Descriptor);
		}
		All.Descriptors.clear();
	}
#else
	void FGivenFiles::Give(const std::filesystem::path&, int) {}
	void FGivenFiles::Forget() {}
#endif

	TResult<std::unique_ptr<IByteSource>> FGivenFiles::Open(const std::filesystem::path& Path)
	{
#if !defined(_WIN32)
		bool bGiven = false;
		const int Descriptor = Duplicate(Path, bGiven);
		if (bGiven)
		{
			auto File = FDescriptorByteSource::Take(Descriptor);
			return File ? TResult<std::unique_ptr<IByteSource>>(std::move(*File)) : MakeError(PathText(Path) + ": " + File.Error().Message);
		}
#endif
		auto File = FFileByteSource::Open(Path);
		return File ? TResult<std::unique_ptr<IByteSource>>(std::move(*File)) : File.Error();
	}
}
