#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <Foundry/Core/Timestep.h>
#include <Foundry/Physics/PhysicsWorld.h>
#include <Foundry/Scene/Entity.h>
#include <Foundry/Scene/RigidBodyComponent.h>
#include <Foundry/Scene/Scene.h>
#include <Foundry/Scene/TransformComponent.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/MotionType.h>

#include <glm/glm.hpp>

#include <filesystem>

#include "TestPaths.h"

using Foundry::Entity;
using Foundry::RigidBodyComponent;
using Foundry::Scene;
using Foundry::Timestep;
using Foundry::TransformComponent;

namespace
{
	void VerifyRigidBodyRoundTrip(Scene& scene, const std::filesystem::path& directory)
	{
		const std::filesystem::path path = directory / "foundry-test-physics.json";
		REQUIRE(scene.SaveToFile(path));

		Scene loaded;
		REQUIRE(loaded.LoadFromFile(path));

		bool found = false;
		for (entt::entity handle : loaded.GetRegistry().view<RigidBodyComponent>())
		{
			found = true;
			auto& loadedBody = loaded.GetRegistry().get<RigidBodyComponent>(handle);
			REQUIRE(loadedBody.GetShapeType() == RigidBodyComponent::ShapeType::Capsule);
			REQUIRE(loadedBody.GetMotionType() == JPH::EMotionType::Kinematic);
			REQUIRE(loadedBody.GetLayer() == 0);
			REQUIRE(loadedBody.HasMassOverride());
			REQUIRE(loadedBody.GetBodyID().IsInvalid() == false);
		}
		REQUIRE(found);

		std::filesystem::remove(path);
	}
}

TEST_CASE("Dynamic body falls under gravity and syncs to its transform", "[physics]")
{
	Scene scene;

	Entity entity = scene.CreateEntity("FallingBox");
	auto& transform = entity.AddComponent<TransformComponent>();
	transform.SetPosition(glm::vec3(0.0f, 10.0f, 0.0f));
	auto& body = entity.AddComponent<RigidBodyComponent>(RigidBodyComponent::ShapeType::Box, 0.5f, 0.5f, 0.5f);

	REQUIRE(body.GetBodyID().IsInvalid() == false);
	REQUIRE(scene.GetPhysicsWorld().GetNumBodies() == 1);

	const Timestep timestep{1.0f / 60.0f};
	for (int i = 0; i < 60; ++i)
		scene.Update(timestep);

	const glm::vec3 position = transform.GetPosition();
	REQUIRE(position.y < 9.0f); // It fell.
	REQUIRE(position.y > -1000.0f);
	REQUIRE(glm::epsilonEqual(position.y, body.GetPosition().y, 0.001f)); // Synced from the body.
}

TEST_CASE("Static and kinematic bodies ignore gravity", "[physics]")
{
	Scene scene;

	Entity ground = scene.CreateEntity("Ground");
	ground.AddComponent<TransformComponent>();
	auto& groundBody = ground.AddComponent<RigidBodyComponent>(RigidBodyComponent::ShapeType::Box, 5.0f, 0.5f, 5.0f);
	groundBody.SetMotionType(JPH::EMotionType::Static);

	Entity platform = scene.CreateEntity("Platform");
	platform.AddComponent<TransformComponent>();
	auto& platformBody = platform.AddComponent<RigidBodyComponent>(RigidBodyComponent::ShapeType::Box, 1.0f, 0.5f, 1.0f);
	platformBody.SetMotionType(JPH::EMotionType::Kinematic);

	const Timestep timestep{1.0f / 60.0f};
	for (int i = 0; i < 30; ++i)
		scene.Update(timestep);

	REQUIRE(ground.TryGetComponent<TransformComponent>()->GetPosition().y == Catch::Approx(0.0f));
	REQUIRE(platform.TryGetComponent<TransformComponent>()->GetPosition().y == Catch::Approx(0.0f));
	REQUIRE(scene.GetPhysicsWorld().GetNumBodies() == 2);
}

TEST_CASE("Dynamic body lands on a static ground", "[physics]")
{
	Scene scene;

	Entity ground = scene.CreateEntity("Ground");
	ground.AddComponent<TransformComponent>();
	auto& groundBody = ground.AddComponent<RigidBodyComponent>(RigidBodyComponent::ShapeType::Box, 5.0f, 0.5f, 5.0f);
	groundBody.SetMotionType(JPH::EMotionType::Static);

	Entity box = scene.CreateEntity("Box");
	auto& boxTransform = box.AddComponent<TransformComponent>();
	boxTransform.SetPosition(glm::vec3(0.0f, 5.0f, 0.0f));
	auto& boxBody = box.AddComponent<RigidBodyComponent>(RigidBodyComponent::ShapeType::Box, 0.5f, 0.5f, 0.5f);

	REQUIRE(boxBody.GetMotionType() == JPH::EMotionType::Dynamic);

	const Timestep timestep{1.0f / 60.0f};
	for (int i = 0; i < 180; ++i)
	{
		scene.Update(timestep);
	}

	const float y = boxTransform.GetPosition().y;
	REQUIRE(y > 0.9f); // Ground top (0.5) + box half height (0.5).
	REQUIRE(y < 1.1f);
}

TEST_CASE("Destroying an entity destroys its body", "[physics]")
{
	Scene scene;

	Entity entity = scene.CreateEntity("Ephemeral");
	entity.AddComponent<TransformComponent>();
	entity.AddComponent<RigidBodyComponent>();
	REQUIRE(scene.GetPhysicsWorld().GetNumBodies() == 1);

	scene.DestroyEntity(entity);
	REQUIRE(scene.GetPhysicsWorld().GetNumBodies() == 0);
}

TEST_CASE("Rigid bodies serialize and deserialize", "[physics]")
{
	Scene scene;

	Entity entity = scene.CreateEntity("Body");
	entity.AddComponent<TransformComponent>();
	auto& body = entity.AddComponent<RigidBodyComponent>(RigidBodyComponent::ShapeType::Capsule, 0.5f, 0.25f);
	body.SetMotionType(JPH::EMotionType::Kinematic);
	body.SetLayer(0);
	body.SetMass(2.5f);

	VerifyRigidBodyRoundTrip(scene, FoundryTest::ScratchDirectory());
}