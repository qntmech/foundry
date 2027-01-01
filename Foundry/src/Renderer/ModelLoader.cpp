// Defines the single cgltf implementation TU for the whole engine (see the
// cgltf block in cmake/FoundryDependencies.cmake).
#define CGLTF_IMPLEMENTATION

#include <cgltf.h>

#include <Foundry/Core/FileSystem.h>
#include <Foundry/Core/Log.h>
#include <Foundry/Renderer/ModelLoader.h>

#include <glm/glm.hpp>

namespace Foundry
{
	std::unique_ptr<glTFModel>
	ModelLoader::Load(nvrhi::IDevice* device, const std::string& debugName, const std::filesystem::path& path)
	{
		const std::filesystem::path resolved = FileSystem::Resolve(path);
		const std::string resolvedString = resolved.string();

		cgltf_options options = {};
		cgltf_data* data = nullptr;
		if (cgltf_parse_file(&options, resolvedString.c_str(), &data) != cgltf_result_success)
		{
			FZ_LOG_ERROR("cgltf could not parse '{}'", resolvedString);
			return nullptr;
		}

		if (cgltf_load_buffers(&options, data, resolvedString.c_str()) != cgltf_result_success)
		{
			FZ_LOG_ERROR("cgltf could not load buffers for '{}'", resolvedString);
			cgltf_free(data);
			return nullptr;
		}

		if (cgltf_validate(data) != cgltf_result_success)
			FZ_LOG_WARN("cgltf reported warnings for '{}'", resolvedString);

		auto model = std::make_unique<glTFModel>();
		const std::filesystem::path baseDirectory = resolved.parent_path();

		const auto loadImage = [&](const cgltf_texture* texture, const std::string& name) -> std::unique_ptr<Texture>
		{
			if (!texture || !texture->image || !texture->image->uri)
				return nullptr;
			const std::filesystem::path texturePath = baseDirectory / texture->image->uri;
			return std::make_unique<Texture>(Texture::LoadFromFile(device, debugName + "/" + name, texturePath.string(), true));
		};

		// --- Materials -------------------------------------------------------
		for (cgltf_size i = 0; i < data->materials_count; ++i)
		{
			const cgltf_material& material = data->materials[i];
			auto gltfMaterial = std::make_unique<glTFMaterial>();
			if (material.name)
				gltfMaterial->Name = material.name;

			if (material.has_pbr_metallic_roughness)
			{
				const cgltf_pbr_metallic_roughness& pbr = material.pbr_metallic_roughness;
				gltfMaterial->AlbedoFactor = glm::vec4(pbr.base_color_factor[0], pbr.base_color_factor[1],
				                                       pbr.base_color_factor[2], pbr.base_color_factor[3]);
				gltfMaterial->MetallicFactor = pbr.metallic_factor;
				gltfMaterial->RoughnessFactor = pbr.roughness_factor;

				gltfMaterial->AlbedoTexture = loadImage(pbr.base_color_texture.texture, "Albedo");
				gltfMaterial->NormalTexture = loadImage(material.normal_texture.texture, "Normal");
				gltfMaterial->MetallicRoughnessTexture = loadImage(pbr.metallic_roughness_texture.texture, "MetallicRoughness");
			}

			model->Materials.push_back(std::move(gltfMaterial));
		}

		// --- Meshes ----------------------------------------------------------
		for (cgltf_size meshIndex = 0; meshIndex < data->meshes_count; ++meshIndex)
		{
			const cgltf_mesh& mesh = data->meshes[meshIndex];

			for (cgltf_size primitiveIndex = 0; primitiveIndex < mesh.primitives_count; ++primitiveIndex)
			{
				const cgltf_primitive& primitive = mesh.primitives[primitiveIndex];
				if (primitive.type != cgltf_primitive_type_triangles)
				{
					FZ_LOG_WARN("'{}' primitive {} is not triangles; skipping", debugName, primitiveIndex);
					continue;
				}

				const cgltf_accessor* positionAccessor = nullptr;
				const cgltf_accessor* normalAccessor = nullptr;
				const cgltf_accessor* texCoordAccessor = nullptr;
				for (cgltf_size i = 0; i < primitive.attributes_count; ++i)
				{
					const cgltf_attribute& attribute = primitive.attributes[i];
					if (attribute.type == cgltf_attribute_type_position)
						positionAccessor = attribute.data;
					else if (attribute.type == cgltf_attribute_type_normal)
						normalAccessor = attribute.data;
					else if (attribute.type == cgltf_attribute_type_texcoord && attribute.index == 0)
						texCoordAccessor = attribute.data;
				}

				if (!positionAccessor)
				{
					FZ_LOG_WARN("'{}' primitive {} has no position attribute; skipping", debugName, primitiveIndex);
					continue;
				}

				const cgltf_size vertexCount = positionAccessor->count;
				std::vector<Vertex> vertices(vertexCount);
				for (cgltf_size vertex = 0; vertex < vertexCount; ++vertex)
				{
					float values[3] = {0.0f, 0.0f, 0.0f};
					cgltf_accessor_read_float(positionAccessor, vertex, values, 3);
					vertices[vertex].Position = glm::vec3(values[0], values[1], values[2]);

					if (normalAccessor)
					{
						cgltf_accessor_read_float(normalAccessor, vertex, values, 3);
						vertices[vertex].Normal = glm::vec3(values[0], values[1], values[2]);
					}
					else
					{
						vertices[vertex].Normal = glm::vec3(0.0f, 1.0f, 0.0f);
					}

					if (texCoordAccessor)
					{
						float texCoords[2] = {0.0f, 0.0f};
						cgltf_accessor_read_float(texCoordAccessor, vertex, texCoords, 2);
						vertices[vertex].TexCoord = glm::vec2(texCoords[0], texCoords[1]);
					}
					else
					{
						vertices[vertex].TexCoord = glm::vec2(0.0f, 0.0f);
					}
				}

				std::vector<uint32_t> indices;
				if (primitive.indices)
				{
					const cgltf_size indexCount = primitive.indices->count;
					indices.resize(indexCount);
					for (cgltf_size index = 0; index < indexCount; ++index)
						indices[index] = static_cast<uint32_t>(cgltf_accessor_read_index(primitive.indices, index));
				}
				else
				{
					// Non-indexed primitive: emit sequential indices.
					indices.resize(vertexCount);
					for (cgltf_size index = 0; index < vertexCount; ++index)
						indices[index] = static_cast<uint32_t>(index);
				}

				const std::string meshName = mesh.name ? mesh.name : "Mesh";
				model->Meshes.push_back(std::make_unique<Mesh>(
				    device, debugName + "/" + meshName + "/" + std::to_string(primitiveIndex), vertices, indices));

				model->MeshMaterialIndices.push_back(primitive.material ? static_cast<int>(primitive.material - data->materials)
				                                                        : -1);
			}
		}

		cgltf_free(data);
		return model;
	}
} // namespace Foundry