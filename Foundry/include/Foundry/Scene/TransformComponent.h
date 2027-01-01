#pragma once

#include <Foundry/Scene/Component.h>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <string>

namespace Foundry
{

	// Position, rotation and scale of an entity in the scene. The local matrix is
	// cached and recomputed lazily whenever one of the setters runs.
	class TransformComponent : public Component
	{
	public:
		explicit TransformComponent(Scene& scene, entt::entity entity) : Component(scene, entity) {}

		std::string GetType() const override { return "Transform"; }
		nlohmann::json Serialize() const override;
		void Deserialize(const nlohmann::json& json) override;

		glm::vec3 GetPosition() const { return m_Position; }
		void SetPosition(const glm::vec3& position)
		{
			m_Position = position;
			m_Dirty = true;
		}

		glm::quat GetRotation() const { return m_Rotation; }
		void SetRotation(const glm::quat& rotation)
		{
			m_Rotation = rotation;
			m_Dirty = true;
		}

		glm::vec3 GetScale() const { return m_Scale; }
		void SetScale(const glm::vec3& scale)
		{
			m_Scale = scale;
			m_Dirty = true;
		}

		// Local transform matrix; cached until one of the setters runs.
		const glm::mat4& GetLocalMatrix() const;

	private:
		glm::vec3 m_Position{};
		glm::quat m_Rotation{1.0f, 0.0f, 0.0f, 0.0f}; // Identity quaternion (w, x, y, z).
		glm::vec3 m_Scale{1.0f, 1.0f, 1.0f};
		mutable glm::mat4 m_LocalMatrix{};
		mutable bool m_Dirty = true;
	};

} // namespace Foundry