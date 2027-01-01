#pragma once

#include <nlohmann/json.hpp>

#include <filesystem>
#include <string>

namespace Foundry
{

	// The prefab file-name convention: "<name>.fprefab.json".
	//
	// Owned here rather than duplicated per translation unit: AssetLibrary's
	// discovery filter and Prefab::NameFromPath both have to agree on it, and
	// two literals that merely happen to match drift silently.
	inline constexpr const char* c_PrefabSuffix = ".fprefab";
	inline constexpr const char* c_PrefabExtension = ".json";

	// A reusable entity subtree stored as JSON, discovered by AssetLibrary and
	// appended into a scene by Scene::InstantiatePrefab.
	//
	// The document has the same shape as a scene's entity list -- { version,
	// name, entities: [...] } -- so a prefab is a scene fragment that the
	// existing component registry can deserialize verbatim. Entities are flat:
	// the engine has no parent-child transform, so a prefab is a list rather
	// than a tree, and placing one offsets every entity's transform.
	//
	// Asset paths inside the document follow the same rule as scene JSON: they
	// are resolved through FileSystem::Resolve against the CURRENT project
	// directory, not against the prefab file. A prefab shared between projects
	// sitting at different depths therefore needs paths that resolve from each
	// of them, or an absolute path.
	class Prefab
	{
	public:
		Prefab() = default;
		Prefab(std::string name, nlohmann::json document, std::filesystem::path sourcePath);

		// Parses a prefab file. A missing file, an unreadable file and malformed
		// JSON all yield an invalid prefab plus a warning rather than throwing,
		// so a broken asset costs one entry in the content browser and not a
		// crash. The path resolves through FileSystem::Resolve, which means a
		// project-relative path and an absolute path both work.
		static Prefab LoadFromFile(const std::filesystem::path& path);

		bool SaveToFile(const std::filesystem::path& path) const;

		const std::string& GetName() const { return m_Name; }
		const nlohmann::json& GetDocument() const { return m_Document; }
		const std::filesystem::path& GetSourcePath() const { return m_SourcePath; }

		// False for a default-constructed prefab and for any failed load.
		bool IsValid() const { return m_Valid; }

		// The entities the document declares. Empty when the document has no
		// "entities" key, so callers can iterate without testing.
		const nlohmann::json& GetEntities() const;

		// The "name" field, or the file's stem when the document omits it.
		static std::string NameFromPath(const std::filesystem::path& path);

	private:
		std::string m_Name;
		nlohmann::json m_Document = nlohmann::json::object();
		std::filesystem::path m_SourcePath;
		bool m_Valid = false;
	};

} // namespace Foundry