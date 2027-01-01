#define VK_ENABLE_BETA_EXTENSIONS

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <Foundry/Core/FileSystem.h>
#include <Foundry/Platform/Window.h>
#include <Foundry/Renderer/Device.h>
#include <Foundry/Renderer/Mesh.h>
#include <Foundry/Renderer/ModelLoader.h>

#include <glm/glm.hpp>

#include <nvrhi/nvrhi.h>

#include <cmath>
#include <filesystem>
#include <memory>

using Foundry::glTFMaterial;
using Foundry::glTFModel;
using Foundry::ModelLoader;

namespace
{
	nvrhi::IDevice* CreateTestDevice()
	{
		static std::unique_ptr<Foundry::Window> window = []
		{
			Foundry::WindowSpecification specification;
			specification.m_Headless = true;
			return std::make_unique<Foundry::Window>(specification);
		}();
		static std::unique_ptr<Foundry::Device> device = std::make_unique<Foundry::Device>(*window);
		return device->GetDevice();
	}
}

TEST_CASE("cube.gltf loads a 36-index cube mesh with a material", "[model]")
{
	Foundry::FileSystem::SetProjectPath(FOUNDRY_TEST_SOURCE_DIR);

	nvrhi::IDevice* device = CreateTestDevice();
	REQUIRE(device != nullptr);

	const std::filesystem::path modelPath = Foundry::FileSystem::Resolve("assets/models/cube.gltf");
	std::unique_ptr<glTFModel> model = ModelLoader::Load(device, "TestCube", modelPath);
	REQUIRE(model != nullptr);

	SECTION("Geometry")
	{
		REQUIRE(model->Meshes.size() == 1);
		REQUIRE(model->MeshMaterialIndices.size() == 1);

		Foundry::Mesh& mesh = *model->Meshes[0];
		REQUIRE(mesh.GetVertexCount() == 24);
		REQUIRE(mesh.GetIndexCount() == 36);
		REQUIRE(mesh.GetVertexBuffer() != nullptr);
		REQUIRE(mesh.GetIndexBuffer() != nullptr);

		SUCCEED("Cube mesh imported with 24 vertices and 36 indices");
	}

	SECTION("Material")
	{
		REQUIRE(model->Materials.size() == 1);
		REQUIRE(model->MeshMaterialIndices[0] == 0);

		const glTFMaterial& material = *model->Materials[0];
		REQUIRE(material.Name == "CubeMaterial");
		REQUIRE(material.MetallicFactor == Catch::Approx(0.0f));
		REQUIRE(material.RoughnessFactor == Catch::Approx(0.7f));
		REQUIRE(material.AlbedoTexture != nullptr);
	}
}

TEST_CASE("Missing files fail cleanly", "[model]")
{
	Foundry::FileSystem::SetProjectPath(FOUNDRY_TEST_SOURCE_DIR);

	nvrhi::IDevice* device = CreateTestDevice();
	std::unique_ptr<glTFModel> model = ModelLoader::Load(device, "Missing", "assets/models/nope.gltf");
	REQUIRE(model == nullptr);
}