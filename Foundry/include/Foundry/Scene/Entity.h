#pragma once

#include <Foundry/Core/UUID.h>
#include <Foundry/Scene/Scene.h>

#include <entt/entt.hpp>

#include <string>
#include <utility>

namespace Foundry
{

	// Value-type handle for an entity living in a Scene. Entities are cheap to
	// copy and compare; validity comes from the scene that owns the handle.
	class Entity
	{
	public:
		Entity() = default;

		Entity(Scene& scene, entt::entity handle) : m_Scene(&scene), m_Handle(handle) {}

		bool IsValid() const { return m_Scene != nullptr && m_Scene->GetRegistry().valid(m_Handle); }

		Scene& GetScene() const { return *m_Scene; }
		entt::entity GetHandle() const { return m_Handle; }
		UUID GetUUID() const;
		std::string GetName() const;
		// Entity is a handle: mutators reach their data through the Scene
		// pointer, so they stay usable on a const Entity.
		void SetName(const std::string& name) const;

		// Components are constructed with (Scene&, entt::entity) automatically;
		// any additional arguments are forwarded to the component constructor.
		template <typename T, typename... Args> T& AddComponent(Args&&... args) const
		{
			entt::registry& registry = m_Scene->GetRegistry();
			return registry.template emplace<T>(m_Handle, *m_Scene, m_Handle, std::forward<Args>(args)...);
		}

		template <typename T> T* TryGetComponent() const { return m_Scene->GetRegistry().template try_get<T>(m_Handle); }

		template <typename T> bool HasComponent() const { return m_Scene->GetRegistry().template all_of<T>(m_Handle); }

		template <typename T> void RemoveComponent() const { m_Scene->GetRegistry().template remove<T>(m_Handle); }

		bool operator==(const Entity& other) const { return m_Scene == other.m_Scene && m_Handle == other.m_Handle; }
		bool operator!=(const Entity& other) const { return !(*this == other); }

	private:
		Scene* m_Scene = nullptr;
		entt::entity m_Handle = entt::null;
	};

} // namespace Foundry