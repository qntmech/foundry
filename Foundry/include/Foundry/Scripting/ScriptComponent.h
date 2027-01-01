#pragma once

#include <Foundry/Scene/Component.h>

#include <sol/sol.hpp>

#include <string>

namespace Foundry
{
	class ScriptBindings;

	// Runs a Lua script attached to an entity. The script may define:
	//   OnCreate(entity)     — called once when the component is added
	//   OnUpdate(dt, entity) — called every frame
	//   OnDestroy(entity)    — called when the entity is destroyed
	// Scripts share one Lua state per scene (ScriptBindings), which registers
	// the Entity usertype and the CreateEntity/DestroyEntity globals.
	class ScriptComponent : public Component
	{
	public:
		explicit ScriptComponent(Scene& scene, entt::entity entity, const std::string& scriptPath = {});
		~ScriptComponent() override;

		// Non-copyable (the Lua handlers belong to this component).
		ScriptComponent(const ScriptComponent&) = delete;
		ScriptComponent& operator=(const ScriptComponent&) = delete;
		ScriptComponent(ScriptComponent&&) noexcept = default;
		ScriptComponent& operator=(ScriptComponent&&) noexcept = default;

		std::string GetType() const override { return "Script"; }
		nlohmann::json Serialize() const override;
		void Deserialize(const nlohmann::json& json) override;
		void OnUpdate(const Timestep& timestep) override;

		const std::string& GetScriptPath() const { return m_ScriptPath; }

	private:
		void Load();

		ScriptBindings* m_Bindings = nullptr;
		sol::state* m_State = nullptr;
		sol::function m_OnCreate;
		sol::function m_OnUpdate;
		sol::function m_OnDestroy;
		std::string m_ScriptPath;
		bool m_Loaded = false;
	};
} // namespace Foundry