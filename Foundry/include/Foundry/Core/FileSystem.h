#pragma once

#include "Foundry/Core/Base.h"

#include <filesystem>
#include <string>

namespace Foundry
{
	// Resolves project-relative asset paths. The project directory is set
	// once at startup, before the first Resolve call.
	class FileSystem
	{
	public:
		static void SetProjectPath(const std::filesystem::path& path);
		static const std::filesystem::path& GetProjectPath();

		// Resolves `path` against the project directory; absolute paths pass
		// through unchanged.
		static std::filesystem::path Resolve(const std::filesystem::path& path);

		static std::string ResolveString(const std::filesystem::path& path);

		// Reads a whole file; returns an empty string when it cannot be opened.
		static std::string ReadFile(const std::filesystem::path& path);

		// The full path of this process's executable, and the directory it
		// lives in. Empty when the platform cannot report one. Export uses the
		// directory to find the runtime executable and the loader DLLs beside
		// it, which is why it is a FileSystem concern rather than an editor
		// one: every executable resolves its neighbours the same way.
		static std::filesystem::path GetExecutablePath();
		static std::filesystem::path GetExecutableDirectory();
	};
}