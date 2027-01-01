#include <Foundry/Scene/AudioSourceComponent.h>

#include <Foundry/Audio/AudioDevice.h>
#include <Foundry/Core/FileSystem.h>
#include <Foundry/Core/Log.h>
#include <Foundry/Scene/Scene.h>
#include <Foundry/Scene/TransformComponent.h>

namespace
{
	// Stable tags for the attenuation models: saved scenes outlive the enum,
	// so the names on disk are part of the format.
	const char* AttenuationModelName(Foundry::AttenuationModel model)
	{
		switch (model)
		{
			case Foundry::AttenuationModel::None:
				return "None";
			case Foundry::AttenuationModel::Linear:
				return "Linear";
			case Foundry::AttenuationModel::Exponential:
				return "Exponential";
			case Foundry::AttenuationModel::Inverse:
				break;
		}
		return "Inverse";
	}

	Foundry::AttenuationModel AttenuationModelFromName(const std::string& name)
	{
		if (name == "None")
			return Foundry::AttenuationModel::None;
		if (name == "Linear")
			return Foundry::AttenuationModel::Linear;
		if (name == "Exponential")
			return Foundry::AttenuationModel::Exponential;
		return Foundry::AttenuationModel::Inverse;
	}
} // namespace

namespace Foundry
{
	AudioSourceComponent::AudioSourceComponent(Scene& scene, entt::entity entity, const std::string& filePath)
	    : Component(scene, entity)
	{
		if (!filePath.empty())
			Load(filePath);
	}

	AudioSourceComponent::~AudioSourceComponent() = default;

	bool AudioSourceComponent::Load(const std::string& filePath)
	{
		m_FilePath = filePath;
		m_Sound.reset();
		m_AutoPlayPending = false;

		if (m_FilePath.empty())
			return false;

		// The device is created lazily and idempotently, so the first sound in a
		// scene pays for the audio backend and later ones do not.
		AudioDevice& audioDevice = GetScene().GetAudioDevice();
		if (!audioDevice.Initialise())
		{
			FZ_LOG_ERROR("AudioSource: no audio device for '{}'", m_FilePath);
			return false;
		}

		m_Sound = audioDevice.LoadSound(m_FilePath);
		if (!m_Sound)
		{
			FZ_LOG_ERROR("AudioSource: could not load '{}'", m_FilePath);
			return false;
		}

		// Settings are cached on the component, so they are pushed onto every
		// freshly loaded sound rather than read back from miniaudio.
		ApplySettings();

		if (m_AutoPlay)
			m_AutoPlayPending = true;

		return true;
	}

	void AudioSourceComponent::ApplySettings()
	{
		if (!m_Sound)
			return;

		m_Sound->SetVolume(m_Volume);
		m_Sound->SetPitch(m_Pitch);
		m_Sound->SetLooping(m_Looping);
		m_Sound->SetSpatializationEnabled(m_SpatializationEnabled);
		m_Sound->SetAttenuationModel(m_AttenuationModel);
		m_Sound->SetMinDistance(m_MinDistance);
		m_Sound->SetMaxDistance(m_MaxDistance);
		m_Sound->SetRolloff(m_Rolloff);
	}

	// --- Playback -----------------------------------------------------------

	void AudioSourceComponent::Play()
	{
		if (m_Sound)
			m_Sound->Play();
	}

	void AudioSourceComponent::Stop()
	{
		if (m_Sound)
			m_Sound->Stop();
	}

	bool AudioSourceComponent::IsPlaying() const
	{
		return m_Sound != nullptr && m_Sound->IsPlaying();
	}

	void AudioSourceComponent::SetLooping(bool looping)
	{
		m_Looping = looping;
		if (m_Sound)
			m_Sound->SetLooping(m_Looping);
	}

	void AudioSourceComponent::SetAutoPlay(bool autoPlay)
	{
		m_AutoPlay = autoPlay;
		// Arming auto-play on an already loaded sound defers playback to the
		// next frame, matching what loading with auto-play on would do.
		m_AutoPlayPending = autoPlay && m_Sound != nullptr;
	}

	// --- Settings -----------------------------------------------------------

	void AudioSourceComponent::SetVolume(float volume)
	{
		m_Volume = volume;
		if (m_Sound)
			m_Sound->SetVolume(m_Volume);
	}

	void AudioSourceComponent::SetPitch(float pitch)
	{
		m_Pitch = pitch;
		if (m_Sound)
			m_Sound->SetPitch(m_Pitch);
	}

	void AudioSourceComponent::SetSpatializationEnabled(bool enabled)
	{
		m_SpatializationEnabled = enabled;
		if (m_Sound)
			m_Sound->SetSpatializationEnabled(m_SpatializationEnabled);
	}

	void AudioSourceComponent::SetAttenuationModel(AttenuationModel model)
	{
		m_AttenuationModel = model;
		if (m_Sound)
			m_Sound->SetAttenuationModel(m_AttenuationModel);
	}

	void AudioSourceComponent::SetMinDistance(float distance)
	{
		m_MinDistance = distance;
		if (m_Sound)
			m_Sound->SetMinDistance(m_MinDistance);
	}

	void AudioSourceComponent::SetMaxDistance(float distance)
	{
		m_MaxDistance = distance;
		if (m_Sound)
			m_Sound->SetMaxDistance(m_MaxDistance);
	}

	void AudioSourceComponent::SetRolloff(float rolloff)
	{
		m_Rolloff = rolloff;
		if (m_Sound)
			m_Sound->SetRolloff(m_Rolloff);
	}

	void AudioSourceComponent::SyncToTransform()
	{
		if (!m_SpatializationEnabled || !m_Sound)
			return;

		const auto* transform = GetScene().GetRegistry().try_get<TransformComponent>(m_Entity);
		if (!transform)
			return;

		m_Sound->SetPosition(transform->GetPosition());
	}

	// --- Update -------------------------------------------------------------

	void AudioSourceComponent::OnUpdate(const Timestep&)
	{
		if (m_AutoPlayPending)
		{
			m_AutoPlayPending = false;
			Play();
		}

		SyncToTransform();
	}

	// --- Serialization ------------------------------------------------------

	nlohmann::json AudioSourceComponent::Serialize() const
	{
		nlohmann::json json;
		json["filePath"] = m_FilePath;
		json["volume"] = m_Volume;
		json["pitch"] = m_Pitch;
		json["looping"] = m_Looping;
		json["autoPlay"] = m_AutoPlay;
		json["spatialization"] = m_SpatializationEnabled;
		json["attenuationModel"] = AttenuationModelName(m_AttenuationModel);
		json["minDistance"] = m_MinDistance;
		json["maxDistance"] = m_MaxDistance;
		json["rolloff"] = m_Rolloff;
		return json;
	}

	void AudioSourceComponent::Deserialize(const nlohmann::json& json)
	{
		// Cached first, then loaded: Load() pushes the cache onto the new sound,
		// so a round trip through a file restores the settings exactly.
		m_Volume = json.value("volume", 1.0f);
		m_Pitch = json.value("pitch", 1.0f);
		m_Looping = json.value("looping", false);
		m_AutoPlay = json.value("autoPlay", false);
		m_SpatializationEnabled = json.value("spatialization", true);
		m_AttenuationModel = AttenuationModelFromName(json.value("attenuationModel", std::string{"Inverse"}));
		m_MinDistance = json.value("minDistance", 1.0f);
		m_MaxDistance = json.value("maxDistance", 10000.0f);
		m_Rolloff = json.value("rolloff", 1.0f);

		const std::string filePath = json.value("filePath", std::string{});
		if (!filePath.empty())
			Load(filePath);
	}
} // namespace Foundry