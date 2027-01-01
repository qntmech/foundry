#pragma once

#include <Foundry/Core/Base.h>

#include <nvrhi/nvrhi.h>

#include <cstdint>
#include <string>
#include <vector>

namespace Foundry
{
	// GPU texture owned by the engine. Created from CPU pixels (tightly
	// packed RGBA8) with an optional full mip chain; loading from disk goes
	// through stb_image.
	class Texture
	{
	public:
		// Creates a 2D texture from tightly packed RGBA8 pixels.
		Texture(nvrhi::IDevice* device,
		        const std::string& debugName,
		        const uint8_t* rgba8,
		        uint32_t width,
		        uint32_t height,
		        bool generateMips = true);

		// Loads an image file (png/jpg/...) via stb_image and uploads it.
		static Texture
		LoadFromFile(nvrhi::IDevice* device, const std::string& debugName, const std::string& path, bool generateMips = true);

		nvrhi::ITexture* GetTexture() const { return m_Texture.Get(); }
		uint32_t GetWidth() const { return m_Width; }
		uint32_t GetHeight() const { return m_Height; }

	private:
		nvrhi::TextureHandle m_Texture;
		uint32_t m_Width = 0;
		uint32_t m_Height = 0;
	};
}