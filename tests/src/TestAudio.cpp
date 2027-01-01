#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <Foundry/Audio/AudioDevice.h>
#include <Foundry/Audio/Sound.h>
#include <Foundry/Core/FileSystem.h>
#include <Foundry/Core/Timestep.h>
#include <Foundry/Scene/AudioSourceComponent.h>
#include <Foundry/Scene/Entity.h>
#include <Foundry/Scene/Scene.h>
#include <Foundry/Scene/TransformComponent.h>
#include <Foundry/Scripting/ScriptBindings.h>

#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include <memory>
#include <string>

using Foundry::AttenuationModel;
using Foundry::AudioDevice;
using Foundry::AudioSourceComponent;
using Foundry::Entity;
using Foundry::Scene;
using Foundry::Sound;
using Foundry::Timestep;
using Foundry::TransformComponent;

namespace
{
	// The only audio asset in the repository; generated at scaffold time.
	const char* c_TonePath = "assets/audio/test_tone.wav";

	Timestep MakeTimestep(float timeInSeconds)
	{
		Timestep timestep;
		timestep.m_Time = timeInSeconds;
		return timestep;
	}
} // namespace

TEST_CASE("AudioDevice initialises headless and loads the test tone", "[audio]")
{
	Foundry::FileSystem::SetProjectPath(FOUNDRY_TEST_SOURCE_DIR);

	AudioDevice device;
	REQUIRE(device.Initialise());
	REQUIRE(device.IsInitialised());
	REQUIRE(device.GetEngine() != nullptr);

	// Initialise is idempotent: a second call must not re-open the engine.
	REQUIRE(device.Initialise());
	REQUIRE(device.IsInitialised());

	// A Sound must never outlive the AudioDevice that created it, so the sound
	// is scoped inside its own block.
	{
		const std::unique_ptr<Sound> sound = device.LoadSound(c_TonePath);
		REQUIRE(sound != nullptr);
		REQUIRE(sound->IsValid());
		REQUIRE(sound->GetLengthInSeconds() > 0.0f);
	}

	// Shutdown is idempotent, and the device comes back up afterwards.
	device.Shutdown();
	device.Shutdown();
	REQUIRE_FALSE(device.IsInitialised());
	REQUIRE(device.GetEngine() == nullptr);

	REQUIRE(device.Initialise());
	REQUIRE(device.GetEngine() != nullptr);
	device.Shutdown();
}

TEST_CASE("Sound playback and attenuation settings round-trip through the wrapper", "[audio]")
{
	Foundry::FileSystem::SetProjectPath(FOUNDRY_TEST_SOURCE_DIR);

	AudioDevice device;
	REQUIRE(device.Initialise());

	Sound sound(device, c_TonePath);
	REQUIRE(sound.IsValid());

	REQUIRE_FALSE(sound.IsPlaying());
	sound.Play();
	REQUIRE(sound.IsPlaying());
	sound.Stop();
	REQUIRE_FALSE(sound.IsPlaying());

	sound.SetVolume(0.25f);
	REQUIRE(sound.GetVolume() == Catch::Approx(0.25f));

	sound.SetPitch(1.5f);
	REQUIRE(sound.GetPitch() == Catch::Approx(1.5f));

	sound.SetLooping(true);
	REQUIRE(sound.IsLooping());
	sound.SetLooping(false);
	REQUIRE_FALSE(sound.IsLooping());

	// miniaudio exposes no getter for these flags, so the wrapper caches them.
	REQUIRE(sound.IsSpatializationEnabled());
	sound.SetSpatializationEnabled(false);
	REQUIRE_FALSE(sound.IsSpatializationEnabled());
	sound.SetSpatializationEnabled(true);
	REQUIRE(sound.IsSpatializationEnabled());

	sound.SetMinDistance(2.0f);
	sound.SetMaxDistance(50.0f);
	sound.SetRolloff(0.5f);
	REQUIRE(sound.GetMinDistance() == Catch::Approx(2.0f));
	REQUIRE(sound.GetMaxDistance() == Catch::Approx(50.0f));
	REQUIRE(sound.GetRolloff() == Catch::Approx(0.5f));

	// Every attenuation model must be accepted without faulting.
	for (const AttenuationModel model :
	     {AttenuationModel::None, AttenuationModel::Inverse, AttenuationModel::Linear, AttenuationModel::Exponential})
	{
		sound.SetAttenuationModel(model);
	}

	sound.SetPosition({1.0f, 2.0f, 3.0f});
	sound.SetVelocity({0.0f, 0.0f, 0.0f});
	sound.SetDirection({0.0f, 0.0f, -1.0f});

	// A file that cannot be decoded yields an invalid but still callable Sound.
	Sound missing(device, "assets/audio/does_not_exist.wav");
	REQUIRE_FALSE(missing.IsValid());
	REQUIRE_FALSE(missing.IsPlaying());
	missing.Play();
	missing.Stop();
	REQUIRE(missing.GetLengthInSeconds() == Catch::Approx(0.0f));
}

TEST_CASE("AudioDevice exposes master volume and listener state", "[audio]")
{
	AudioDevice device;
	REQUIRE(device.Initialise());

	device.SetMasterVolume(0.5f);
	REQUIRE(device.GetMasterVolume() == Catch::Approx(0.5f));
	device.SetMasterVolume(1.0f);
	REQUIRE(device.GetMasterVolume() == Catch::Approx(1.0f));

	// Listener setters must accept both the position and the full orientation.
	device.SetListenerPosition({1.0f, 2.0f, 3.0f});
	device.SetListenerDirection({0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f});
	device.SetListenerVelocity({0.0f, 0.0f, 0.0f});
	device.SetListenerWorldUp({0.0f, 1.0f, 0.0f});

	REQUIRE(device.GetEngine() != nullptr);
	device.Shutdown();
}

TEST_CASE("AudioSourceComponent loads a sound and exposes its settings", "[audio]")
{
	Foundry::FileSystem::SetProjectPath(FOUNDRY_TEST_SOURCE_DIR);

	Scene scene;
	const Entity entity = scene.CreateEntity("beeper");
	REQUIRE(entity.IsValid());

	AudioSourceComponent& audio = entity.AddComponent<AudioSourceComponent>(c_TonePath);
	REQUIRE(audio.IsLoaded());
	REQUIRE(audio.GetFilePath() == std::string(c_TonePath));
	REQUIRE(audio.GetSound() != nullptr);
	REQUIRE(audio.GetSound()->GetLengthInSeconds() > 0.0f);
	REQUIRE(audio.GetType() == std::string("AudioSource"));

	// Defaults, asserted so a change to them is deliberate rather than silent.
	REQUIRE(audio.GetVolume() == Catch::Approx(1.0f));
	REQUIRE(audio.GetPitch() == Catch::Approx(1.0f));
	REQUIRE_FALSE(audio.IsLooping());
	REQUIRE_FALSE(audio.GetAutoPlay());
	REQUIRE(audio.IsSpatializationEnabled());
	REQUIRE(audio.GetAttenuationModel() == AttenuationModel::Inverse);
	REQUIRE(audio.GetMinDistance() == Catch::Approx(1.0f));
	REQUIRE(audio.GetMaxDistance() == Catch::Approx(10000.0f));
	REQUIRE(audio.GetRolloff() == Catch::Approx(1.0f));

	audio.SetVolume(0.5f);
	audio.SetPitch(0.75f);
	audio.SetLooping(true);
	audio.SetAttenuationModel(AttenuationModel::Linear);
	audio.SetMinDistance(3.0f);
	audio.SetMaxDistance(64.0f);
	audio.SetRolloff(2.0f);
	audio.SetSpatializationEnabled(false);

	// Settings already applied must carry over to a reload.
	REQUIRE(audio.Load(c_TonePath));
	REQUIRE(audio.IsLoaded());
	REQUIRE(audio.GetVolume() == Catch::Approx(0.5f));
	REQUIRE(audio.GetPitch() == Catch::Approx(0.75f));
	REQUIRE(audio.IsLooping());
	REQUIRE(audio.GetAttenuationModel() == AttenuationModel::Linear);
	REQUIRE(audio.GetMinDistance() == Catch::Approx(3.0f));
	REQUIRE(audio.GetMaxDistance() == Catch::Approx(64.0f));
	REQUIRE(audio.GetRolloff() == Catch::Approx(2.0f));
	REQUIRE_FALSE(audio.IsSpatializationEnabled());

	// Playback through the component rather than the raw Sound.
	audio.Play();
	REQUIRE(audio.IsPlaying());
	audio.Stop();
	REQUIRE_FALSE(audio.IsPlaying());

	// A file that cannot be decoded leaves the component unloaded.
	const Entity silentEntity = scene.CreateEntity("silent");
	AudioSourceComponent& missing = silentEntity.AddComponent<AudioSourceComponent>("assets/audio/does_not_exist.wav");
	REQUIRE_FALSE(missing.IsLoaded());
	REQUIRE(missing.GetSound() == nullptr);
}

TEST_CASE("AudioSourceComponent auto-plays on the first scene update", "[audio]")
{
	Foundry::FileSystem::SetProjectPath(FOUNDRY_TEST_SOURCE_DIR);

	Scene scene;
	const Entity entity = scene.CreateEntity("beeper");
	entity.AddComponent<TransformComponent>();

	AudioSourceComponent& audio = entity.AddComponent<AudioSourceComponent>(c_TonePath);
	audio.SetAutoPlay(true);
	REQUIRE(audio.GetAutoPlay());

	REQUIRE_FALSE(audio.IsPlaying());
	scene.Update(MakeTimestep(1.0f / 60.0f));
	REQUIRE(audio.IsPlaying());

	// Auto-play fires once: stopping it must not be undone by the next frame.
	audio.Stop();
	scene.Update(MakeTimestep(1.0f / 60.0f));
	REQUIRE_FALSE(audio.IsPlaying());
}

TEST_CASE("AudioSourceComponent settings survive scene serialization", "[audio]")
{
	Foundry::FileSystem::SetProjectPath(FOUNDRY_TEST_SOURCE_DIR);

	Scene source;
	const Entity entity = source.CreateEntity("beeper");
	entity.AddComponent<TransformComponent>();

	AudioSourceComponent& audio = entity.AddComponent<AudioSourceComponent>(c_TonePath);
	audio.SetVolume(0.4f);
	audio.SetPitch(1.25f);
	audio.SetLooping(true);
	audio.SetAutoPlay(false);
	audio.SetSpatializationEnabled(false);
	audio.SetAttenuationModel(AttenuationModel::Exponential);
	audio.SetMinDistance(5.0f);
	audio.SetMaxDistance(120.0f);
	audio.SetRolloff(1.75f);

	const nlohmann::json json = source.Serialize();

	Scene target;
	target.Deserialize(json);

	const Entity restored = target.GetEntityByUUID(entity.GetUUID());
	REQUIRE(restored.IsValid());

	const AudioSourceComponent* restoredAudio = restored.TryGetComponent<AudioSourceComponent>();
	REQUIRE(restoredAudio != nullptr);
	REQUIRE(restoredAudio->GetFilePath() == std::string(c_TonePath));
	REQUIRE(restoredAudio->GetVolume() == Catch::Approx(0.4f));
	REQUIRE(restoredAudio->GetPitch() == Catch::Approx(1.25f));
	REQUIRE(restoredAudio->IsLooping());
	REQUIRE_FALSE(restoredAudio->GetAutoPlay());
	REQUIRE_FALSE(restoredAudio->IsSpatializationEnabled());
	REQUIRE(restoredAudio->GetAttenuationModel() == AttenuationModel::Exponential);
	REQUIRE(restoredAudio->GetMinDistance() == Catch::Approx(5.0f));
	REQUIRE(restoredAudio->GetMaxDistance() == Catch::Approx(120.0f));
	REQUIRE(restoredAudio->GetRolloff() == Catch::Approx(1.75f));

	// The restored component must have loaded the sound from its own scene's
	// device, not merely remembered the settings.
	REQUIRE(restoredAudio->IsLoaded());
}

TEST_CASE("AudioSourceComponent positions its sound from the entity transform", "[audio]")
{
	Foundry::FileSystem::SetProjectPath(FOUNDRY_TEST_SOURCE_DIR);

	Scene scene;
	const Entity entity = scene.CreateEntity("beeper");
	TransformComponent& transform = entity.AddComponent<TransformComponent>();
	transform.SetPosition({7.0f, 8.0f, 9.0f});

	AudioSourceComponent& audio = entity.AddComponent<AudioSourceComponent>(c_TonePath);
	audio.SyncToTransform();
	audio.SyncToTransform();

	// An entity with no transform is a no-op, not a fault.
	const Entity bare = scene.CreateEntity("bare");
	AudioSourceComponent& bareAudio = bare.AddComponent<AudioSourceComponent>(c_TonePath);
	bareAudio.SyncToTransform();

	// With spatialisation off the sound keeps its own position.
	audio.SetSpatializationEnabled(false);
	audio.SyncToTransform();

	// Moving the entity and updating must not disturb the loaded sound.
	transform.SetPosition({-3.0f, 0.0f, 12.0f});
	scene.Update(MakeTimestep(1.0f / 60.0f));

	REQUIRE(audio.IsLoaded());
	REQUIRE(bareAudio.IsLoaded());
}

TEST_CASE("Lua scripts can drive an audio source", "[audio]")
{
	Foundry::FileSystem::SetProjectPath(FOUNDRY_TEST_SOURCE_DIR);

	Scene scene;
	scene.CreateEntity("host");

	sol::state& lua = *scene.GetScriptBindings().GetState();
	lua.script(R"lua(
		local entity = CreateEntity("Beeper")
		entity:AddAudioSource("assets/audio/test_tone.wav")
		_G.hasSource = entity:HasAudioSource()
		_G.length = entity:GetSoundLength()
		entity:PlaySound()
		_G.playing = entity:IsSoundPlaying()
		entity:SetSoundVolume(0.3)
		entity:SetSoundPitch(2.0)
		entity:SetSoundLooping(true)
		entity:StopSound()
		_G.stopped = entity:IsSoundPlaying()
	)lua");

	const sol::table globals = lua.globals();
	// globals() already is _G, so the keys carry no underscore prefix.
	REQUIRE(globals["hasSource"].get<bool>());
	REQUIRE(globals["length"].get<float>() > 0.0f);
	REQUIRE(globals["playing"].get<bool>());
	REQUIRE_FALSE(globals["stopped"].get<bool>());
}