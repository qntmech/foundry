#include <catch2/catch_test_macros.hpp>

#include <Foundry/Scene/CameraComponent.h>
#include <Foundry/Scene/Component.h>
#include <Foundry/Scene/Entity.h>
#include <Foundry/Scene/MeshRendererComponent.h>
#include <Foundry/Scene/Scene.h>
#include <Foundry/Scene/TransformComponent.h>

#include <glm/glm.hpp>

#include <filesystem>

#include "TestPaths.h"

namespace
{

	// A minimal component used to exercise registration, serialization and the
	// update dispatch without pulling in the rest of the engine.
	struct TestCounterComponent : Foundry::Component
	{
		using Component::Component;

		int Count = 0;

		std::string GetType() const override { return "TestCounter"; }

		nlohmann::json Serialize() const override
		{
			nlohmann::json json;
			json["count"] = Count;
			return json;
		}

		void Deserialize(const nlohmann::json& json) override { Count = json.value("count", 0); }

		void OnUpdate(const Foundry::Timestep&) override { ++Count; }
	};

} // namespace

TEST_CASE("Scene entities get unique UUIDs and names", "[scene]")
{
	Foundry::Scene scene;
	const Foundry::Entity first = scene.CreateEntity("first");
	const Foundry::Entity second = scene.CreateEntity();

	REQUIRE(first.IsValid());
	REQUIRE(second.IsValid());
	REQUIRE(first != second);
	REQUIRE(first.GetUUID() != second.GetUUID());
	REQUIRE(first.GetName() == "first");
	REQUIRE(second.GetName().empty());

	first.SetName("renamed");
	REQUIRE(first.GetName() == "renamed");
	REQUIRE(scene.GetEntityByUUID(first.GetUUID()).GetHandle() == first.GetHandle());
}

TEST_CASE("Destroying an entity removes it from the scene", "[scene]")
{
	Foundry::Scene scene;
	const Foundry::Entity entity = scene.CreateEntity("doomed");
	const Foundry::UUID uuid = entity.GetUUID();
	REQUIRE(entity.IsValid());

	scene.DestroyEntity(entity);

	REQUIRE_FALSE(entity.IsValid());
	REQUIRE_FALSE(scene.GetEntityByUUID(uuid).IsValid());
}

TEST_CASE("TransformComponent stores state and builds its local matrix", "[scene]")
{
	Foundry::Scene scene;
	const Foundry::Entity entity = scene.CreateEntity();
	Foundry::TransformComponent& transform = entity.AddComponent<Foundry::TransformComponent>();

	REQUIRE(entity.HasComponent<Foundry::TransformComponent>());
	REQUIRE(entity.TryGetComponent<Foundry::TransformComponent>() != nullptr);

	transform.SetPosition({1.0f, 2.0f, 3.0f});
	transform.SetScale({2.0f, 2.0f, 2.0f});

	REQUIRE(glm::all(glm::epsilonEqual(transform.GetPosition(), glm::vec3(1.0f, 2.0f, 3.0f), 0.0001f)));

	const glm::mat4 matrix = transform.GetLocalMatrix();
	REQUIRE(glm::all(glm::epsilonEqual(matrix[3], glm::vec4(1.0f, 2.0f, 3.0f, 1.0f), 0.0001f)));

	entity.RemoveComponent<Foundry::TransformComponent>();
	REQUIRE_FALSE(entity.HasComponent<Foundry::TransformComponent>());
}

TEST_CASE("Scene serialization round-trips entities and components", "[scene]")
{
	Foundry::Scene source;
	source.RegisterComponentType<Foundry::TransformComponent>("Transform");
	source.RegisterComponentType<TestCounterComponent>("TestCounter");

	const Foundry::Entity entity = source.CreateEntity("player");
	Foundry::TransformComponent& transform = entity.AddComponent<Foundry::TransformComponent>();
	transform.SetPosition({4.0f, 5.0f, 6.0f});
	transform.SetScale({2.0f, 2.0f, 2.0f});

	TestCounterComponent& counter = entity.AddComponent<TestCounterComponent>();
	counter.Count = 7;

	const nlohmann::json json = source.Serialize();

	Foundry::Scene target;
	target.RegisterComponentType<Foundry::TransformComponent>("Transform");
	target.RegisterComponentType<TestCounterComponent>("TestCounter");
	target.Deserialize(json);

	REQUIRE(target.GetRegistry().size() == 1);

	const Foundry::Entity restored = target.GetEntityByUUID(entity.GetUUID());
	REQUIRE(restored.IsValid());
	REQUIRE(restored.GetName() == "player");

	const Foundry::TransformComponent* restoredPointer = restored.TryGetComponent<Foundry::TransformComponent>();
	REQUIRE(restoredPointer != nullptr);
	REQUIRE(glm::all(glm::epsilonEqual(restoredPointer->GetPosition(), glm::vec3(4.0f, 5.0f, 6.0f), 0.0001f)));
	REQUIRE(glm::all(glm::epsilonEqual(restoredPointer->GetScale(), glm::vec3(2.0f, 2.0f, 2.0f), 0.0001f)));

	const TestCounterComponent* restoredCounter = restored.TryGetComponent<TestCounterComponent>();
	REQUIRE(restoredCounter != nullptr);
	REQUIRE(restoredCounter->Count == 7);
}

TEST_CASE("Scene saves to and loads from disk", "[scene]")
{
	const std::filesystem::path path = FoundryTest::ScratchDirectory() / "foundry-test-scene.json";
	Foundry::UUID entityUuid = Foundry::UUID::CreateRandom();

	{
		Foundry::Scene scene;
		scene.RegisterComponentType<Foundry::TransformComponent>("Transform");
		scene.SetName("SavedScene");

		const Foundry::Entity entity = scene.CreateEntity("box");
		Foundry::TransformComponent& transform = entity.AddComponent<Foundry::TransformComponent>();
		transform.SetPosition({7.0f, 8.0f, 9.0f});
		entityUuid = entity.GetUUID();

		REQUIRE(scene.SaveToFile(path));
	}

	Foundry::Scene target;
	target.RegisterComponentType<Foundry::TransformComponent>("Transform");
	REQUIRE(target.LoadFromFile(path));
	REQUIRE(target.GetName() == "SavedScene");
	REQUIRE(target.GetRegistry().size() == 1);

	const Foundry::Entity entity = target.GetEntityByUUID(entityUuid);
	REQUIRE(entity.IsValid());

	Foundry::TransformComponent* transform = entity.TryGetComponent<Foundry::TransformComponent>();
	REQUIRE(transform != nullptr);
	REQUIRE(glm::all(glm::epsilonEqual(transform->GetPosition(), glm::vec3(7.0f, 8.0f, 9.0f), 0.0001f)));

	std::filesystem::remove(path);
}

TEST_CASE("Unknown component types in saved scenes are skipped", "[scene]")
{
	nlohmann::json entityJson;
	entityJson["uuid"] = Foundry::UUID::CreateRandom().ToString();
	entityJson["name"] = "partial";
	nlohmann::json componentJson;
	componentJson["type"] = "Unknown";
	componentJson["properties"] = nlohmann::json::object();
	nlohmann::json components = nlohmann::json::array();
	components.push_back(componentJson);
	entityJson["components"] = components;

	nlohmann::json json;
	json["name"] = "scene";
	json["entities"] = nlohmann::json::array();
	json["entities"].push_back(entityJson);

	Foundry::Scene scene;
	scene.RegisterComponentType<Foundry::TransformComponent>("Transform");
	scene.Deserialize(json);

	REQUIRE(scene.GetRegistry().size() == 1);
	REQUIRE(scene.GetEntityByUUID(Foundry::UUID(entityJson["uuid"].get<std::string>())).IsValid());
}

TEST_CASE("Scene update calls OnUpdate on every registered component", "[scene]")
{
	Foundry::Scene scene;
	scene.RegisterComponentType<TestCounterComponent>("TestCounter");

	Foundry::Entity entity = scene.CreateEntity();
	TestCounterComponent& counter = entity.AddComponent<TestCounterComponent>();

	scene.Update({0.016f});
	scene.Update({0.016f});

	REQUIRE(counter.Count == 2);

	scene.DestroyEntity(entity);
	scene.Update({0.016f}); // Must not crash or touch the destroyed component.
	REQUIRE(scene.GetRegistry().alive() == 0);
}

TEST_CASE("Built-in component types round-trip through scene serialization", "[scene]")
{
	Foundry::Scene scene;
	const Foundry::Entity entity = scene.CreateEntity("box");

	Foundry::MeshRendererComponent& renderer = entity.AddComponent<Foundry::MeshRendererComponent>();
	renderer.SetMeshAssetPath("assets/models/cube.glb");
	renderer.SetMetallicFactor(0.75f);
	renderer.SetRoughnessFactor(0.25f);
	renderer.SetAlbedoFactor({0.9f, 0.1f, 0.2f, 1.0f});

	// The camera exercises a second built-in type on the same entity.
	entity.AddComponent<Foundry::CameraComponent>();

	const nlohmann::json json = scene.Serialize();

	Foundry::Scene restored;
	restored.Deserialize(json);

	const Foundry::Entity box = restored.GetEntityByUUID(entity.GetUUID());
	REQUIRE(box.IsValid());
	REQUIRE(box.GetName() == "box");

	const Foundry::MeshRendererComponent* restoredRenderer = box.TryGetComponent<Foundry::MeshRendererComponent>();
	REQUIRE(restoredRenderer != nullptr);
	REQUIRE(restoredRenderer->GetMeshAssetPath() == "assets/models/cube.glb");
	REQUIRE(glm::epsilonEqual(restoredRenderer->GetMetallicFactor(), 0.75f, 0.0001f));
	REQUIRE(glm::epsilonEqual(restoredRenderer->GetRoughnessFactor(), 0.25f, 0.0001f));
	REQUIRE(glm::all(glm::epsilonEqual(restoredRenderer->GetAlbedoFactor(), glm::vec4(0.9f, 0.1f, 0.2f, 1.0f), 0.0001f)));

	REQUIRE(box.TryGetComponent<Foundry::CameraComponent>() != nullptr);
}