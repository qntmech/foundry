#include <catch2/catch_test_macros.hpp>

#include <Foundry/Assets/AssetLibrary.h>
#include <Foundry/Assets/Prefab.h>
#include <Foundry/Core/FileSystem.h>
#include <Foundry/Scene/Entity.h>
#include <Foundry/Scene/MeshRendererComponent.h>
#include <Foundry/Scene/Scene.h>
#include <Foundry/Scene/TransformComponent.h>

#include <glm/glm.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "TestPaths.h"

using Foundry::AssetLibrary;
using Foundry::Entity;
using Foundry::MeshRendererComponent;
using Foundry::Prefab;
using Foundry::Scene;
using Foundry::TransformComponent;

namespace
{

	// A single-entity prefab: a cube with a transform and a mesh reference.
	const char* c_CubePrefab = R"({
		"version": 1,
		"name": "TestCube",
		"entities": [
			{
				"name": "Cube",
				"components": [
					{ "type": "Transform", "properties": { "position": [1.0, 2.0, 3.0] } },
					{ "type": "MeshRenderer", "properties": { "meshAsset": "assets/models/cube.gltf" } }
				]
			}
		]
	})";

	std::filesystem::path
	WriteFile(const std::filesystem::path& directory, const std::string& filename, const std::string& contents)
	{
		std::filesystem::create_directories(directory);

		const std::filesystem::path path = directory / filename;
		std::ofstream file(path);
		file << contents;
		file.close();
		return path;
	}

	std::filesystem::path WritePrefab(const std::string& name, const std::string& contents)
	{
		return WriteFile(FoundryTest::ScratchDirectory(), "foundry-test-" + name + ".fprefab.json", contents);
	}

	// A fresh root per test, so shadowing and discovery never see another test's
	// leftovers.
	std::filesystem::path MakeRoot(const std::string& name)
	{
		const std::filesystem::path root = FoundryTest::ScratchDirectory() / ("foundry-test-root-" + name);
		std::filesystem::remove_all(root);
		return root;
	}

	std::string PrefabWithEntityName(const std::string& entityName)
	{
		// A custom delimiter, because the entity name has to be wrapped in quotes
		// and R"(...)" would end at the first )" inside them. Both halves carry a
		// quote: the first closes the opening one, the second opens the closing.
		return R"json({"version":1,"name":"Shared","entities":[{"name":")json" + entityName + R"json(","components":[]}]})json";
	}

} // namespace

TEST_CASE("A prefab loads and reports the name from its document", "[prefab]")
{
	const std::filesystem::path path = WritePrefab("valid", c_CubePrefab);

	const Prefab prefab = Prefab::LoadFromFile(path);

	REQUIRE(prefab.IsValid());
	REQUIRE(prefab.GetName() == "TestCube");
	REQUIRE(prefab.GetEntities().size() == 1);
	REQUIRE(prefab.GetSourcePath().filename() == path.filename());
}

TEST_CASE("A prefab with no name falls back to its filename", "[prefab]")
{
	const std::filesystem::path path = WritePrefab("unnamed", R"({
		"version": 1,
		"entities": []
	})");

	const Prefab prefab = Prefab::LoadFromFile(path);

	REQUIRE(prefab.IsValid());
	// The ".fprefab" suffix comes off with the extension.
	REQUIRE(prefab.GetName() == "foundry-test-unnamed");
	REQUIRE(prefab.GetEntities().empty());
}

TEST_CASE("A missing prefab file is invalid rather than a crash", "[prefab]")
{
	const Prefab prefab = Prefab::LoadFromFile(FoundryTest::ScratchDirectory() / "does-not-exist.fprefab.json");

	REQUIRE_FALSE(prefab.IsValid());
	REQUIRE(prefab.GetName().empty());
	REQUIRE(prefab.GetEntities().empty());
}

TEST_CASE("Malformed prefab JSON is invalid rather than a crash", "[prefab]")
{
	const std::filesystem::path path = WritePrefab("malformed", "{ this is not json");

	const Prefab prefab = Prefab::LoadFromFile(path);

	REQUIRE_FALSE(prefab.IsValid());
}

TEST_CASE("A prefab round-trips through SaveToFile", "[prefab]")
{
	const std::filesystem::path source = WritePrefab("roundtrip", c_CubePrefab);
	const Prefab original = Prefab::LoadFromFile(source);
	REQUIRE(original.IsValid());

	const std::filesystem::path destination = FoundryTest::ScratchDirectory() / "foundry-test-roundtrip-out.fprefab.json";
	REQUIRE(original.SaveToFile(destination));

	const Prefab reloaded = Prefab::LoadFromFile(destination);
	REQUIRE(reloaded.IsValid());
	REQUIRE(reloaded.GetName() == original.GetName());
	REQUIRE(reloaded.GetDocument() == original.GetDocument());
}

TEST_CASE("InstantiatePrefab appends the prefab's entities and components", "[prefab]")
{
	Scene scene;
	const Prefab prefab = Prefab::LoadFromFile(WritePrefab("cube", c_CubePrefab));

	const std::vector<Entity> created = scene.InstantiatePrefab(prefab);

	REQUIRE(created.size() == 1);
	REQUIRE(scene.GetEntities().size() == 1);

	const Entity& cube = created.front();
	REQUIRE(cube.IsValid());
	REQUIRE(cube.GetName() == "Cube");
	REQUIRE(cube.HasComponent<TransformComponent>());
	REQUIRE(cube.HasComponent<MeshRendererComponent>());

	const TransformComponent* const transform = cube.TryGetComponent<TransformComponent>();
	REQUIRE(transform->GetPosition() == glm::vec3(1.0f, 2.0f, 3.0f));

	const MeshRendererComponent* const renderer = cube.TryGetComponent<MeshRendererComponent>();
	REQUIRE(renderer->GetMeshAssetPath() == "assets/models/cube.gltf");
}

TEST_CASE("InstantiatePrefab offsets every entity's transform", "[prefab]")
{
	Scene scene;
	const Prefab prefab = Prefab::LoadFromFile(WritePrefab("cube-offset", c_CubePrefab));

	const std::vector<Entity> created = scene.InstantiatePrefab(prefab, glm::vec3(10.0f, 0.0f, -5.0f));

	REQUIRE(created.size() == 1);

	const TransformComponent* const transform = created.front().TryGetComponent<TransformComponent>();
	REQUIRE(transform->GetPosition() == glm::vec3(11.0f, 2.0f, -2.0f));
}

TEST_CASE("Instantiating one prefab twice yields distinct UUIDs", "[prefab]")
{
	Scene scene;
	const Prefab prefab = Prefab::LoadFromFile(WritePrefab("cube-twice", c_CubePrefab));

	const std::vector<Entity> first = scene.InstantiatePrefab(prefab);
	const std::vector<Entity> second = scene.InstantiatePrefab(prefab);

	REQUIRE(scene.GetEntities().size() == 2);
	REQUIRE(scene.GetEntityUUID(first.front().GetHandle()) != scene.GetEntityUUID(second.front().GetHandle()));
}

TEST_CASE("Deserialize keeps a document's UUIDs where a prefab does not", "[prefab]")
{
	// The refactor that gave prefabs fresh UUIDs must not have changed what a
	// scene save/load round-trip means: identity survives a reload.
	const nlohmann::json document = nlohmann::json::parse(R"({
		"version": 1,
		"name": "Identity",
		"entities": [
			{
				"uuid": "11111111-1111-1111-1111-111111111111",
				"name": "Saved",
				"components": [ { "type": "Transform", "properties": { "position": [0.0, 1.0, 0.0] } } ]
			}
		]
	})");

	Scene scene;
	scene.Deserialize(document);

	REQUIRE(scene.GetEntities().size() == 1);
	REQUIRE(scene.GetEntityName(scene.GetEntities().front().handle) == "Saved");
	REQUIRE(scene.GetEntityUUID(scene.GetEntities().front().handle).ToString() == "11111111-1111-1111-1111-111111111111");
}

TEST_CASE("AssetLibrary discovers prefabs recursively", "[assets]")
{
	const std::filesystem::path root = MakeRoot("discovery");
	WriteFile(root / "nested" / "deeper", "foundry-test-deep.fprefab.json", c_CubePrefab);

	AssetLibrary library;
	library.AddSearchPath(root);

	REQUIRE(library.Refresh() == 1);

	const Prefab* const prefab = library.FindPrefab("TestCube");
	REQUIRE(prefab != nullptr);
	REQUIRE(prefab->GetName() == "TestCube");
}

TEST_CASE("AssetLibrary lookup is case-insensitive", "[assets]")
{
	AssetLibrary library;
	library.AddSearchPath(MakeRoot("case"));
	WriteFile(FoundryTest::ScratchDirectory(), "foundry-test-case.fprefab.json", c_CubePrefab);
	library.AddSearchPath(FoundryTest::ScratchDirectory());

	REQUIRE(library.Refresh() >= 1);

	REQUIRE(library.FindPrefab("testcube") != nullptr);
	REQUIRE(library.FindPrefab("TESTCUBE") != nullptr);
	REQUIRE(library.FindPrefab("TestCube") != nullptr);
	REQUIRE(library.FindPrefab("nothing-here") == nullptr);
}

TEST_CASE("An earlier asset root shadows a later one", "[assets]")
{
	const std::filesystem::path first = MakeRoot("shadow-first");
	const std::filesystem::path second = MakeRoot("shadow-second");

	WriteFile(first, "foundry-test-shadow-a.fprefab.json", PrefabWithEntityName("FromFirst"));
	WriteFile(second, "foundry-test-shadow-b.fprefab.json", PrefabWithEntityName("FromSecond"));

	AssetLibrary library;
	library.AddSearchPath(first);
	library.AddSearchPath(second);
	REQUIRE(library.Refresh() == 1); // Both claim the name "Shared".

	const Prefab* const prefab = library.FindPrefab("shared");
	REQUIRE(prefab != nullptr);
	REQUIRE(prefab->GetSourcePath().parent_path().filename() == first.filename());
}

TEST_CASE("AssetLibrary loads on demand without a refresh", "[assets]")
{
	const std::filesystem::path root = MakeRoot("ondemand");
	// LoadPrefab's fallback convention is <name>.fprefab.json, so the file has
	// to carry the prefab's own name. Refresh is what covers arbitrary filenames.
	WriteFile(root, "TestCube.fprefab.json", c_CubePrefab);

	AssetLibrary library;
	library.AddSearchPath(root);
	// Deliberately no Refresh: LoadPrefab has to find <name>.fprefab.json itself.

	const Prefab* const prefab = library.LoadPrefab("TestCube");
	REQUIRE(prefab != nullptr);
	REQUIRE(prefab->GetName() == "TestCube");

	// And it is cached, so a second lookup is a hit rather than a re-read.
	REQUIRE(library.FindPrefab("TestCube") == prefab);
}

TEST_CASE("AssetLibrary lists prefabs in name order", "[assets]")
{
	const std::filesystem::path root = MakeRoot("listing");
	WriteFile(root, "foundry-test-list-z.fprefab.json", R"({ "version": 1, "name": "Zebra", "entities": [] })");
	WriteFile(root, "foundry-test-list-a.fprefab.json", R"({ "version": 1, "name": "Apple", "entities": [] })");
	WriteFile(root, "foundry-test-list-m.fprefab.json", R"({ "version": 1, "name": "Mango", "entities": [] })");

	AssetLibrary library;
	library.AddSearchPath(root);
	REQUIRE(library.Refresh() == 3);

	const std::vector<Prefab> prefabs = library.ListPrefabs();
	REQUIRE(prefabs.size() == 3);
	REQUIRE(prefabs[0].GetName() == "Apple");
	REQUIRE(prefabs[1].GetName() == "Mango");
	REQUIRE(prefabs[2].GetName() == "Zebra");
}

TEST_CASE("A library with no search paths finds nothing", "[assets]")
{
	AssetLibrary library;

	REQUIRE(library.Refresh() == 0);
	REQUIRE(library.FindPrefab("TestCube") == nullptr);
	REQUIRE(library.LoadPrefab("TestCube") == nullptr);
	REQUIRE(library.ListPrefabs().empty());
}

TEST_CASE("The engine ships a prefab the library discovers and can place", "[prefab][assets]")
{
	// End to end over the real asset tree rather than a scratch file: the
	// convention, the discovery filter, the document shape and instantiation
	// are all exercised against what actually ships.
	//
	// The project directory is set the way OpenProject sets it, because that is
	// what decides whether an asset path inside a prefab resolves.
	const std::filesystem::path sourceDir = FOUNDRY_TEST_SOURCE_DIR;
	const std::filesystem::path projectDirectory = sourceDir / "projects" / "test";
	Foundry::FileSystem::SetProjectPath(projectDirectory);

	// Absolute, so FileSystem::Resolve passes it through and discovery does not
	// depend on which project directory is current.
	AssetLibrary library;
	library.AddSearchPath(sourceDir / "assets");

	REQUIRE(library.Refresh() >= 1);

	const Prefab* const prefab = library.FindPrefab("Cube");
	REQUIRE(prefab != nullptr);
	REQUIRE(prefab->GetSourcePath().filename() == "cube.fprefab.json");

	// The name convention holds on the shipped file too.
	REQUIRE(Prefab::NameFromPath(prefab->GetSourcePath()) == "cube");

	Scene scene;
	const std::vector<Entity> created = scene.InstantiatePrefab(*prefab);

	REQUIRE(created.size() == 1);
	REQUIRE(created.front().IsValid());
	REQUIRE(created.front().GetName() == "Cube");
	REQUIRE(created.front().HasComponent<TransformComponent>());

	const MeshRendererComponent* const renderer = created.front().TryGetComponent<MeshRendererComponent>();
	REQUIRE(renderer != nullptr);

	// The invariant that matters: a prefab's mesh path resolves from the project
	// that ships with the engine, exactly as a scene's does. A prefab is a
	// scene fragment, so it inherits the scene's path rule -- project-relative,
	// not relative to the prefab file.
	const std::filesystem::path meshPath = Foundry::FileSystem::Resolve(renderer->GetMeshAssetPath());
	REQUIRE(std::filesystem::exists(meshPath));
}