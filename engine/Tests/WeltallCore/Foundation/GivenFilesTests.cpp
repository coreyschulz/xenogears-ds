#include "Foundation/GivenFiles.h"

#include <catch_amalgamated.hpp>

#if !defined(_WIN32)
#include <array>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <unistd.h>

using namespace Weltall;

namespace
{
	/** An open file of these bytes that no path leads to, as a document another app keeps. */
	int OpenDocument(const std::string& Bytes)
	{
		std::string Name = (std::filesystem::temp_directory_path() / "weltall-given-XXXXXX").string();
		const int File = ::mkstemp(Name.data());
		REQUIRE(File >= 0);
		::unlink(Name.c_str());
		REQUIRE(::write(File, Bytes.data(), Bytes.size()) == static_cast<ssize_t>(Bytes.size()));
		return File;
	}

	std::string Start(const IByteSource& Source)
	{
		std::array<uint8, 4> Bytes{};
		REQUIRE(Source.Read(0, Bytes));
		return {Bytes.begin(), Bytes.end()};
	}
}

TEST_CASE("A path the system gave a file for opens that file, any other the one that lies there", "[Foundation]")
{
	const std::filesystem::path Folder = std::filesystem::temp_directory_path() / "weltall-given-files";
	const std::filesystem::path Path = Folder / "disc.mdf";
	CHECK_FALSE(FGivenFiles::Open(Path));

	FGivenFiles::Give(Path, OpenDocument("first document"));
	const auto First = FGivenFiles::Open(Folder / "." / "disc.mdf");
	REQUIRE(First);
	CHECK((*First)->Size() == 14);
	CHECK(Start(**First) == "firs");

	// What was opened goes on when another file is given for the path, and when none is any more.
	FGivenFiles::Give(Path, OpenDocument("second"));
	const auto Second = FGivenFiles::Open(Path);
	REQUIRE(Second);
	CHECK((*Second)->Size() == 6);
	FGivenFiles::Forget();
	CHECK_FALSE(FGivenFiles::Open(Path));
	CHECK(Start(**First) == "firs");
	CHECK(Start(**Second) == "seco");
}
#endif
