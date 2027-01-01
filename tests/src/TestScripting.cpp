#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <Foundry/Core/Timestep.h>
#include <Foundry/Scene/Entity.h>
#include <Foundry/Scene/RigidBodyComponent.h>
#include <Foundry/Scene/Scene.h>
#include <Foundry/Scene/TransformComponent.h>
#include <Foundry/Scripting/ScriptBindings.h>
#include <Foundry/Scripting/ScriptComponent.h>

#include <glm/glm.hpp>

#include <filesystem>
#include <fstream>
#include <string>

#include "TestPaths.h"

using Foundry::Entity;
using Foundry::RigidBodyComponent;
using Foundry::Scene;
using Foundry::ScriptComponent;
using Foundry::Timestep;
using Foundry::TransformComponent;

namespace
{
	std::filesystem::path WriteScript(const std::string& name, const std::string& source)
	{
		std::filesystem::path path = FoundryTest::ScratchDirectory() / ("foundry-test-" + name + ".lua");
		std::ofstream file(path);
		file << source;
		file.close();
		return path;
	}

	sol::table Globals(Scene& scene)
	{
		return scene.GetScriptBindings().GetState()->globals();
	}
}

TEST_CASE("OnCreate runs when the component is added", "[scripting]")
{
	const std::filesystem::path script = WriteScript("create", R"lua(
		function OnCreate(entity)
			_G.createdName = entity:GetName()
			local child = CreateEntity("Child")
			_G.childName = child:GetName()
		end
	)lua");

	Scene scene;
	Entity entity = scene.CreateEntity("Spawner");
	entity.AddComponent<TransformComponent>();
	entity.AddComponent<ScriptComponent>(script.string());

	REQUIRE(entity.HasComponent<ScriptComponent>());

	const sol::table globals = Globals(scene);
	REQUIRE(globals["createdName"].get<std::string>() == "Spawner");
	REQUIRE(globals["childName"].get<std::string>() == "Child");
}

TEST_CASE("OnUpdate runs every frame", "[scripting]")
{
	const std::filesystem::path script = WriteScript("update", R"lua(
		local updates = 0
		function OnUpdate(dt, entity)
			updates = updates + 1
			_G.totalUpdates = updates
			_G.lastDt = dt
		end
	)lua");

	Scene scene;
	Entity entity = scene.CreateEntity("Counter");
	entity.AddComponent<TransformComponent>();
	entity.AddComponent<ScriptComponent>(script.string());

	const Timestep timestep{0.016f};
	for (int i = 0; i < 5; ++i)
		scene.Update(timestep);

	const sol::table globals = Globals(scene);
	REQUIRE(globals["totalUpdates"].get<int>() == 5);
	REQUIRE(globals["lastDt"].get<double>() == Catch::Approx(0.016));
}

TEST_CASE("OnDestroy runs when the entity is destroyed", "[scripting]")
{
	const std::filesystem::path script = WriteScript("destroy", R"lua(
		function OnDestroy(entity)
			_G.destroyedName = entity:GetName()
		end
	)lua");

	Scene scene;
	Entity entity = scene.CreateEntity("Doomed");
	entity.AddComponent<TransformComponent>();
	entity.AddComponent<ScriptComponent>(script.string());

	scene.DestroyEntity(entity);

	const sol::table globals = Globals(scene);
	REQUIRE(globals["destroyedName"].get<std::string>() == "Doomed");
}

TEST_CASE("Scripts move entities through the Entity API", "[scripting]")
{
	const std::filesystem::path script = WriteScript("move", R"lua(
		function OnCreate(entity)
			entity:SetPosition(1, 2, 3)
			entity:SetScale(2, 2, 2)
			entity:SetRotation(0, 0, 0, 1)
		end
	)lua");

	Scene scene;
	Entity entity = scene.CreateEntity("Mover");
	auto& transform = entity.AddComponent<TransformComponent>();
	entity.AddComponent<ScriptComponent>(script.string());

	REQUIRE(transform.GetPosition() == glm::vec3(1.0f, 2.0f, 3.0f));
	REQUIRE(transform.GetScale() == glm::vec3(2.0f, 2.0f, 2.0f));
	REQUIRE(transform.GetRotation() == glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
}

TEST_CASE("Scripts control rigid bodies", "[scripting]")
{
	const std::filesystem::path script = WriteScript("rigidbody", R"lua(
		function OnCreate(entity)
			entity:SetPosition(0, 10, 0)
			entity:AddRigidBody("Box", 0.5, 0.5, 0.5)
		end
	)lua");

	Scene scene;
	Entity entity = scene.CreateEntity("RigidBox");
	auto& transform = entity.AddComponent<TransformComponent>();
	entity.AddComponent<ScriptComponent>(script.string());

	REQUIRE(entity.HasComponent<RigidBodyComponent>());

	const Timestep timestep{1.0f / 60.0f};
	for (int i = 0; i < 60; ++i)
		scene.Update(timestep);

	REQUIRE(transform.GetPosition().y < 9.0f); // The box fell under gravity.
}

TEST_CASE("Broken scripts do not crash the scene", "[scripting]")
{
	const std::filesystem::path script = WriteScript("broken", "function OnCreate( this is broken");

	Scene scene;
	Entity entity = scene.CreateEntity("Broken");
	entity.AddComponent<TransformComponent>();
	entity.AddComponent<ScriptComponent>(script.string());

	const Timestep timestep{0.016f};
	scene.Update(timestep); // Must not throw or crash.

	REQUIRE(entity.IsValid());
}