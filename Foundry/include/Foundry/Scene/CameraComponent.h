#pragma once

#include <Foundry/Scene/Component.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <string>

namespace Foundry
{
	// Perspective camera. The view matrix is derived from the entity's
	// TransformComponent (identity when the entity has none); the projection
	// matrix from the parameters below.
	class CameraComponent : public Component
	{
	public:
		explicit CameraComponent(Scene& scene, entt::entity entity) : Component(scene, entity) {}

		std::string GetType() const override { return "Camera"; }
		nlohmann::json Serialize() const override;
		void Deserialize(const nlohmann::json& json) override;

		float GetFOV() const { return m_FOV; }
		void SetFOV(float fov) { m_FOV = fov; }

		float GetAspectRatio() const { return m_AspectRatio; }
		void SetAspectRatio(float aspectRatio) { m_AspectRatio = aspectRatio; }

		float GetNearClip() const { return m_NearClip; }
		void SetNearClip(float nearClip) { m_NearClip = nearClip; }

		float GetFarClip() const { return m_FarClip; }
		void SetFarClip(float farClip) { m_FarClip = farClip; }

		// Projection matrix from the current parameters.
		glm::mat4 GetProjectionMatrix() const;

		// View matrix: the inverse of the entity's world transform.
		glm::mat4 GetViewMatrix() const;

		// Combined view-projection matrix.
		glm::mat4 GetViewProjectionMatrix() const;

	private:
		float m_FOV = 45.0f;
		float m_AspectRatio = 16.0f / 9.0f;
		float m_NearClip = 0.1f;
		float m_FarClip = 1000.0f;
	};
}