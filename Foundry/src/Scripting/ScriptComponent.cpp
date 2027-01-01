#include <Foundry/Scripting/ScriptComponent.h>

#include <Foundry/Core/FileSystem.h>
#include <Foundry/Core/Log.h>
#include <Foundry/Scene/Entity.h>
#include <Foundry/Scene/Scene.h>
#include <Foundry/Scripting/ScriptBindings.h>

#include <sol/sol.hpp>

namespace Foundry
{
	ScriptComponent::ScriptComponent(Scene& scene, entt::entity entity, const std::string& scriptPath)
	    : Component(scene, entity), m_ScriptPath(scriptPath)
	{
		if (!m_ScriptPath.empty())
			Load();
	}

	ScriptComponent::~ScriptComponent()
	{
		if (m_Loaded && m_State && m_OnDestroy.valid())
			m_OnDestroy(Entity(GetScene(), m_Entity));
	}

	nlohmann::json ScriptComponent::Serialize() const
	{
		nlohmann::json json;
		json["script"] = m_ScriptPath;
		return json;
	}

	void ScriptComponent::Deserialize(const nlohmann::json& json)
	{
		m_ScriptPath = json.value("script", std::string{});
		Load();
	}

	void ScriptComponent::OnUpdate(const Timestep& timestep)
	{
		if (!m_Loaded || !m_OnUpdate.valid())
			return;
		m_OnUpdate(timestep.m_Time, Entity(GetScene(), m_Entity));
	}

	void ScriptComponent::Load()
	{
		m_Bindings = &GetScene().GetScriptBindings();
		m_State = m_Bindings->GetState();

		const std::filesystem::path resolved = FileSystem::Resolve(m_ScriptPath);
		m_ScriptPath = resolved.string();

		const std::string scriptPath = m_ScriptPath;
		const sol::protected_function_result result =
		    m_State->safe_script_file(scriptPath,
		                              [scriptPath](lua_State*, sol::protected_function_result pfr)
		                              {
			                              FZ_LOG_ERROR("Lua script error in '{}'", scriptPath);
			                              return pfr;
		                              });

		if (!result.valid())
		{
			m_Loaded = false;
			return;
		}

		const sol::table globals = m_State->globals();
		if (globals["OnCreate"].get_type() == sol::type::function)
			m_OnCreate = globals["OnCreate"].get<sol::function>();
		if (globals["OnUpdate"].get_type() == sol::type::function)
			m_OnUpdate = globals["OnUpdate"].get<sol::function>();
		if (globals["OnDestroy"].get_type() == sol::type::function)
			m_OnDestroy = globals["OnDestroy"].get<sol::function>();

		m_Loaded = true;

		if (m_OnCreate.valid())
			m_OnCreate(Entity(GetScene(), m_Entity));
	}
} // namespace Foundry