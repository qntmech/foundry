#pragma once

#include <Foundry/Core/Timestep.h>

#include <entt/entt.hpp>
#include <nlohmann/json.hpp>

#include <string>

namespace Foundry
{

	class Entity;
	class Scene;

	// Base class for all scene components. A component is constructed inside the
	// scene's entity registry with (Scene&, entt::entity) plus whatever extra
	// arguments Entity::AddComponent forwards, and is identified in serialized
	// scenes by the tag returned from GetType().
	class Component
	{
	public:
		Component(Scene& scene, entt::entity entity);
		virtual ~Component() = default;

		// EnTT's storage may swap and move components during pool operations, so
		// the copy/move operations stay defaulted; the scene pointer keeps that
		// cheap and safe.

		// Type tag used by scene serialization and component registration.
		virtual std::string GetType() const = 0;

		// Property round trip; the "type" tag itself is written by Scene.
		virtual nlohmann::json Serialize() const = 0;
		virtual void Deserialize(const nlohmann::json& json) = 0;

		// Dispatched by Scene::Update for every component every frame.
		virtual void OnUpdate(const Timestep& timestep);

		Scene& GetScene() const { return *m_Scene; }
		entt::entity GetEntity() const { return m_Entity; }

	protected:
		Scene* m_Scene;
		entt::entity m_Entity;
	};

} // namespace Foundry