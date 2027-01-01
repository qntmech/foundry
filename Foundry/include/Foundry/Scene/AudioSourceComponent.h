#pragma once

#include <Foundry/Audio/Sound.h>
#include <Foundry/Scene/Component.h>

#include <nlohmann/json.hpp>

#include <memory>
#include <string>

namespace Foundry
{
	// An entity's audio source: loads a sound file, plays it, and keeps its
	// position in sync with the entity's TransformComponent every frame.
	//
	// The component owns the settings (volume, pitch, looping, spatialisation)
	// and the loaded Sound. Settings are cached here rather than read back from
	// miniaudio so that a scene still round-trips through serialization on a
	// machine where the audio device never came up.
	//
	// Constructible from (Scene&, entt::entity) alone, which is what
	// Scene::RegisterComponentType's deserializer requires; the file path
	// arrives through Deserialize() instead.
	class AudioSourceComponent : public Component
	{
	public:
		explicit AudioSourceComponent(Scene& scene, entt::entity entity, const std::string& filePath = {});
		~AudioSourceComponent() override;

		// Non-copyable: two components must not share one ma_sound.
		AudioSourceComponent(const AudioSourceComponent&) = delete;
		AudioSourceComponent& operator=(const AudioSourceComponent&) = delete;

		// EnTT relocates components during pool operations. Every member here is
		// trivially movable and the Sound travels behind its unique_ptr, so the
		// ma_sound itself never relocates.
		AudioSourceComponent(AudioSourceComponent&&) noexcept = default;
		AudioSourceComponent& operator=(AudioSourceComponent&&) noexcept = default;

		std::string GetType() const override { return "AudioSource"; }

		nlohmann::json Serialize() const override;
		void Deserialize(const nlohmann::json& json) override;

		// Plays the sound on the first update after it loads when auto-play is
		// on, then keeps the sound positioned at the entity's transform.
		void OnUpdate(const Timestep& timestep) override;

		// --- Loading --------------------------------------------------------

		// Loads (or reloads) the sound at `filePath`, resolving it through
		// FileSystem. Returns false when the file cannot be decoded. Settings
		// already applied to the component carry over to the new sound.
		bool Load(const std::string& filePath);

		const std::string& GetFilePath() const { return m_FilePath; }

		// Null until a sound has loaded successfully.
		Sound* GetSound() const { return m_Sound.get(); }
		bool IsLoaded() const { return m_Sound != nullptr; }

		// --- Playback -------------------------------------------------------

		void Play();
		void Stop();
		bool IsPlaying() const;

		void SetLooping(bool looping);
		bool IsLooping() const { return m_Looping; }

		// Plays the sound once, on the first Scene::Update after it loads.
		void SetAutoPlay(bool autoPlay);
		bool GetAutoPlay() const { return m_AutoPlay; }

		// --- Settings -------------------------------------------------------

		void SetVolume(float volume);
		float GetVolume() const { return m_Volume; }

		void SetPitch(float pitch);
		float GetPitch() const { return m_Pitch; }

		void SetSpatializationEnabled(bool enabled);
		bool IsSpatializationEnabled() const { return m_SpatializationEnabled; }

		void SetAttenuationModel(AttenuationModel model);
		AttenuationModel GetAttenuationModel() const { return m_AttenuationModel; }

		void SetMinDistance(float distance);
		float GetMinDistance() const { return m_MinDistance; }

		void SetMaxDistance(float distance);
		float GetMaxDistance() const { return m_MaxDistance; }

		void SetRolloff(float rolloff);
		float GetRolloff() const { return m_Rolloff; }

		// Copies the entity's TransformComponent position onto the sound.
		// No-op when the entity has no transform or spatialisation is off.
		void SyncToTransform();

	private:
		// Applies every cached setting to the loaded sound. Called by Load().
		void ApplySettings();

		std::unique_ptr<Sound> m_Sound;
		std::string m_FilePath;

		float m_Volume = 1.0f;
		float m_Pitch = 1.0f;
		bool m_Looping = false;
		bool m_AutoPlay = false;
		bool m_AutoPlayPending = false;
		bool m_SpatializationEnabled = true;
		AttenuationModel m_AttenuationModel = AttenuationModel::Inverse;
		float m_MinDistance = 1.0f;
		float m_MaxDistance = 10000.0f;
		float m_Rolloff = 1.0f;
	};
} // namespace Foundry