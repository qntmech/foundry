#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <filesystem>
#include <memory>

// miniaudio's sound is opaque here for the same reason ma_engine is in
// AudioDevice.h: GetRawSound() hands out a pointer, never a copy.
struct ma_sound;

namespace Foundry
{
	class AudioDevice;

	// Distance attenuation curve, mirroring miniaudio's models.
	enum class AttenuationModel : uint8_t
	{
		None,       // No attenuation and no spatialisation.
		Inverse,    // OpenAL's AL_INVERSE_DISTANCE_CLAMPED; miniaudio's default.
		Linear,     // OpenAL's AL_LINEAR_DISTANCE_CLAMPED.
		Exponential // OpenAL's AL_EXPONENT_DISTANCE_CLAMPED.
	};

	// A loaded, playable sound. Owns its miniaudio sound and uninits it on
	// destruction, so a Sound must never outlive the AudioDevice that created
	// it.
	//
	// The ma_sound itself lives behind a heap allocation: miniaudio keeps
	// internal references into the sound, and EnTT moves components during
	// pool operations, so the struct must never relocate.
	class Sound
	{
	public:
		// Loads `filePath` through FileSystem. `streaming` reads from disk
		// during playback instead of decoding the whole file up front.
		// Returns an invalid Sound when the file cannot be decoded.
		Sound(AudioDevice& device, const std::filesystem::path& filePath, bool streaming = false);
		~Sound();

		Sound(const Sound&) = delete;
		Sound& operator=(const Sound&) = delete;
		Sound(Sound&& other) noexcept;
		Sound& operator=(Sound&& other) noexcept;

		bool IsValid() const;

		// --- Playback -------------------------------------------------------

		// Restarts the sound from the beginning.
		void Play();
		void Stop();
		bool IsPlaying() const;

		// Length in seconds; 0 for a streaming sound whose length is unknown
		// or for an invalid Sound.
		float GetLengthInSeconds() const;

		void SetVolume(float volume);
		float GetVolume() const;

		void SetPitch(float pitch);
		float GetPitch() const;

		void SetLooping(bool looping);
		bool IsLooping() const;

		// --- Spatialisation -------------------------------------------------
		// Positions are world space; the AudioDevice's listener they are
		// measured against is set on the engine.

		void SetPosition(const glm::vec3& position);
		void SetVelocity(const glm::vec3& velocity);
		void SetDirection(const glm::vec3& direction);

		void SetSpatializationEnabled(bool enabled);
		bool IsSpatializationEnabled() const;

		void SetAttenuationModel(AttenuationModel model);

		// Distance bounds for attenuation. Beyond MaxDistance the sound sits
		// at its rolloff floor; inside MinDistance it is at full gain.
		void SetMinDistance(float distance);
		void SetMaxDistance(float distance);
		float GetMinDistance() const;
		float GetMaxDistance() const;

		// Sharpness of the falloff between the two distances.
		void SetRolloff(float rolloff);
		float GetRolloff() const;

		// Directional cone, in degrees. Outside the cone the sound is reduced
		// to OuterGain; the transition between the two angles is linear.
		void SetCone(float innerAngleInDegrees, float outerAngleInDegrees, float outerGain);

		// --- Raw access -----------------------------------------------------
		// Escape hatch for miniaudio features this wrapper does not cover.

		ma_sound* GetRawSound();

	private:
		struct Impl;
		std::unique_ptr<Impl> m_Impl;
	};
} // namespace Foundry