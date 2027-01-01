#pragma once

#include <filesystem>

namespace FoundryTest
{
	// A directory the tests can write scratch files into.
	//
	// std::filesystem::temp_directory_path() throws when the directory it resolves
	// to does not exist, which happens on this machine: the environment carries a
	// lowercase `tmp` pointing at an MSYS-style path (/c/Users/...), MSVC's getenv
	// is case-insensitive so that entry wins over TMP and TEMP, and the result is
	// then resolved relative to the current drive as C:\c\Users\... - a path that
	// is not a directory. Fall back to the working directory, which the tests
	// already write into successfully.
	inline const std::filesystem::path& ScratchDirectory()
	{
		static const std::filesystem::path s_Path = []
		{
			try
			{
				return std::filesystem::temp_directory_path();
			}
			catch (const std::filesystem::filesystem_error&)
			{
				return std::filesystem::current_path();
			}
		}();

		return s_Path;
	}
}