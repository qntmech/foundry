#include <Foundry/Audio/Sound.h>

#include <Foundry/Audio/AudioDevice.h>
#include <Foundry/Core/FileSystem.h>
#include <Foundry/Core/Log.h>

#include <miniaudio.h>

#include <glm/gtc/constants.hpp>

namespace
{
	ma_attenuation_model ToMiniaudio(Foundry::AttenuationModel model)
	{
		switch (model)
		{
			case Foundry::AttenuationModel::None:
				return ma_attenuation_model_none;
			case Foundry::AttenuationModel::Linear:
				return ma_attenuation_model_linear;
			case Foundry::AttenuationModel::Exponential:
				return ma_attenuation_model_exponential;
			case Foundry::AttenuationModel::Inverse:
				break;
		}
		return ma_attenuation_model_inverse;
	}
} // namespace

namespace Foundry
{
	struct Sound::Impl
	{
		ma_sound m_Sound{};
		bool m_Valid = false;

		// miniaudio exposes no getter for these flags, so the wrapper remembers
		// what it set.
		bool m_Looping = false;
		bool m_SpatializationEnabled = true;
	};

	Sound::Sound(AudioDevice& device, const std::filesystem::path& filePath, bool streaming) : m_Impl(std::make_unique<Impl>())
	{
		ma_engine* engine = device.GetEngine();
		if (engine == nullptr)
		{
			FZ_LOG_ERROR("Sound: no audio engine to load against");
			return;
		}

		// Resolve through FileSystem so project-relative paths work; the
		// caller keeps owning the unresolved path for serialization.
		const std::string resolvedPath = FileSystem::Resolve(filePath).string();

		const ma_uint32 flags = streaming ? MA_SOUND_FLAG_STREAM : MA_SOUND_FLAG_DECODE;
		const ma_result result =
		    ma_sound_init_from_file(engine, resolvedPath.c_str(), flags, nullptr, nullptr, &m_Impl->m_Sound);
		if (result != MA_SUCCESS)
		{
			FZ_LOG_ERROR("Sound: could not load '{}'", resolvedPath);
			return;
		}

		m_Impl->m_Valid = true;
	}

	Sound::~Sound()
	{
		if (m_Impl->m_Valid)
			ma_sound_uninit(&m_Impl->m_Sound);
	}

	// The ma_sound lives inside the heap-allocated Impl, so moving a Sound
	// transfers the pointer and never relocates the struct miniaudio holds
	// internal references into.
	Sound::Sound(Sound&&) noexcept = default;
	Sound& Sound::operator=(Sound&&) noexcept = default;

	bool Sound::IsValid() const
	{
		return m_Impl->m_Valid;
	}

	void Sound::Play()
	{
		if (m_Impl->m_Valid)
			ma_sound_start(&m_Impl->m_Sound);
	}

	void Sound::Stop()
	{
		if (m_Impl->m_Valid)
			ma_sound_stop(&m_Impl->m_Sound);
	}

	bool Sound::IsPlaying() const
	{
		return m_Impl->m_Valid && ma_sound_is_playing(&m_Impl->m_Sound) == MA_TRUE;
	}

	float Sound::GetLengthInSeconds() const
	{
		if (!m_Impl->m_Valid)
			return 0.0f;

		float lengthInSeconds = 0.0f;
		ma_sound_get_length_in_seconds(&m_Impl->m_Sound, &lengthInSeconds);
		return lengthInSeconds;
	}

	void Sound::SetVolume(float volume)
	{
		if (m_Impl->m_Valid)
			ma_sound_set_volume(&m_Impl->m_Sound, volume);
	}

	float Sound::GetVolume() const
	{
		return m_Impl->m_Valid ? ma_sound_get_volume(&m_Impl->m_Sound) : 0.0f;
	}

	void Sound::SetPitch(float pitch)
	{
		if (m_Impl->m_Valid)
			ma_sound_set_pitch(&m_Impl->m_Sound, pitch);
	}

	float Sound::GetPitch() const
	{
		return m_Impl->m_Valid ? ma_sound_get_pitch(&m_Impl->m_Sound) : 0.0f;
	}

	void Sound::SetLooping(bool looping)
	{
		m_Impl->m_Looping = looping;
		if (m_Impl->m_Valid)
			ma_sound_set_looping(&m_Impl->m_Sound, looping ? MA_TRUE : MA_FALSE);
	}

	bool Sound::IsLooping() const
	{
		return m_Impl->m_Looping;
	}

	void Sound::SetPosition(const glm::vec3& position)
	{
		if (m_Impl->m_Valid)
			ma_sound_set_position(&m_Impl->m_Sound, position.x, position.y, position.z);
	}

	void Sound::SetVelocity(const glm::vec3& velocity)
	{
		if (m_Impl->m_Valid)
			ma_sound_set_velocity(&m_Impl->m_Sound, velocity.x, velocity.y, velocity.z);
	}

	void Sound::SetDirection(const glm::vec3& direction)
	{
		if (m_Impl->m_Valid)
			ma_sound_set_direction(&m_Impl->m_Sound, direction.x, direction.y, direction.z);
	}

	void Sound::SetSpatializationEnabled(bool enabled)
	{
		m_Impl->m_SpatializationEnabled = enabled;
		if (m_Impl->m_Valid)
			ma_sound_set_spatialization_enabled(&m_Impl->m_Sound, enabled ? MA_TRUE : MA_FALSE);
	}

	bool Sound::IsSpatializationEnabled() const
	{
		return m_Impl->m_SpatializationEnabled;
	}

	void Sound::SetAttenuationModel(AttenuationModel model)
	{
		if (m_Impl->m_Valid)
			ma_sound_set_attenuation_model(&m_Impl->m_Sound, ToMiniaudio(model));
	}

	void Sound::SetMinDistance(float distance)
	{
		if (m_Impl->m_Valid)
			ma_sound_set_min_distance(&m_Impl->m_Sound, distance);
	}

	float Sound::GetMinDistance() const
	{
		return m_Impl->m_Valid ? ma_sound_get_min_distance(&m_Impl->m_Sound) : 0.0f;
	}

	void Sound::SetMaxDistance(float distance)
	{
		if (m_Impl->m_Valid)
			ma_sound_set_max_distance(&m_Impl->m_Sound, distance);
	}

	float Sound::GetMaxDistance() const
	{
		return m_Impl->m_Valid ? ma_sound_get_max_distance(&m_Impl->m_Sound) : 0.0f;
	}

	void Sound::SetRolloff(float rolloff)
	{
		if (m_Impl->m_Valid)
			ma_sound_set_rolloff(&m_Impl->m_Sound, rolloff);
	}

	float Sound::GetRolloff() const
	{
		return m_Impl->m_Valid ? ma_sound_get_rolloff(&m_Impl->m_Sound) : 0.0f;
	}

	void Sound::SetCone(float innerAngleInDegrees, float outerAngleInDegrees, float outerGain)
	{
		if (!m_Impl->m_Valid)
			return;

		ma_sound_set_cone(&m_Impl->m_Sound, glm::radians(innerAngleInDegrees), glm::radians(outerAngleInDegrees), outerGain);
	}

	ma_sound* Sound::GetRawSound()
	{
		return m_Impl->m_Valid ? &m_Impl->m_Sound : nullptr;
	}
} // namespace Foundry