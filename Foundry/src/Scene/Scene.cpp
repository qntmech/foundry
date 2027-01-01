#include <Foundry/Scene/Scene.h>

#include <Foundry/Assets/Prefab.h>
#include <Foundry/Core/FileSystem.h>
#include <Foundry/Core/Log.h>
#include <Foundry/Scene/AudioSourceComponent.h>
#include <Foundry/Scene/CameraComponent.h>
#include <Foundry/Scene/Entity.h>
#include <Foundry/Scene/MeshRendererComponent.h>
#include <Foundry/Scene/RigidBodyComponent.h>
#include <Foundry/Scene/TransformComponent.h>
#include <Foundry/Scripting/ScriptBindings.h>
#include <Foundry/Scripting/ScriptComponent.h>

#include <algorithm>
#include <fstream>

namespace Foundry
{

	Scene::Scene()
	{
		// Built-in component types; games and tests register their own on top.
		RegisterComponentType<TransformComponent>("Transform");
		RegisterComponentType<CameraComponent>("Camera");
		RegisterComponentType<MeshRendererComponent>("MeshRenderer");
		RegisterComponentType<RigidBodyComponent>("RigidBody");
		RegisterComponentType<AudioSourceComponent>("AudioSource");
		RegisterComponentType<ScriptComponent>("Script");
	}

	Scene::~Scene() = default;

	ScriptBindings& Scene::GetScriptBindings()
	{
		if (!m_ScriptBindings)
			m_ScriptBindings = std::make_unique<ScriptBindings>(*this);
		return *m_ScriptBindings;
	}

	// --- Entities -------------------------------------------------------------

	Entity Scene::CreateEntity(const std::string& name)
	{
		const entt::entity handle = m_Registry.create();
		m_Entities.push_back(EntityInfo{handle, UUID::CreateRandom(), name});
		return Entity(*this, handle);
	}

	void Scene::DestroyEntity(const Entity& entity)
	{
		const auto it = std::find_if(m_Entities.begin(), m_Entities.end(),
		                             [handle = entity.GetHandle()](const EntityInfo& info)
		                             {
			                             return info.handle == handle;
		                             });
		if (it == m_Entities.end())
		{
			FZ_LOG_WARN("DestroyEntity called for an entity that is not in this scene");
			return;
		}

		m_Registry.destroy(it->handle);
		m_Entities.erase(it);
	}

	Entity Scene::GetEntityByUUID(const UUID& uuid) const
	{
		const auto it = std::find_if(m_Entities.begin(), m_Entities.end(),
		                             [&uuid](const EntityInfo& info)
		                             {
			                             return info.uuid == uuid;
		                             });
		if (it == m_Entities.end())
			return {};
		return Entity(const_cast<Scene&>(*this), it->handle);
	}

	Entity Scene::GetEntityByHandle(entt::entity handle) const
	{
		const EntityInfo* const info = FindEntityInfo(handle);
		if (!info)
			return {};
		return Entity(const_cast<Scene&>(*this), info->handle);
	}

	UUID Scene::GetEntityUUID(entt::entity handle) const
	{
		const EntityInfo* const info = FindEntityInfo(handle);
		return info ? info->uuid : UUID{};
	}

	std::string Scene::GetEntityName(entt::entity handle) const
	{
		const EntityInfo* const info = FindEntityInfo(handle);
		return info ? info->name : std::string{};
	}

	void Scene::SetEntityName(entt::entity handle, const std::string& name)
	{
		EntityInfo* const info = FindEntityInfo(handle);
		if (info)
			info->name = name;
	}

	Scene::EntityInfo* Scene::FindEntityInfo(entt::entity handle)
	{
		const auto it = std::find_if(m_Entities.begin(), m_Entities.end(),
		                             [handle](const EntityInfo& info)
		                             {
			                             return info.handle == handle;
		                             });
		return it != m_Entities.end() ? &(*it) : nullptr;
	}

	const Scene::EntityInfo* Scene::FindEntityInfo(entt::entity handle) const
	{
		return const_cast<Scene*>(this)->FindEntityInfo(handle);
	}

	// --- Update dispatch ---------------------------------------------------------

	void Scene::Update(const Timestep& timestep)
	{
		// Snapshot the handles first: OnUpdate handlers (scripting) may destroy
		// or create entities, which mutates m_Entities mid-iteration.
		m_UpdateHandles.clear();
		m_UpdateHandles.reserve(m_Entities.size());
		for (const EntityInfo& info : m_Entities)
			m_UpdateHandles.push_back(info.handle);

		for (const entt::entity handle : m_UpdateHandles)
		{
			// Skip entities destroyed earlier in this same update.
			if (!FindEntityInfo(handle))
				continue;

			for (const ComponentTypeEntry& type : m_ComponentTypes)
				type.update(*this, handle, timestep);
		}

		m_PhysicsWorld.Update(timestep, *this);
	}

	// --- Serialization -----------------------------------------------------------

	nlohmann::json Scene::Serialize() const
	{
		nlohmann::json json;
		json["version"] = 1;
		json["name"] = m_Name;

		auto entities = nlohmann::json::array();
		for (const EntityInfo& info : m_Entities)
		{
			nlohmann::json entityJson;
			entityJson["uuid"] = info.uuid.ToString();
			entityJson["name"] = info.name;

			auto components = nlohmann::json::array();
			for (const ComponentTypeEntry& type : m_ComponentTypes)
			{
				nlohmann::json componentJson;
				if (type.serialize(*this, info.handle, componentJson))
					components.push_back(componentJson);
			}
			entityJson["components"] = components;
			entities.push_back(entityJson);
		}

		json["entities"] = entities;
		return json;
	}

	void Scene::Deserialize(const nlohmann::json& json)
	{
		for (const EntityInfo& info : m_Entities)
			m_Registry.destroy(info.handle);
		m_Entities.clear();
		m_UpdateHandles.clear();

		m_Name = json.value("name", std::string{});

		if (json.value("version", 1) != 1)
			FZ_LOG_WARN("Scene version {} has not been tested; expected version 1", json.value("version", 1));

		if (!json.contains("entities"))
			return;

		for (const auto& entityJson : json["entities"])
			AppendEntityFromJson(entityJson, true);
	}

	// --- Prefabs -----------------------------------------------------------------

	entt::entity Scene::AppendEntityFromJson(const nlohmann::json& entityJson, bool keepUuid)
	{
		const entt::entity handle = m_Registry.create();

		UUID uuid = UUID::CreateRandom();
		if (keepUuid && entityJson.contains("uuid"))
			uuid = UUID(entityJson["uuid"].get<std::string>());

		m_Entities.push_back(EntityInfo{handle, uuid, entityJson.value("name", "")});

		if (!entityJson.contains("components"))
			return handle;

		for (const auto& componentJson : entityJson["components"])
		{
			const std::string tag = componentJson.value("type", "");
			const auto it = std::find_if(m_ComponentTypes.begin(), m_ComponentTypes.end(),
			                             [&tag](const ComponentTypeEntry& type)
			                             {
			                             return type.tag == tag;
			                             });
			if (it == m_ComponentTypes.end())
			{
				FZ_LOG_WARN("Unknown component type '{}' in scene; skipping", tag);
				continue;
			}

			it->deserialize(*this, handle, componentJson.value("properties", nlohmann::json{}));
		}

		return handle;
	}

	std::vector<Entity> Scene::InstantiatePrefab(const Prefab& prefab, const glm::vec3& offset)
	{
		std::vector<Entity> created;
		if (!prefab.IsValid())
		{
			FZ_LOG_WARN("InstantiatePrefab: '{}' is not a valid prefab", prefab.GetName());
			return created;
		}

		const nlohmann::json& entities = prefab.GetEntities();
		created.reserve(entities.size());

		for (const auto& entityJson : entities)
		{
			const Entity entity(*this, AppendEntityFromJson(entityJson, false));

			// Placement is an offset applied to every transform. The entity list
			// is flat, so there is no root entity to parent the others to.
			if (offset != glm::vec3{})
			{
				if (TransformComponent* const transform = entity.TryGetComponent<TransformComponent>())
					transform->SetPosition(transform->GetPosition() + offset);
			}

			created.push_back(entity);
		}

		return created;
	}

	bool Scene::SaveToFile(const std::filesystem::path& path) const
	{
		const std::filesystem::path resolved = FileSystem::Resolve(path);

		std::ofstream file(resolved);
		if (!file.is_open())
		{
			FZ_LOG_ERROR("Could not open '{}' for writing", resolved.string());
			return false;
		}

		file << Serialize().dump(2) << '\n';
		file.close();

		if (file.fail())
		{
			FZ_LOG_ERROR("Failed writing scene '{}'", resolved.string());
			return false;
		}
		return true;
	}

	bool Scene::LoadFromFile(const std::filesystem::path& path)
	{
		const std::filesystem::path resolved = FileSystem::Resolve(path);

		std::ifstream file(resolved);
		if (!file.is_open())
		{
			FZ_LOG_ERROR("Could not open '{}' for reading", resolved.string());
			return false;
		}

		nlohmann::json json;
		try
		{
			file >> json;
		}
		catch (const nlohmann::json::exception& exception)
		{
			FZ_LOG_ERROR("Malformed scene '{}': {}", resolved.string(), exception.what());
			return false;
		}

		Deserialize(json);
		return true;
	}

} // namespace Foundry