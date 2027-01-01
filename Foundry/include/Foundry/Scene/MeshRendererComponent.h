#pragma once

#include <Foundry/Renderer/Mesh.h>
#include <Foundry/Renderer/Texture.h>
#include <Foundry/Scene/Component.h>

#include <glm/glm.hpp>

#include <memory>
#include <string>

namespace Foundry
{
	// Renders one mesh with PBR material parameters. The component owns the
	// mesh; textures are owned by the asset system and may be null (the
	// renderer substitutes a white placeholder).
	class MeshRendererComponent : public Component
	{
	public:
		using Component::Component;

		std::string GetType() const override { return "MeshRenderer"; }

		nlohmann::json Serialize() const override;
		void Deserialize(const nlohmann::json& json) override;

		void SetMesh(std::unique_ptr<Mesh> mesh) { m_Mesh = std::move(mesh); }
		Mesh* GetMesh() const { return m_Mesh.get(); }

		void SetMeshAssetPath(const std::string& path) { m_MeshAssetPath = path; }
		const std::string& GetMeshAssetPath() const { return m_MeshAssetPath; }

		void SetAlbedoTexture(Texture* texture) { m_AlbedoTexture = texture; }
		void SetNormalTexture(Texture* texture) { m_NormalTexture = texture; }
		void SetMetallicRoughnessTexture(Texture* texture) { m_MetallicRoughnessTexture = texture; }
		Texture* GetAlbedoTexture() const { return m_AlbedoTexture; }
		Texture* GetNormalTexture() const { return m_NormalTexture; }
		Texture* GetMetallicRoughnessTexture() const { return m_MetallicRoughnessTexture; }

		void SetAlbedoFactor(const glm::vec4& factor) { m_AlbedoFactor = factor; }
		const glm::vec4& GetAlbedoFactor() const { return m_AlbedoFactor; }
		void SetMetallicFactor(float metallic) { m_MetallicFactor = metallic; }
		float GetMetallicFactor() const { return m_MetallicFactor; }
		void SetRoughnessFactor(float roughness) { m_RoughnessFactor = roughness; }
		float GetRoughnessFactor() const { return m_RoughnessFactor; }

	private:
		std::unique_ptr<Mesh> m_Mesh;
		std::string m_MeshAssetPath;
		Texture* m_AlbedoTexture = nullptr;
		Texture* m_NormalTexture = nullptr;
		Texture* m_MetallicRoughnessTexture = nullptr;
		glm::vec4 m_AlbedoFactor{1.0f, 1.0f, 1.0f, 1.0f};
		float m_MetallicFactor = 0.0f;
		float m_RoughnessFactor = 0.5f;
	};
}