#include "fpch.h"

#include "Foundry/Core/FileSystem.h"

#include "Foundry/Core/Log.h"

#include <fstream>
#include <sstream>

// clang-format off
// The platform includes below are deliberately not sorted: each one is
// selected by a preprocessor branch, and SortIncludes would pull them out
// of their branches and reorder them against the block above.
#if defined(_WIN32)
#include <windows.h>
#else
#include <limits.h>
#endif

#if defined(__linux__)
#include <unistd.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif
// clang-format on

namespace Foundry
{
	static std::filesystem::path s_ProjectPath;

	void FileSystem::SetProjectPath(const std::filesystem::path& path)
	{
		s_ProjectPath = path;
	}

	const std::filesystem::path& FileSystem::GetProjectPath()
	{
		return s_ProjectPath;
	}

	std::filesystem::path FileSystem::Resolve(const std::filesystem::path& path)
	{
		if (path.is_absolute())
			return path;

		return s_ProjectPath / path;
	}

	std::string FileSystem::ResolveString(const std::filesystem::path& path)
	{
		return Resolve(path).string();
	}

	std::string FileSystem::ReadFile(const std::filesystem::path& path)
	{
		const std::filesystem::path resolved = Resolve(path);
		std::ifstream file(resolved, std::ios::binary);
		if (!file.is_open())
		{
			FZ_LOG_ERROR("Could not open '{0}' for reading.", resolved.string());
			return {};
		}

		std::ostringstream contents;
		contents << file.rdbuf();
		return contents.str();
	}

	std::filesystem::path FileSystem::GetExecutablePath()
	{
#if defined(_WIN32)
		wchar_t buffer[MAX_PATH] = {};
		const DWORD length = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
		if (length == 0 || length >= MAX_PATH)
			return {};

		// The pointer-pair constructor, not (buffer, length): path has no
		// (pointer, size) overload, so the DWORD would be matched against the
		// trailing format parameter and fail to convert. GetModuleFileNameW
		// null-terminates on success, so length is the count of characters
		// written and buffer + length is one past the last of them.
		return std::filesystem::path(buffer, buffer + length);
#elif defined(__linux__)
		char buffer[PATH_MAX] = {};
		const ssize_t length = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
		if (length <= 0)
			return {};

		return std::filesystem::path(buffer);
#elif defined(__APPLE__)
		char buffer[PATH_MAX] = {};
		uint32_t size = sizeof(buffer);
		if (_NSGetExecutablePath(buffer, &size) != 0)
			return {};

		return std::filesystem::path(buffer);
#else
		return {};
#endif
	}

	std::filesystem::path FileSystem::GetExecutableDirectory()
	{
		const std::filesystem::path path = GetExecutablePath();
		if (path.empty())
			return {};

		return path.parent_path();
	}
}