#include <Foundry/Audio/AudioDevice.h>

#include <Foundry/Audio/Sound.h>
#include <Foundry/Core/FileSystem.h>
#include <Foundry/Core/Log.h>

// miniaudio is a single-header library: exactly one translation unit in the
// engine defines the implementation. This is it, because the engine created
// here is the root every sound hangs off.
#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

#include <glm/glm.hpp>

namespace Foundry
{
	struct AudioDevice::Impl
	{
		ma_engine m_Engine{};
		bool m_Initialised = false;
		float m_MasterVolume = 1.0f;
	};

	AudioDevice::AudioDevice() : m_Impl(std::make_unique<Impl>()) {}

	AudioDevice::~AudioDevice()
	{
		Shutdown();
	}

	bool AudioDevice::Initialise()
	{
		if (m_Impl->m_Initialised)
			return true;

		ma_engine_config config = ma_engine_config_init();
		config.listenerCount = c_ListenerIndex + 1;

		// miniaudio enumerates ma_backend_null last, so this succeeds on a
		// machine with no audio hardware instead of failing outright.
		const ma_result result = ma_engine_init(&config, &m_Impl->m_Engine);
		if (result != MA_SUCCESS)
		{
			FZ_LOG_ERROR("AudioDevice: ma_engine_init failed");
			return false;
		}

		m_Impl->m_Initialised = true;
		ma_engine_set_volume(&m_Impl->m_Engine, m_Impl->m_MasterVolume);
		return true;
	}

	void AudioDevice::Shutdown()
	{
		if (!m_Impl->m_Initialised)
			return;

		ma_engine_uninit(&m_Impl->m_Engine);
		m_Impl->m_Initialised = false;
	}

	bool AudioDevice::IsInitialised() const
	{
		return m_Impl->m_Initialised;
	}

	ma_engine* AudioDevice::GetEngine()
	{
		return m_Impl->m_Initialised ? &m_Impl->m_Engine : nullptr;
	}

	void AudioDevice::SetMasterVolume(float volume)
	{
		m_Impl->m_MasterVolume = volume;
		if (m_Impl->m_Initialised)
			ma_engine_set_volume(&m_Impl->m_Engine, volume);
	}

	float AudioDevice::GetMasterVolume() const
	{
		return m_Impl->m_MasterVolume;
	}

	void AudioDevice::SetListenerPosition(const glm::vec3& position)
	{
		if (!m_Impl->m_Initialised)
			return;

		ma_engine_listener_set_position(&m_Impl->m_Engine, c_ListenerIndex, position.x, position.y, position.z);
	}

	void AudioDevice::SetListenerDirection(const glm::vec3& forward, const glm::vec3& up)
	{
		if (!m_Impl->m_Initialised)
			return;

		ma_engine_listener_set_direction(&m_Impl->m_Engine, c_ListenerIndex, forward.x, forward.y, forward.z);
		ma_engine_listener_set_world_up(&m_Impl->m_Engine, c_ListenerIndex, up.x, up.y, up.z);
	}

	void AudioDevice::SetListenerVelocity(const glm::vec3& velocity)
	{
		if (!m_Impl->m_Initialised)
			return;

		ma_engine_listener_set_velocity(&m_Impl->m_Engine, c_ListenerIndex, velocity.x, velocity.y, velocity.z);
	}

	void AudioDevice::SetListenerWorldUp(const glm::vec3& worldUp)
	{
		if (!m_Impl->m_Initialised)
			return;

		ma_engine_listener_set_world_up(&m_Impl->m_Engine, c_ListenerIndex, worldUp.x, worldUp.y, worldUp.z);
	}

	std::unique_ptr<Sound> AudioDevice::LoadSound(const std::filesystem::path& filePath, bool streaming)
	{
		if (!Initialise())
			return nullptr;

		std::unique_ptr<Sound> sound = std::make_unique<Sound>(*this, filePath, streaming);
		if (!sound->IsValid())
			return nullptr;
		return sound;
	}
} // namespace Foundry