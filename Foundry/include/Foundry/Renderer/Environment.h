#pragma once

#include <Foundry/Core/Base.h>

#include <glm/glm.hpp>
#include <nvrhi/nvrhi.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace Foundry
{
	class Device;

	// Image-based lighting generated from an equirectangular HDRI:
	// a cosine-weighted irradiance cube (E / pi), a GGX-prefiltered
	// environment cube with a roughness mip chain, and the split-sum BRDF
	// integration LUT. All three maps are generated on the CPU at load time
	// and uploaded once; pbr.frag consumes them at set 2, bindings 3-5.
	class Environment
	{
	public:
		static constexpr uint32_t c_IrradianceSize = 32;
		static constexpr uint32_t c_PrefilteredSize = 128;
		static constexpr uint32_t c_PrefilteredMipLevels = 5;
		static constexpr uint32_t c_BrdfLutSize = 256;

		Environment(Device& device);
		~Environment();

		// Regenerates every map from an equirectangular HDR file.
		bool LoadFromFile(const std::filesystem::path& path);

		nvrhi::TextureHandle GetIrradianceMap() const { return m_IrradianceMap; }
		nvrhi::TextureHandle GetPrefilteredMap() const { return m_PrefilteredMap; }
		nvrhi::TextureHandle GetBrdfLut() const { return m_BrdfLut; }

	private:
		// One float RGB texel of the loaded equirectangular source.
		struct EquirectPixel
		{
			float R;
			float G;
			float B;
		};

		bool LoadEquirect(const std::filesystem::path& path);
		EquirectPixel SampleEquirect(const glm::vec3& direction) const;
		void GenerateIrradiance();
		void GeneratePrefiltered();
		void GenerateBrdfLut();
		nvrhi::TextureHandle CreateCubeTexture(const std::string& debugName, uint32_t size, uint32_t mipLevels) const;

		Device& m_Device;

		uint32_t m_EquirectWidth = 0;
		uint32_t m_EquirectHeight = 0;
		std::vector<EquirectPixel> m_Equirect;

		nvrhi::TextureHandle m_IrradianceMap;
		nvrhi::TextureHandle m_PrefilteredMap;
		nvrhi::TextureHandle m_BrdfLut;
	};
}