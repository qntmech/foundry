#include <Foundry/Assets/Prefab.h>

#include <Foundry/Core/FileSystem.h>
#include <Foundry/Core/Log.h>

#include <algorithm>
#include <cctype>
#include <fstream>

namespace Foundry
{

	Prefab::Prefab(std::string name, nlohmann::json document, std::filesystem::path sourcePath)
	    : m_Name(std::move(name)), m_Document(std::move(document)), m_SourcePath(std::move(sourcePath)), m_Valid(true)
	{
	}

	std::string Prefab::NameFromPath(const std::filesystem::path& path)
	{
		// "cube.fprefab.json" -> path::stem() gives "cube.fprefab", so the
		// prefab suffix comes off as well as the extension.
		std::string stem = path.stem().string();

		const std::string suffix = c_PrefabSuffix;
		if (stem.size() > suffix.size() && std::equal(suffix.rbegin(), suffix.rend(), stem.rbegin(),
		                                              [](char a, char b)
		                                              {
			                                              return std::tolower(static_cast<unsigned char>(a)) ==
			                                                     std::tolower(static_cast<unsigned char>(b));
		                                              }))
		{
			stem.erase(stem.size() - suffix.size());
		}

		return stem;
	}

	Prefab Prefab::LoadFromFile(const std::filesystem::path& path)
	{
		const std::filesystem::path resolved = FileSystem::Resolve(path);

		std::ifstream file(resolved);
		if (!file)
		{
			FZ_LOG_WARN("Could not open prefab '{}' for reading", resolved.string());
			return Prefab{};
		}

		nlohmann::json document;
		try
		{
			file >> document;
		}
		catch (const nlohmann::json::exception& exception)
		{
			FZ_LOG_WARN("Malformed prefab '{}': {}", resolved.string(), exception.what());
			return Prefab{};
		}

		// The document's own name wins; the filename is the fallback so a prefab
		// dropped into the asset tree without a name still gets a usable one.
		const std::string name = document.value("name", std::string{});
		const std::string resolvedName = name.empty() ? NameFromPath(resolved) : name;

		return Prefab(resolvedName, std::move(document), resolved);
	}

	bool Prefab::SaveToFile(const std::filesystem::path& path) const
	{
		const std::filesystem::path resolved = FileSystem::Resolve(path);

		std::ofstream file(resolved);
		if (!file)
		{
			FZ_LOG_WARN("Could not open '{}' for writing", resolved.string());
			return false;
		}

		file << m_Document.dump(2) << '\n';
		if (!file)
		{
			FZ_LOG_WARN("Failed writing prefab '{}'", resolved.string());
			return false;
		}

		return true;
	}

	const nlohmann::json& Prefab::GetEntities() const
	{
		const auto it = m_Document.find("entities");
		if (it == m_Document.end() || !it->is_array())
		{
			static const nlohmann::json empty = nlohmann::json::array();
			return empty;
		}

		return *it;
	}

} // namespace Foundry