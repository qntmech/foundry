#pragma once

#include <Foundry/Renderer/Mesh.h>
#include <Foundry/Renderer/Texture.h>

#include <glm/glm.hpp>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Foundry
{
	// Material parameters extracted from a glTF PBR metallic-roughness
	// material. Textures are loaded eagerly; scripts and the renderer consume
	// them through MeshRendererComponent.
	struct glTFMaterial
	{
		std::string Name;
		glm::vec4 AlbedoFactor{1.0f, 1.0f, 1.0f, 1.0f};
		float MetallicFactor = 0.0f;
		float RoughnessFactor = 0.5f;
		std::unique_ptr<Texture> AlbedoTexture;
		std::unique_ptr<Texture> NormalTexture;
		std::unique_ptr<Texture> MetallicRoughnessTexture;
	};

	// A loaded glTF model: one Mesh per triangle primitive plus the materials
	// they reference. MeshMaterialIndices[i] is the material index of
	// Meshes[i], or -1 when the primitive has no material.
	struct glTFModel
	{
		std::vector<std::unique_ptr<Mesh>> Meshes;
		std::vector<std::unique_ptr<glTFMaterial>> Materials;
		std::vector<int> MeshMaterialIndices;
	};

	// Loads .gltf/.glb files into engine meshes and textures. Node hierarchy
	// transforms are not applied yet; every mesh primitive is loaded as-is.
	class ModelLoader
	{
	public:
		static std::unique_ptr<glTFModel>
		Load(nvrhi::IDevice* device, const std::string& debugName, const std::filesystem::path& path);
	};
} // namespace Foundry