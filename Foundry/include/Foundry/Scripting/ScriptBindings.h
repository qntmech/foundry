#pragma once

#include <sol/sol.hpp>

namespace Foundry
{
	class Scene;

	// Owns the Lua state shared by every ScriptComponent in a scene and
	// registers the engine API that scripts see: the Entity usertype
	// (name, transform, rigid body) and the CreateEntity/DestroyEntity globals.
	class ScriptBindings
	{
	public:
		explicit ScriptBindings(Scene& scene);
		~ScriptBindings();

		// Non-copyable (the Lua state owns script functions).
		ScriptBindings(const ScriptBindings&) = delete;
		ScriptBindings& operator=(const ScriptBindings&) = delete;

		sol::state* GetState() { return &m_State; }

	private:
		void RegisterEntity();
		void RegisterFunctions();

		Scene* m_Scene;
		sol::state m_State;
	};
} // namespace Foundry