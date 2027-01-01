#include <Foundry/Scene/TransformComponent.h>

#include <glm/gtc/matrix_transform.hpp>

namespace Foundry
{

	nlohmann::json TransformComponent::Serialize() const
	{
		nlohmann::json json;
		json["position"] = {m_Position.x, m_Position.y, m_Position.z};
		json["rotation"] = {m_Rotation.x, m_Rotation.y, m_Rotation.z, m_Rotation.w};
		json["scale"] = {m_Scale.x, m_Scale.y, m_Scale.z};
		return json;
	}

	void TransformComponent::Deserialize(const nlohmann::json& json)
	{
		if (const auto position = json.find("position"); position != json.end())
			SetPosition({(*position)[0], (*position)[1], (*position)[2]});

		if (const auto rotation = json.find("rotation"); rotation != json.end())
			SetRotation({(*rotation)[0], (*rotation)[1], (*rotation)[2], (*rotation)[3]});

		if (const auto scale = json.find("scale"); scale != json.end())
			SetScale({(*scale)[0], (*scale)[1], (*scale)[2]});
	}

	const glm::mat4& TransformComponent::GetLocalMatrix() const
	{
		if (m_Dirty)
		{
			m_LocalMatrix =
			    glm::translate(glm::mat4(1.0f), m_Position) * glm::mat4_cast(m_Rotation) * glm::scale(glm::mat4(1.0f), m_Scale);
			m_Dirty = false;
		}
		return m_LocalMatrix;
	}

} // namespace Foundry