#include <Foundry/Assets/AssetLibrary.h>

#include <Foundry/Core/FileSystem.h>
#include <Foundry/Core/Log.h>

#include <algorithm>
#include <cctype>

namespace Foundry
{

	namespace
	{

		// c_PrefabSuffix / c_PrefabExtension come from Prefab.h -- the naming
		// convention is owned there so the discovery filter and Prefab::NameFromPath
		// cannot drift apart.

		bool IsPrefabFile(const std::filesystem::path& path)
		{
			if (path.extension() != c_PrefabExtension)
				return false;

			// "cube.fprefab.json" has the extension ".json" and the stem
			// "cube.fprefab", so the suffix has to come off the stem too.
			const std::string suffix = c_PrefabSuffix;
			const std::string stem = path.stem().string();

			return stem.size() > suffix.size() && std::equal(suffix.rbegin(), suffix.rend(), stem.rbegin(),
			                                                 [](char a, char b)
			                                                 {
				                                                 return std::tolower(static_cast<unsigned char>(a)) ==
				                                                        std::tolower(static_cast<unsigned char>(b));
			                                                 });
		}

		std::string ToLowerName(const std::string& value)
		{
			std::string lower = value;
			std::transform(lower.begin(), lower.end(), lower.begin(),
			               [](unsigned char character)
			               {
				               return static_cast<char>(std::tolower(character));
			               });
			return lower;
		}

	} // namespace

	void AssetLibrary::AddSearchPath(const std::filesystem::path& root)
	{
		const std::filesystem::path resolved = FileSystem::Resolve(root);

		if (std::find(m_SearchPaths.begin(), m_SearchPaths.end(), resolved) == m_SearchPaths.end())
			m_SearchPaths.push_back(resolved);
	}

	void AssetLibrary::ClearSearchPaths()
	{
		m_SearchPaths.clear();
		m_Cache.clear();
	}

	std::size_t AssetLibrary::Refresh()
	{
		m_Cache.clear();

		for (const std::filesystem::path& root : m_SearchPaths)
		{
			if (!std::filesystem::is_directory(root))
				continue;

			for (const auto& entry : std::filesystem::recursive_directory_iterator(root))
			{
				if (!entry.is_regular_file() || !IsPrefabFile(entry.path()))
					continue;

				const Prefab prefab = Prefab::LoadFromFile(entry.path());
				if (!prefab.IsValid())
					continue;

				// The first root to claim a name wins, which is the shadowing
				// rule documented on the class.
				const std::string key = ToLowerName(prefab.GetName());
				if (m_Cache.contains(key))
					continue;

				m_Cache.emplace(key, prefab);
			}
		}

		return m_Cache.size();
	}

	const Prefab* AssetLibrary::FindPrefab(const std::string& name) const
	{
		const auto it = m_Cache.find(ToLowerName(name));
		return it == m_Cache.end() ? nullptr : &it->second;
	}

	const Prefab* AssetLibrary::LoadPrefab(const std::string& name)
	{
		if (const Prefab* const cached = FindPrefab(name))
			return cached;

		for (const std::filesystem::path& root : m_SearchPaths)
		{
			const std::filesystem::path candidate = root / (name + c_PrefabSuffix + c_PrefabExtension);
			if (!std::filesystem::exists(candidate))
				continue;

			const Prefab prefab = Prefab::LoadFromFile(candidate);
			if (!prefab.IsValid())
				continue;

			return &m_Cache.emplace(ToLowerName(prefab.GetName()), prefab).first->second;
		}

		return nullptr;
	}

	std::vector<Prefab> AssetLibrary::ListPrefabs() const
	{
		std::vector<Prefab> prefabs;
		prefabs.reserve(m_Cache.size());
		for (const auto& entry : m_Cache)
			prefabs.push_back(entry.second);

		std::sort(prefabs.begin(), prefabs.end(),
		          [](const Prefab& left, const Prefab& right)
		          {
			          return left.GetName() < right.GetName();
		          });

		return prefabs;
	}

} // namespace Foundry