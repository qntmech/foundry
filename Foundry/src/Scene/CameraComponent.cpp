#include "Foundry/Scene/CameraComponent.h"

#include "Foundry/Scene/Scene.h"
#include "Foundry/Scene/TransformComponent.h"

#include <glm/gtc/matrix_transform.hpp>

namespace Foundry
{
	nlohmann::json CameraComponent::Serialize() const
	{
		nlohmann::json json;
		json["fov"] = m_FOV;
		json["aspectRatio"] = m_AspectRatio;
		json["nearClip"] = m_NearClip;
		json["farClip"] = m_FarClip;
		return json;
	}

	void CameraComponent::Deserialize(const nlohmann::json& json)
	{
		m_FOV = json.value("fov", m_FOV);
		m_AspectRatio = json.value("aspectRatio", m_AspectRatio);
		m_NearClip = json.value("nearClip", m_NearClip);
		m_FarClip = json.value("farClip", m_FarClip);
	}

	glm::mat4 CameraComponent::GetProjectionMatrix() const
	{
		const float aspectRatio = m_AspectRatio > 0.0f ? m_AspectRatio : 1.0f;
		const float nearClip = m_NearClip > 0.0f ? m_NearClip : 0.001f;
		const float farClip = m_FarClip > nearClip ? m_FarClip : nearClip * 10.0f;
		return glm::perspective(glm::radians(m_FOV), aspectRatio, nearClip, farClip);
	}

	glm::mat4 CameraComponent::GetViewMatrix() const
	{
		const auto& registry = m_Scene->GetRegistry();
		const TransformComponent* transform = registry.try_get<TransformComponent>(m_Entity);
		if (transform == nullptr)
			return glm::mat4(1.0f);

		return glm::inverse(transform->GetLocalMatrix());
	}

	glm::mat4 CameraComponent::GetViewProjectionMatrix() const
	{
		return GetProjectionMatrix() * GetViewMatrix();
	}
}