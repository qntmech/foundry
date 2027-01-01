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

TEST_CASE("Input bindings resolve key names and raw numbers", "[scripting][input]")
{
	Scene scene;
	Entity entity = scene.CreateEntity("InputProbe");
	entity.AddComponent<TransformComponent>();

	// Input::Update(nullptr) is the established no-window idiom, so every key
	// reads false here. What this asserts is that the bindings exist, accept
	// both a name and a raw GLFW number, and resolve an unrecognised name to
	// "no such key" instead of throwing. Key STATE needs a real window and is
	// covered by the [input] cases in TestPlatform.cpp.
	const std::filesystem::path script = WriteScript("input-probe", R"(
		_G.downByName = IsKeyDown("left")
		_G.pressedByName = IsKeyPressed("SPACE")
		_G.releasedByName = IsKeyReleased("a")
		_G.downByNumber = IsKeyDown(352)
		_G.unknownName = IsKeyDown("not-a-key")
		_G.returnsBoolean = type(IsKeyDown("left")) == "boolean"
	)");
	entity.AddComponent<ScriptComponent>(script.string());

	const Timestep timestep{0.016f};
	scene.Update(timestep);

	const sol::table globals = Globals(scene);

	REQUIRE(globals["downByName"].get<bool>() == false);
	REQUIRE(globals["pressedByName"].get<bool>() == false);
	REQUIRE(globals["releasedByName"].get<bool>() == false);
	REQUIRE(globals["downByNumber"].get<bool>() == false);
	REQUIRE(globals["unknownName"].get<bool>() == false);
	REQUIRE(globals["returnsBoolean"].get<bool>() == true);
}

TEST_CASE("The Tetris sample plays through ScriptComponent", "[scripting][tetris]")
{
	Scene scene;

	// Absolute path: FileSystem::Resolve passes absolute paths through, so the
	// game runs whatever project directory the test happens to leave set.
	const std::filesystem::path gameScript =
	    std::filesystem::path(FOUNDRY_TEST_SOURCE_DIR) / "projects" / "test" / "scripts" / "tetris.lua";
	REQUIRE(std::filesystem::exists(gameScript));

	Entity entity = scene.CreateEntity("TetrisTest");
	entity.AddComponent<TransformComponent>();
	entity.AddComponent<ScriptComponent>(gameScript.string());

	// A coarse timestep on purpose. Gravity is measured in simulated seconds,
	// and the 0.75 s drop interval takes three 0.25 s frames rather than
	// forty-five 1/60 s ones, so this exercises dozens of pieces -- locking,
	// clearing and scoring -- instead of a fraction of the first one.
	const Timestep timestep{0.25f};
	for (int frame = 0; frame < 1200; ++frame)
	{
		scene.Update(timestep);
	}

	const sol::table globals = Globals(scene);

	const sol::table state = globals["Tetris"];
	REQUIRE(state.valid());

	const sol::function cellCount = globals["TetrisCellCount"];
	REQUIRE(cellCount.valid());

	const int pieces = state["pieces"].get<int>();
	const int cells = cellCount().get<int>();

	// Autoplay is on and no key is ever pressed, so the heuristic has to place
	// pieces and settle them into the well.
	REQUIRE(pieces > 1);
	REQUIRE(cells > 0);

	// OnDestroy runs from the component destructor, so destroy explicitly rather
	// than waiting for the scene to tear down. The name it reports has to be the
	// entity's real one: Scene used to destroy its entity list before the
	// registry, which left every OnDestroy reporting an empty name.
	scene.DestroyEntity(entity);
	REQUIRE(state["destroyedName"].get<std::string>() == "TetrisTest");
}