#pragma once

#include <Foundry/Audio/AudioDevice.h>
#include <Foundry/Core/Timestep.h>
#include <Foundry/Core/UUID.h>
#include <Foundry/Physics/PhysicsWorld.h>

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Foundry
{

	class Entity;
	class Component;
	class Prefab;
	class ScriptBindings;

	// The scene owns an entity registry (EnTT) plus the per-entity metadata
	// (UUID, name) that serialization and scripting need. Component types are
	// registered with RegisterComponentType so that scenes can serialize and
	// deserialize them generically; the tag must stay stable across saves.
	class Scene
	{
	public:
		Scene();
		~Scene();

		// --- Entities -----------------------------------------------------------
		Entity CreateEntity(const std::string& name = {});
		void DestroyEntity(const Entity& entity);
		Entity GetEntityByUUID(const UUID& uuid) const;
		Entity GetEntityByHandle(entt::entity handle) const;

		entt::registry& GetRegistry() { return m_Registry; }
		const entt::registry& GetRegistry() const { return m_Registry; }

		const std::string& GetName() const { return m_Name; }
		void SetName(const std::string& name) { m_Name = name; }

		// --- Entity metadata ------------------------------------------------------
		UUID GetEntityUUID(entt::entity handle) const;
		std::string GetEntityName(entt::entity handle) const;
		void SetEntityName(entt::entity handle, const std::string& name);

		// --- Serialization --------------------------------------------------------
		nlohmann::json Serialize() const;
		void Deserialize(const nlohmann::json& json);
		bool SaveToFile(const std::filesystem::path& path) const;
		bool LoadFromFile(const std::filesystem::path& path);

		// --- Prefabs ----------------------------------------------------------------
		// Appends every entity a prefab declares and returns them in creation
		// order. offset is added to each entity's transform, which is how a caller
		// places the instance; an entity without a transform is left alone.
		//
		// Instances get fresh UUIDs rather than the document's: dropping the same
		// prefab twice has to produce two entities the registry can tell apart,
		// which reusing the prefab's UUIDs would not. Names are kept, since the
		// scene already permits duplicates and a caller renaming an instance is
		// the alternative.
		std::vector<Entity> InstantiatePrefab(const Prefab& prefab, const glm::vec3& offset = glm::vec3{});

		// --- Update dispatch --------------------------------------------------------
		// Calls OnUpdate on every component of every entity, in registration order.
		void Update(const Timestep& timestep);

		// --- Physics, audio and scripting ----------------------------------------------
		PhysicsWorld& GetPhysicsWorld() { return m_PhysicsWorld; }
		AudioDevice& GetAudioDevice() { return m_AudioDevice; }
		ScriptBindings& GetScriptBindings();

		// --- Component registration ---------------------------------------------------
		template <typename T> void RegisterComponentType(const std::string& tag)
		{
			m_ComponentTypes.push_back(ComponentTypeEntry{tag,
			                                              [](const Scene& scene, entt::entity entity, nlohmann::json& out)
			                                              {
				                                              const auto* component = scene.GetRegistry().try_get<T>(entity);
				                                              if (!component)
					                                              return false;
				                                              out["type"] = component->GetType();
				                                              out["properties"] = component->Serialize();
				                                              return true;
			                                              },
			                                              [](Scene& scene, entt::entity entity, const nlohmann::json& json)
			                                              {
				                                              entt::registry& registry = scene.GetRegistry();
				                                              if (!registry.template all_of<T>(entity))
					                                              registry.template emplace<T>(entity, scene, entity);
				                                              registry.template get<T>(entity).Deserialize(json);
			                                              },
			                                              [](Scene& scene, entt::entity entity, const Timestep& timestep)
			                                              {
				                                              if (auto* component =
				                                                      scene.GetRegistry().template try_get<T>(entity))
					                                              component->OnUpdate(timestep);
			                                              }});
		}

		// Entity metadata is public so the editor's hierarchy panel can enumerate
		// the scene in creation order. EnTT views cannot do this: CreateEntity
		// produces component-less entities that no view visits.
		struct EntityInfo
		{
			entt::entity handle;
			UUID uuid;
			std::string name;
		};

		// Creation order, mirroring m_Entities. The editor iterates this rather
		// than a registry view for exactly the reason above.
		const std::vector<EntityInfo>& GetEntities() const { return m_Entities; }

	private:
		struct ComponentTypeEntry
		{
			std::string tag;
			std::function<bool(const Scene&, entt::entity, nlohmann::json&)> serialize;
			std::function<void(Scene&, entt::entity, const nlohmann::json&)> deserialize;
			std::function<void(Scene&, entt::entity, const Timestep&)> update;
		};

		EntityInfo* FindEntityInfo(entt::entity handle);
		const EntityInfo* FindEntityInfo(entt::entity handle) const;

		// Builds one entity and its components from a serialized entity object.
		// Shared by Deserialize, which keeps the document's UUID so a save/load
		// round-trip preserves identity, and InstantiatePrefab, which does not.
		entt::entity AppendEntityFromJson(const nlohmann::json& entityJson, bool keepUuid);

		// Declared before m_Registry on purpose: members destroy in reverse
		// declaration order, so the registry (and every Sound it holds) tears down
		// before the engine does. ma_sound_uninit on a dead engine is undefined.
		PhysicsWorld m_PhysicsWorld;
		AudioDevice m_AudioDevice;
		std::unique_ptr<ScriptBindings> m_ScriptBindings;

		// Also declared before m_Registry, for the same reason read from the
		// other direction: destroying the registry runs every component
		// destructor, and a ScriptComponent's OnDestroy is handed an Entity that
		// resolves its name through this vector. With the registry declared first
		// the vector was already gone and every OnDestroy reported an empty name.
		std::vector<EntityInfo> m_Entities;
		std::vector<entt::entity> m_UpdateHandles;
		std::vector<ComponentTypeEntry> m_ComponentTypes;
		std::string m_Name;

		entt::registry m_Registry;
	};

} // namespace Foundry