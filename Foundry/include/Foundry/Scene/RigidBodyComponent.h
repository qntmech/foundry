#pragma once

#include <Foundry/Scene/Component.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Body/MotionType.h>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <string>

namespace JPH
{
	class BodyInterface;
	class Shape;
}

namespace Foundry
{
	// Jolt rigid body attached to an entity. The shape, motion type, collision
	// layer and mass override are serialized; the body is created from the
	// entity's TransformComponent and synced back onto it every physics step.
	class RigidBodyComponent : public Component
	{
	public:
		enum class ShapeType : uint8_t
		{
			Box,    // a, b, c are half extents.
			Sphere, // a is the radius.
			Capsule // a is the half height of the cylinder, b the radius.
		};

		RigidBodyComponent(Scene& scene,
		                   entt::entity entity,
		                   ShapeType shapeType = ShapeType::Box,
		                   float a = 0.5f,
		                   float b = 0.5f,
		                   float c = 0.5f);
		~RigidBodyComponent() override;

		// Non-copyable (the body is owned by the component).
		RigidBodyComponent(const RigidBodyComponent&) = delete;
		RigidBodyComponent& operator=(const RigidBodyComponent&) = delete;
		RigidBodyComponent(RigidBodyComponent&&) noexcept;
		RigidBodyComponent& operator=(RigidBodyComponent&&) noexcept;

		std::string GetType() const override { return "RigidBody"; }
		nlohmann::json Serialize() const override;
		void Deserialize(const nlohmann::json& json) override;

		ShapeType GetShapeType() const { return m_ShapeType; }
		void SetShape(ShapeType shapeType, float a, float b, float c);

		JPH::EMotionType GetMotionType() const { return m_MotionType; }
		void SetMotionType(JPH::EMotionType motionType);

		uint32_t GetLayer() const { return m_Layer; }
		void SetLayer(uint32_t layer);

		bool HasMassOverride() const { return m_HasMassOverride; }
		float GetMass() const { return m_Mass; }
		void SetMass(float mass);

		void SetPosition(const glm::vec3& position);
		void SetRotation(const glm::quat& rotation);
		glm::vec3 GetPosition() const;
		glm::quat GetRotation() const;

		void SetLinearVelocity(const glm::vec3& velocity);
		glm::vec3 GetLinearVelocity() const;
		void AddForce(const glm::vec3& force);
		void AddImpulse(const glm::vec3& impulse);

		JPH::BodyID GetBodyID() const { return m_BodyID; }

		// Called by PhysicsWorld after every step; copies the body pose onto
		// the entity's TransformComponent.
		void SyncToTransform();

	private:
		void CreateBody();
		void DestroyBody();
		const JPH::Shape* CreateShape() const;

		JPH::BodyInterface* m_BodyInterface = nullptr;
		JPH::BodyID m_BodyID;
		ShapeType m_ShapeType = ShapeType::Box;
		float m_ShapeA = 0.5f;
		float m_ShapeB = 0.5f;
		float m_ShapeC = 0.5f;
		JPH::EMotionType m_MotionType = JPH::EMotionType::Dynamic;
		uint32_t m_Layer = 1; // Moving.
		bool m_HasMassOverride = false;
		float m_Mass = 1.0f;
	};
} // namespace Foundry