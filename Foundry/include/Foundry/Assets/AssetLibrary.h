#pragma once

#include <Foundry/Assets/Prefab.h>

#include <cstddef>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace Foundry
{

	// Discovers and caches the JSON prefab assets under a set of search paths.
	//
	// Prefabs are the engine's first structured asset. Meshes, shaders, textures
	// and audio are still referenced by path and resolved by whichever
	// application draws them, so this manages the one asset kind that has a
	// loaded representation rather than pretending to cover all of them.
	//
	// Search paths are ordered: the first root holding a given prefab name wins,
	// which is what lets a project's own assets shadow the engine's. Pointers
	// returned here stay valid until the next Refresh or AddSearchPath.
	class AssetLibrary
	{
	public:
		// Resolved through FileSystem::Resolve, so a project-relative path and an
		// absolute path both work. Adding a root that is already present is a
		// no-op, which keeps the ordering stable across repeated setup.
		void AddSearchPath(const std::filesystem::path& root);
		const std::vector<std::filesystem::path>& GetSearchPaths() const { return m_SearchPaths; }

		// Drops every root and the cache built from them. Lets an owner rebuild
		// the library from a new set of roots without a second instance.
		void ClearSearchPaths();

		// Walks the search paths recursively for *.fprefab.json and rebuilds the
		// cache, returning how many prefabs were found. A file that fails to
		// parse is skipped with a warning rather than aborting the walk, so one
		// broken asset in a large tree costs one content-browser entry.
		std::size_t Refresh();

		// Case-insensitive lookup among cached prefabs. nullptr when unknown.
		const Prefab* FindPrefab(const std::string& name) const;

		// Looks in the cache, then tries each search path for
		// <name>.fprefab.json, caching whatever it finds. nullptr when no search
		// path has it. This is the on-demand path for a caller that knows the
		// name but has not refreshed.
		const Prefab* LoadPrefab(const std::string& name);

		// Every cached prefab, ordered by name so a content browser lists them
		// deterministically regardless of filesystem walk order.
		std::vector<Prefab> ListPrefabs() const;

	private:
		std::vector<std::filesystem::path> m_SearchPaths;
		std::unordered_map<std::string, Prefab> m_Cache; // Keyed by lowercased name.
	};

} // namespace Foundry