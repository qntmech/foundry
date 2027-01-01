#pragma once

#include <Foundry/Core/Base.h>
#include <Foundry/Core/Timestep.h>

#include <glm/glm.hpp>

#include <memory>

namespace JPH
{
	class PhysicsSystem;
	class BodyInterface;
}

namespace Foundry
{
	class Scene;

	// Owns the Jolt physics simulation for a scene: broadphase configuration,
	// body creation (through RigidBodyComponent), stepping and gravity.
	// Object layer 0 is for non-moving bodies, layer 1 for moving bodies;
	// all layers collide with each other by default.
	class PhysicsWorld
	{
	public:
		PhysicsWorld();
		~PhysicsWorld();

		// Non-copyable, non-movable.
		PhysicsWorld(const PhysicsWorld&) = delete;
		PhysicsWorld& operator=(const PhysicsWorld&) = delete;

		// Steps the simulation and syncs every rigid body back onto its
		// entity's TransformComponent.
		void Update(const Timestep& timestep, Scene& scene);

		JPH::BodyInterface& GetBodyInterface();

		void SetGravity(const glm::vec3& gravity);
		uint32_t GetNumBodies() const;

		static constexpr uint32_t c_NonMovingLayer = 0;
		static constexpr uint32_t c_MovingLayer = 1;

	private:
		struct Impl;
		std::unique_ptr<Impl> m_Impl;
	};
} // namespace Foundry