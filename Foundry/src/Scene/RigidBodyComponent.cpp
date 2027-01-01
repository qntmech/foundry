#include <Foundry/Scene/RigidBodyComponent.h>

#include <Foundry/Core/Log.h>
#include <Foundry/Physics/PhysicsWorld.h>
#include <Foundry/Scene/Scene.h>
#include <Foundry/Scene/TransformComponent.h>

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/PhysicsMaterial.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/EActivation.h>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace
{
	const char* ShapeTypeName(Foundry::RigidBodyComponent::ShapeType shapeType)
	{
		switch (shapeType)
		{
			case Foundry::RigidBodyComponent::ShapeType::Sphere:
				return "Sphere";
			case Foundry::RigidBodyComponent::ShapeType::Capsule:
				return "Capsule";
			case Foundry::RigidBodyComponent::ShapeType::Box:
				break;
		}
		return "Box";
	}

	Foundry::RigidBodyComponent::ShapeType ShapeTypeFromName(const std::string& name)
	{
		if (name == "Sphere")
			return Foundry::RigidBodyComponent::ShapeType::Sphere;
		if (name == "Capsule")
			return Foundry::RigidBodyComponent::ShapeType::Capsule;
		return Foundry::RigidBodyComponent::ShapeType::Box;
	}

	const char* MotionTypeName(JPH::EMotionType motionType)
	{
		switch (motionType)
		{
			case JPH::EMotionType::Kinematic:
				return "Kinematic";
			case JPH::EMotionType::Static:
				return "Static";
			case JPH::EMotionType::Dynamic:
				break;
		}
		return "Dynamic";
	}

	JPH::EMotionType MotionTypeFromName(const std::string& name)
	{
		if (name == "Kinematic")
			return JPH::EMotionType::Kinematic;
		if (name == "Static")
			return JPH::EMotionType::Static;
		return JPH::EMotionType::Dynamic;
	}
} // namespace

namespace Foundry
{
	RigidBodyComponent::RigidBodyComponent(Scene& scene, entt::entity entity, ShapeType shapeType, float a, float b, float c)
	    : Component(scene, entity), m_ShapeType(shapeType), m_ShapeA(a), m_ShapeB(b), m_ShapeC(c)
	{
		m_BodyInterface = &GetScene().GetPhysicsWorld().GetBodyInterface();
		CreateBody();
	}

	RigidBodyComponent::~RigidBodyComponent()
	{
		DestroyBody();
	}

	// EnTT's packed pools move components during swap-and-pop. The body is
	// owned by the component, so a move must transfer m_BodyID and invalidate
	// the source - otherwise two live copies both try to destroy the same body
	// (the second destroy trips BodyManager's mNumBodies assert and then
	// dereferences a freed slot).
	RigidBodyComponent::RigidBodyComponent(RigidBodyComponent&& other) noexcept
	    : Component(other.GetScene(), other.GetEntity())
	    , m_BodyInterface(other.m_BodyInterface)
	    , m_BodyID(other.m_BodyID)
	    , m_ShapeType(other.m_ShapeType)
	    , m_ShapeA(other.m_ShapeA)
	    , m_ShapeB(other.m_ShapeB)
	    , m_ShapeC(other.m_ShapeC)
	    , m_MotionType(other.m_MotionType)
	    , m_Layer(other.m_Layer)
	    , m_HasMassOverride(other.m_HasMassOverride)
	    , m_Mass(other.m_Mass)
	{
		other.m_BodyID = JPH::BodyID{};
	}

	RigidBodyComponent& RigidBodyComponent::operator=(RigidBodyComponent&& other) noexcept
	{
		if (this != &other)
		{
			m_Scene = other.m_Scene;
			m_Entity = other.m_Entity;
			m_BodyInterface = other.m_BodyInterface;
			m_BodyID = other.m_BodyID;
			m_ShapeType = other.m_ShapeType;
			m_ShapeA = other.m_ShapeA;
			m_ShapeB = other.m_ShapeB;
			m_ShapeC = other.m_ShapeC;
			m_MotionType = other.m_MotionType;
			m_Layer = other.m_Layer;
			m_HasMassOverride = other.m_HasMassOverride;
			m_Mass = other.m_Mass;

			other.m_BodyID = JPH::BodyID{};
		}
		return *this;
	}

	nlohmann::json RigidBodyComponent::Serialize() const
	{
		nlohmann::json json;
		json["shape"] = ShapeTypeName(m_ShapeType);
		json["shapeA"] = m_ShapeA;
		json["shapeB"] = m_ShapeB;
		json["shapeC"] = m_ShapeC;
		json["motionType"] = MotionTypeName(m_MotionType);
		json["layer"] = m_Layer;
		json["massOverride"] = m_HasMassOverride;
		json["mass"] = m_Mass;
		return json;
	}

	void RigidBodyComponent::Deserialize(const nlohmann::json& json)
	{
		m_ShapeType = ShapeTypeFromName(json.value("shape", std::string{"Box"}));
		m_ShapeA = json.value("shapeA", 0.5f);
		m_ShapeB = json.value("shapeB", 0.5f);
		m_ShapeC = json.value("shapeC", 0.5f);
		m_MotionType = MotionTypeFromName(json.value("motionType", std::string{"Dynamic"}));
		m_Layer = json.value("layer", 1);
		m_HasMassOverride = json.value("massOverride", false);
		m_Mass = json.value("mass", 1.0f);

		DestroyBody();
		CreateBody();
	}

	void RigidBodyComponent::SetShape(ShapeType shapeType, float a, float b, float c)
	{
		m_ShapeType = shapeType;
		m_ShapeA = a;
		m_ShapeB = b;
		m_ShapeC = c;
		DestroyBody();
		CreateBody();
	}

	void RigidBodyComponent::SetMotionType(JPH::EMotionType motionType)
	{
		m_MotionType = motionType;
		if (!m_BodyID.IsInvalid())
			m_BodyInterface->SetMotionType(m_BodyID, motionType, JPH::EActivation::Activate);
	}

	void RigidBodyComponent::SetLayer(uint32_t layer)
	{
		m_Layer = layer;
		DestroyBody();
		CreateBody();
	}

	void RigidBodyComponent::SetMass(float mass)
	{
		m_HasMassOverride = true;
		m_Mass = mass;
		if (!m_BodyID.IsInvalid())
		{
			// Rebuild so Jolt recomputes the inertia tensor for the new mass.
			DestroyBody();
			CreateBody();
		}
	}

	void RigidBodyComponent::SetPosition(const glm::vec3& position)
	{
		if (m_BodyID.IsInvalid())
			return;
		m_BodyInterface->SetPosition(m_BodyID, JPH::RVec3(position.x, position.y, position.z), JPH::EActivation::Activate);
	}

	void RigidBodyComponent::SetRotation(const glm::quat& rotation)
	{
		if (m_BodyID.IsInvalid())
			return;
		m_BodyInterface->SetRotation(m_BodyID, JPH::Quat(rotation.x, rotation.y, rotation.z, rotation.w),
		                             JPH::EActivation::Activate);
	}

	glm::vec3 RigidBodyComponent::GetPosition() const
	{
		const JPH::RVec3 position = m_BodyInterface->GetPosition(m_BodyID);
		return glm::vec3(position.GetX(), position.GetY(), position.GetZ());
	}

	glm::quat RigidBodyComponent::GetRotation() const
	{
		const JPH::Quat rotation = m_BodyInterface->GetRotation(m_BodyID);
		return glm::quat(rotation.GetW(), rotation.GetX(), rotation.GetY(), rotation.GetZ());
	}

	void RigidBodyComponent::SetLinearVelocity(const glm::vec3& velocity)
	{
		m_BodyInterface->SetLinearVelocity(m_BodyID, JPH::Vec3(velocity.x, velocity.y, velocity.z));
		m_BodyInterface->ActivateBody(m_BodyID);
	}

	glm::vec3 RigidBodyComponent::GetLinearVelocity() const
	{
		const JPH::Vec3 velocity = m_BodyInterface->GetLinearVelocity(m_BodyID);
		return glm::vec3(velocity.GetX(), velocity.GetY(), velocity.GetZ());
	}

	void RigidBodyComponent::AddForce(const glm::vec3& force)
	{
		m_BodyInterface->AddForce(m_BodyID, JPH::Vec3(force.x, force.y, force.z));
		m_BodyInterface->ActivateBody(m_BodyID);
	}

	void RigidBodyComponent::AddImpulse(const glm::vec3& impulse)
	{
		m_BodyInterface->AddImpulse(m_BodyID, JPH::Vec3(impulse.x, impulse.y, impulse.z));
		m_BodyInterface->ActivateBody(m_BodyID);
	}

	void RigidBodyComponent::SyncToTransform()
	{
		if (m_BodyID.IsInvalid())
			return;

		auto* transform = GetScene().GetRegistry().try_get<TransformComponent>(m_Entity);
		if (!transform)
			return;

		const JPH::RVec3 position = m_BodyInterface->GetPosition(m_BodyID);
		const JPH::Quat rotation = m_BodyInterface->GetRotation(m_BodyID);
		transform->SetPosition(glm::vec3(position.GetX(), position.GetY(), position.GetZ()));
		transform->SetRotation(glm::quat(rotation.GetW(), rotation.GetX(), rotation.GetY(), rotation.GetZ()));
	}

	void RigidBodyComponent::CreateBody()
	{
		const JPH::Shape* shape = CreateShape();

		JPH::RVec3 position{0.0, 0.0, 0.0};
		JPH::Quat rotation = JPH::Quat::sIdentity();
		if (auto* transform = GetScene().GetRegistry().try_get<TransformComponent>(m_Entity))
		{
			const glm::vec3 translation = transform->GetPosition();
			const glm::quat orientation = transform->GetRotation();
			position = JPH::RVec3(translation.x, translation.y, translation.z);
			rotation = JPH::Quat(orientation.x, orientation.y, orientation.z, orientation.w);
		}

		JPH::BodyCreationSettings settings(shape, position, rotation, m_MotionType, static_cast<JPH::ObjectLayer>(m_Layer));
		if (m_HasMassOverride)
		{
			settings.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
			settings.mMassPropertiesOverride.mMass = m_Mass;
		}

		m_BodyID = m_BodyInterface->CreateAndAddBody(settings, JPH::EActivation::Activate);
	}

	void RigidBodyComponent::DestroyBody()
	{
		if (!m_BodyID.IsInvalid())
		{
			// Jolt requires the body to leave the physics system before it is
			// destroyed - RemoveBody deactivates it and takes it out of the
			// broadphase, without which DestroyBody's asserts reject the call
			// (BodyInterface.h documents the contract). Every destroy path -
			// the destructor, Deserialize, SetShape and SetLayer - funnels
			// through here.
			m_BodyInterface->RemoveBody(m_BodyID);
			m_BodyInterface->DestroyBody(m_BodyID);
			m_BodyID = JPH::BodyID{};
		}
	}

	const JPH::Shape* RigidBodyComponent::CreateShape() const
	{
		const JPH::PhysicsMaterial* material = JPH::PhysicsMaterial::sDefault;

		switch (m_ShapeType)
		{
			case ShapeType::Sphere:
				return new JPH::SphereShape(m_ShapeA, material);
			case ShapeType::Capsule:
				return new JPH::CapsuleShape(m_ShapeA, m_ShapeB, material);
			case ShapeType::Box:
				break;
		}
		return new JPH::BoxShape(JPH::Vec3(m_ShapeA, m_ShapeB, m_ShapeC), JPH::cDefaultConvexRadius, material);
	}
} // namespace Foundry