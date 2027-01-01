#include <catch2/catch_test_macros.hpp>

#include <Foundry/Scene/CameraComponent.h>
#include <Foundry/Scene/Entity.h>
#include <Foundry/Scene/Scene.h>
#include <Foundry/Scene/TransformComponent.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

TEST_CASE("Camera projection matrix", "[camera]")
{
	Foundry::Scene scene;
	Foundry::Entity entity = scene.CreateEntity();
	Foundry::CameraComponent& camera = entity.AddComponent<Foundry::CameraComponent>();

	camera.SetFOV(90.0f);
	camera.SetAspectRatio(1.0f);
	camera.SetNearClip(1.0f);
	camera.SetFarClip(100.0f);

	const glm::mat4 projection = camera.GetProjectionMatrix();

	// tan(45 deg) == 1, so with aspect 1 the scale terms collapse to 1.
	REQUIRE(glm::epsilonEqual(projection[0][0], 1.0f, 0.0001f));
	REQUIRE(glm::epsilonEqual(projection[1][1], 1.0f, 0.0001f));
	REQUIRE(glm::epsilonEqual(projection[2][2], -101.0f / 99.0f, 0.0001f));
	REQUIRE(glm::epsilonEqual(projection[2][3], -1.0f, 0.0001f));
}

TEST_CASE("Camera view matrix from transform", "[camera]")
{
	Foundry::Scene scene;
	Foundry::Entity entity = scene.CreateEntity();
	Foundry::CameraComponent& camera = entity.AddComponent<Foundry::CameraComponent>();

	SECTION("identity without a transform")
	{
		const glm::mat4 view = camera.GetViewMatrix();
		for (uint32_t column = 0; column < 4; ++column)
			for (uint32_t row = 0; row < 4; ++row)
				REQUIRE(view[column][row] == (column == row ? 1.0f : 0.0f));
	}

	SECTION("inverse of the world transform")
	{
		entity.AddComponent<Foundry::TransformComponent>().SetPosition({1.0f, 2.0f, 3.0f});
		const glm::mat4 view = camera.GetViewMatrix();
		REQUIRE(glm::epsilonEqual(view[3][0], -1.0f, 0.0001f));
		REQUIRE(glm::epsilonEqual(view[3][1], -2.0f, 0.0001f));
		REQUIRE(glm::epsilonEqual(view[3][2], -3.0f, 0.0001f));
	}
}

TEST_CASE("Camera serialization round trip", "[camera]")
{
	Foundry::Scene scene;
	Foundry::Entity entity = scene.CreateEntity();
	Foundry::CameraComponent& camera = entity.AddComponent<Foundry::CameraComponent>();

	camera.SetFOV(60.0f);
	camera.SetAspectRatio(2.0f);
	camera.SetNearClip(0.5f);
	camera.SetFarClip(500.0f);
	REQUIRE(camera.GetType() == "Camera");

	const nlohmann::json json = camera.Serialize();
	REQUIRE(json["fov"] == 60.0);
	REQUIRE(json["aspectRatio"] == 2.0);
	REQUIRE(json["nearClip"] == 0.5);
	REQUIRE(json["farClip"] == 500.0);

	Foundry::Entity other = scene.CreateEntity();
	Foundry::CameraComponent& restored = other.AddComponent<Foundry::CameraComponent>();
	restored.Deserialize(json);

	REQUIRE(restored.GetFOV() == 60.0f);
	REQUIRE(restored.GetAspectRatio() == 2.0f);
	REQUIRE(restored.GetNearClip() == 0.5f);
	REQUIRE(restored.GetFarClip() == 500.0f);
}