#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include "Foundry/Renderer/Texture.h"

#include <algorithm>
#include <vector>

namespace Foundry
{
	namespace
	{
		// Box-filtered mip chain; edges clamp to the last full texel so odd
		// sizes still average cleanly.
		std::vector<uint8_t> BuildMipChain(const uint8_t* rgba8, uint32_t width, uint32_t height)
		{
			std::vector<uint8_t> chain;
			chain.assign(rgba8, rgba8 + width * height * 4);

			uint32_t mipWidth = width;
			uint32_t mipHeight = height;
			while (mipWidth > 1 || mipHeight > 1)
			{
				const uint32_t nextWidth = std::max(1u, mipWidth / 2);
				const uint32_t nextHeight = std::max(1u, mipHeight / 2);

				std::vector<uint8_t> next(nextWidth * nextHeight * 4);
				for (uint32_t y = 0; y < nextHeight; ++y)
				{
					for (uint32_t x = 0; x < nextWidth; ++x)
					{
						const uint32_t sourceX = x * 2;
						const uint32_t sourceY = y * 2;

						float totals[4] = {0.0f, 0.0f, 0.0f, 0.0f};
						uint32_t samples = 0;
						for (uint32_t dy = 0; dy < 2; ++dy)
						{
							for (uint32_t dx = 0; dx < 2; ++dx)
							{
								const uint32_t sx = std::min(sourceX + dx, mipWidth - 1);
								const uint32_t sy = std::min(sourceY + dy, mipHeight - 1);
								const uint8_t* source = rgba8 + (sy * mipWidth + sx) * 4;
								for (uint32_t channel = 0; channel < 4; ++channel)
									totals[channel] += source[channel];
								++samples;
							}
						}

						uint8_t* destination = next.data() + (y * nextWidth + x) * 4;
						for (uint32_t channel = 0; channel < 4; ++channel)
							destination[channel] = static_cast<uint8_t>(totals[channel] / samples);
					}
				}

				chain.insert(chain.end(), next.begin(), next.end());
				mipWidth = nextWidth;
				mipHeight = nextHeight;
			}

			return chain;
		}

		uint32_t CountMipLevels(uint32_t width, uint32_t height)
		{
			uint32_t levels = 1;
			uint32_t mipWidth = width;
			uint32_t mipHeight = height;
			while (mipWidth > 1 || mipHeight > 1)
			{
				mipWidth = std::max(1u, mipWidth / 2);
				mipHeight = std::max(1u, mipHeight / 2);
				++levels;
			}
			return levels;
		}
	}

	Texture::Texture(nvrhi::IDevice* device,
	                 const std::string& debugName,
	                 const uint8_t* rgba8,
	                 uint32_t width,
	                 uint32_t height,
	                 bool generateMips)
	{
		FZ_CORE_ASSERT(rgba8 != nullptr && width > 0 && height > 0, "Texture '{0}' has invalid dimensions.", debugName);

		const std::vector<uint8_t> chain =
		    generateMips ? BuildMipChain(rgba8, width, height) : std::vector<uint8_t>(rgba8, rgba8 + width * height * 4);
		const uint32_t mipLevels = generateMips ? CountMipLevels(width, height) : 1;

		nvrhi::TextureDesc desc;
		desc.setWidth(width).setHeight(height).setMipLevels(mipLevels);
		desc.setFormat(nvrhi::Format::RGBA8_UNORM);
		desc.setDebugName(debugName);
		desc.enableAutomaticStateTracking(nvrhi::ResourceStates::ShaderResource);
		m_Texture = device->createTexture(desc);
		FZ_CORE_ASSERT(m_Texture.Get() != nullptr, "Failed to create texture '{0}'.", debugName);

		// Upload every mip level with tightly packed rows.
		nvrhi::CommandListHandle commandList = device->createCommandList();
		commandList->open();
		uint32_t offset = 0;
		uint32_t levelWidth = width;
		uint32_t levelHeight = height;
		for (uint32_t level = 0; level < mipLevels; ++level)
		{
			commandList->writeTexture(m_Texture.Get(), 0, level, chain.data() + offset, levelWidth * 4);
			offset += levelWidth * levelHeight * 4;
			levelWidth = std::max(1u, levelWidth / 2);
			levelHeight = std::max(1u, levelHeight / 2);
		}
		commandList->close();
		device->executeCommandList(commandList.Get());

		m_Width = width;
		m_Height = height;
	}

	Texture
	Texture::LoadFromFile(nvrhi::IDevice* device, const std::string& debugName, const std::string& path, bool generateMips)
	{
		int width = 0;
		int height = 0;
		int channels = 0;
		stbi_uc* pixels = stbi_load(path.c_str(), &width, &height, &channels, STBI_rgb_alpha);
		FZ_CORE_ASSERT(pixels != nullptr, "Failed to load image '{0}'.", path);

		Texture texture(device, debugName, pixels, static_cast<uint32_t>(width), static_cast<uint32_t>(height), generateMips);
		stbi_image_free(pixels);
		return texture;
	}
}