#include <Foundry/Scripting/ScriptBindings.h>

#include <Foundry/Core/Log.h>
#include <Foundry/Physics/PhysicsWorld.h>
#include <Foundry/Platform/Input.h>
#include <Foundry/Scene/AudioSourceComponent.h>
#include <Foundry/Scene/Entity.h>
#include <Foundry/Scene/RigidBodyComponent.h>
#include <Foundry/Scene/Scene.h>
#include <Foundry/Scene/TransformComponent.h>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <sol/sol.hpp>

#include <cctype>
#include <string>
#include <unordered_map>

namespace Foundry
{
	namespace
	{
		sol::table MakeVec3(sol::state& state, float x, float y, float z)
		{
			return state.create_table_with("x", x, "y", y, "z", z);
		}

		sol::table MakeQuat(sol::state& state, const glm::quat& value)
		{
			return state.create_table_with("x", value.x, "y", value.y, "z", value.z, "w", value.w);
		}

		// Lua scripts should not have to know GLFW's integer key constants, so
		// keys are named here. The input bindings also accept a raw GLFW number
		// for anything this table misses, which keeps it an optimisation rather
		// than a ceiling on what a script can bind.
		std::unordered_map<std::string, int> MakeKeyNames()
		{
			std::unordered_map<std::string, int> names = {
			    {"backspace", GLFW_KEY_BACKSPACE},
			    {"enter", GLFW_KEY_ENTER},
			    {"tab", GLFW_KEY_TAB},
			    {"escape", GLFW_KEY_ESCAPE},
			    {"space", GLFW_KEY_SPACE},
			    {"leftshift", GLFW_KEY_LEFT_SHIFT},
			    {"rightshift", GLFW_KEY_RIGHT_SHIFT},
			    {"leftcontrol", GLFW_KEY_LEFT_CONTROL},
			    {"rightcontrol", GLFW_KEY_RIGHT_CONTROL},
			    {"leftalt", GLFW_KEY_LEFT_ALT},
			    {"rightalt", GLFW_KEY_RIGHT_ALT},
			    {"left", GLFW_KEY_LEFT},
			    {"right", GLFW_KEY_RIGHT},
			    {"up", GLFW_KEY_UP},
			    {"down", GLFW_KEY_DOWN},
			    {"pageup", GLFW_KEY_PAGE_UP},
			    {"pagedown", GLFW_KEY_PAGE_DOWN},
			    {"home", GLFW_KEY_HOME},
			    {"end", GLFW_KEY_END},
			    {"insert", GLFW_KEY_INSERT},
			    {"delete", GLFW_KEY_DELETE},
			};

			// Letters and digits are contiguous in GLFW's enum, so they are
			// generated rather than listed.
			for (int letter = 0; letter < 26; ++letter)
				names[std::string(1, static_cast<char>('a' + letter))] = GLFW_KEY_A + letter;
			for (int digit = 0; digit < 10; ++digit)
				names[std::string(1, static_cast<char>('0' + digit))] = GLFW_KEY_0 + digit;

			return names;
		}

		const std::unordered_map<std::string, int> s_KeyNames = MakeKeyNames();

		// Accepts a key name or a raw GLFW number. An unrecognised name resolves
		// to -1, which Input reads as "no such key" rather than throwing, so a
		// typo in a script costs a dead key instead of a crash.
		int ResolveKey(const sol::object& key)
		{
			if (key.is<int>())
				return key.as<int>();

			if (!key.is<std::string>())
				return -1;

			const std::string name = key.as<std::string>();

			std::string lowered = name;
			std::transform(lowered.begin(), lowered.end(), lowered.begin(),
			               [](unsigned char character)
			               {
				               return static_cast<char>(std::tolower(character));
			               });

			const auto it = s_KeyNames.find(lowered);
			if (it != s_KeyNames.end())
				return it->second;

			FZ_LOG_WARN("Unknown key name '{}' in an input binding", name);
			return -1;
		}
	} // namespace

	ScriptBindings::ScriptBindings(Scene& scene) : m_Scene(&scene)
	{
		m_State.open_libraries(sol::lib::base, sol::lib::math, sol::lib::string, sol::lib::table);
		RegisterEntity();
		RegisterFunctions();
	}

	ScriptBindings::~ScriptBindings() = default;

	void ScriptBindings::RegisterEntity()
	{
		m_State.new_usertype<Entity>(
		    "Entity", "GetName", &Entity::GetName, "SetName", &Entity::SetName, "IsValid", &Entity::IsValid, "HasTransform",
		    [](const Entity& entity)
		    {
			    return entity.HasComponent<TransformComponent>();
		    },
		    "HasRigidBody",
		    [](const Entity& entity)
		    {
			    return entity.HasComponent<RigidBodyComponent>();
		    },
		    "GetPosition",
		    [this](const Entity& entity) -> sol::table
		    {
			    if (const auto* transform = entity.TryGetComponent<TransformComponent>())
				    return MakeVec3(m_State, transform->GetPosition().x, transform->GetPosition().y,
				                    transform->GetPosition().z);
			    return MakeVec3(m_State, 0.0f, 0.0f, 0.0f);
		    },
		    "SetPosition",
		    [](const Entity& entity, float x, float y, float z)
		    {
			    const glm::vec3 position(x, y, z);
			    if (auto* transform = entity.TryGetComponent<TransformComponent>())
				    transform->SetPosition(position);
			    if (auto* body = entity.TryGetComponent<RigidBodyComponent>())
				    body->SetPosition(position);
		    },
		    "GetRotation",
		    [this](const Entity& entity) -> sol::table
		    {
			    if (const auto* transform = entity.TryGetComponent<TransformComponent>())
				    return MakeQuat(m_State, transform->GetRotation());
			    return MakeQuat(m_State, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
		    },
		    "SetRotation",
		    [](const Entity& entity, float x, float y, float z, float w)
		    {
			    const glm::quat rotation(w, x, y, z);
			    if (auto* transform = entity.TryGetComponent<TransformComponent>())
				    transform->SetRotation(rotation);
			    if (auto* body = entity.TryGetComponent<RigidBodyComponent>())
				    body->SetRotation(rotation);
		    },
		    "GetScale",
		    [this](const Entity& entity) -> sol::table
		    {
			    if (const auto* transform = entity.TryGetComponent<TransformComponent>())
				    return MakeVec3(m_State, transform->GetScale().x, transform->GetScale().y, transform->GetScale().z);
			    return MakeVec3(m_State, 1.0f, 1.0f, 1.0f);
		    },
		    "SetScale",
		    [](const Entity& entity, float x, float y, float z)
		    {
			    if (auto* transform = entity.TryGetComponent<TransformComponent>())
				    transform->SetScale(glm::vec3(x, y, z));
		    },
		    "AddRigidBody",
		    [](const Entity& entity, const std::string& shape, float a, float b, float c)
		    {
			    RigidBodyComponent::ShapeType shapeType = RigidBodyComponent::ShapeType::Box;
			    if (shape == "Sphere")
				    shapeType = RigidBodyComponent::ShapeType::Sphere;
			    else if (shape == "Capsule")
				    shapeType = RigidBodyComponent::ShapeType::Capsule;
			    entity.AddComponent<RigidBodyComponent>(shapeType, a, b, c);
		    },
		    "GetVelocity",
		    [this](const Entity& entity) -> sol::table
		    {
			    if (const auto* body = entity.TryGetComponent<RigidBodyComponent>())
				    return MakeVec3(m_State, body->GetLinearVelocity().x, body->GetLinearVelocity().y,
				                    body->GetLinearVelocity().z);
			    return MakeVec3(m_State, 0.0f, 0.0f, 0.0f);
		    },
		    "SetVelocity",
		    [](const Entity& entity, float x, float y, float z)
		    {
			    if (auto* body = entity.TryGetComponent<RigidBodyComponent>())
				    body->SetLinearVelocity(glm::vec3(x, y, z));
		    },
		    "ApplyForce",
		    [](const Entity& entity, float x, float y, float z)
		    {
			    if (auto* body = entity.TryGetComponent<RigidBodyComponent>())
				    body->AddForce(glm::vec3(x, y, z));
		    },
		    "ApplyImpulse",
		    [](const Entity& entity, float x, float y, float z)
		    {
			    if (auto* body = entity.TryGetComponent<RigidBodyComponent>())
				    body->AddImpulse(glm::vec3(x, y, z));
		    },
		    "SetMass",
		    [](const Entity& entity, float mass)
		    {
			    if (auto* body = entity.TryGetComponent<RigidBodyComponent>())
				    body->SetMass(mass);
		    },
		    "SetKinematic",
		    [](const Entity& entity, bool kinematic)
		    {
			    if (auto* body = entity.TryGetComponent<RigidBodyComponent>())
				    body->SetMotionType(kinematic ? JPH::EMotionType::Kinematic : JPH::EMotionType::Dynamic);
		    },
		    "SetStatic",
		    [](const Entity& entity, bool staticBody)
		    {
			    if (auto* body = entity.TryGetComponent<RigidBodyComponent>())
				    body->SetMotionType(staticBody ? JPH::EMotionType::Static : JPH::EMotionType::Dynamic);
		    },
		    // --- Audio ----------------------------------------------------
		    "AddAudioSource",
		    [](const Entity& entity, const std::string& filePath)
		    {
			    entity.AddComponent<AudioSourceComponent>(filePath);
		    },
		    "HasAudioSource",
		    [](const Entity& entity)
		    {
			    return entity.HasComponent<AudioSourceComponent>();
		    },
		    "PlaySound",
		    [](const Entity& entity)
		    {
			    if (auto* audio = entity.TryGetComponent<AudioSourceComponent>())
				    audio->Play();
		    },
		    "StopSound",
		    [](const Entity& entity)
		    {
			    if (auto* audio = entity.TryGetComponent<AudioSourceComponent>())
				    audio->Stop();
		    },
		    "IsSoundPlaying",
		    [](const Entity& entity)
		    {
			    const auto* audio = entity.TryGetComponent<AudioSourceComponent>();
			    return audio != nullptr && audio->IsPlaying();
		    },
		    "GetSoundLength",
		    [](const Entity& entity) -> float
		    {
			    const auto* audio = entity.TryGetComponent<AudioSourceComponent>();
			    if (audio == nullptr || audio->GetSound() == nullptr)
				    return 0.0f;
			    return audio->GetSound()->GetLengthInSeconds();
		    },
		    "SetSoundVolume",
		    [](const Entity& entity, float volume)
		    {
			    if (auto* audio = entity.TryGetComponent<AudioSourceComponent>())
				    audio->SetVolume(volume);
		    },
		    "SetSoundPitch",
		    [](const Entity& entity, float pitch)
		    {
			    if (auto* audio = entity.TryGetComponent<AudioSourceComponent>())
				    audio->SetPitch(pitch);
		    },
		    "SetSoundLooping",
		    [](const Entity& entity, bool looping)
		    {
			    if (auto* audio = entity.TryGetComponent<AudioSourceComponent>())
				    audio->SetLooping(looping);
		    });
	}

	void ScriptBindings::RegisterFunctions()
	{
		m_State.set_function("CreateEntity",
		                     [this](const std::string& name)
		                     {
			                     Entity entity = m_Scene->CreateEntity(name);

			                     // Scene::CreateEntity deliberately adds no components, which
			                     // is right for the editor and the scene loader - both add what
			                     // they need. From Lua it is wrong: an entity with no transform
			                     // makes SetPosition/SetRotation/SetScale silently no-op and
			                     // GetPosition report the origin, so every script-created entity
			                     // looked broken. The editor's CreateEntity has the same guard.
			                     entity.AddComponent<TransformComponent>();

			                     return entity;
		                     });
		m_State.set_function("DestroyEntity",
		                     [this](const Entity& entity)
		                     {
			                     m_Scene->DestroyEntity(entity);
		                     });

		// Keyboard state, by name or by raw GLFW number. Input is static and
		// refreshed once per frame by Application::Update, so these read the
		// frame the script is running in.
		m_State.set_function("IsKeyDown",
		                     [](const sol::object& key)
		                     {
			                     return Input::IsKeyDown(ResolveKey(key));
		                     });
		m_State.set_function("IsKeyPressed",
		                     [](const sol::object& key)
		                     {
			                     return Input::IsKeyPressed(ResolveKey(key));
		                     });
		m_State.set_function("IsKeyReleased",
		                     [](const sol::object& key)
		                     {
			                     return Input::IsKeyReleased(ResolveKey(key));
		                     });
	}
} // namespace Foundry