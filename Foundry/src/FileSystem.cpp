#include "fpch.h"

#include "Foundry/Core/FileSystem.h"

#include "Foundry/Core/Log.h"

#include <fstream>
#include <sstream>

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
}