#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <memory>

// miniaudio's engine is opaque here: consumers of this header only ever hold
// a pointer to it, so the 4 MB single header never has to be included.
struct ma_engine;

namespace Foundry
{
	class Sound;

	// Owns the miniaudio engine for a scene: the playback device, the master
	// volume and the listener that 3D sounds are positioned against.
	//
	// The engine is created lazily by Initialise() rather than by the
	// constructor, because opening a device is expensive and most scenes never
	// play a sound at all. Shutdown() is called by the destructor.
	//
	// A scene owns one AudioDevice, mirroring how it owns a PhysicsWorld.
	// miniaudio enumerates the null backend last, so Initialise() succeeds on
	// machines with no audio hardware (headless CI) instead of failing.
	class AudioDevice
	{
	public:
		AudioDevice();
		~AudioDevice();

		AudioDevice(const AudioDevice&) = delete;
		AudioDevice& operator=(const AudioDevice&) = delete;
		AudioDevice(AudioDevice&&) = delete;
		AudioDevice& operator=(AudioDevice&&) = delete;

		// Creates the playback device. Idempotent: a second call is a no-op
		// that returns the same result. Returns false when no backend, not
		// even the null one, could be opened.
		bool Initialise();

		// Tears the engine down. Idempotent.
		void Shutdown();

		bool IsInitialised() const;

		// Null until Initialise() succeeds. Sounds are created against this
		// engine and must not outlive it.
		ma_engine* GetEngine();

		// Master volume in the range [0, 1]; scales every sound.
		void SetMasterVolume(float volume);
		float GetMasterVolume() const;

		// --- Listener -------------------------------------------------------
		// The listener is the player's ear. All positions handed to Sound are
		// world space and are attenuated relative to it.

		void SetListenerPosition(const glm::vec3& position);
		void SetListenerDirection(const glm::vec3& forward, const glm::vec3& up);
		void SetListenerVelocity(const glm::vec3& velocity);
		void SetListenerWorldUp(const glm::vec3& worldUp);

		// --- Sounds ---------------------------------------------------------

		// Loads `filePath` (resolved through FileSystem, so project-relative
		// paths work) and returns a sound the caller owns. Returns nullptr
		// when the file cannot be decoded.
		//
		// Non-streaming sounds are decoded into memory up front, which makes
		// their length known immediately; streaming sounds read from disk as
		// they play and suit long music tracks.
		std::unique_ptr<Sound> LoadSound(const std::filesystem::path& filePath, bool streaming = false);

		static constexpr uint32_t c_ListenerIndex = 0;
		static constexpr uint32_t c_MaxListeners = 4; // MA_ENGINE_MAX_LISTENERS

	private:
		struct Impl;
		std::unique_ptr<Impl> m_Impl;
	};
} // namespace Foundry