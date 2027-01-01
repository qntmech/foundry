// The Vulkan/GLFW headers below reach windows.h, which defines min/max macros
// that would otherwise shadow the std::min/std::max calls in this file.
#define NOMINMAX

#include <Foundry/Renderer/Environment.h>

#include <Foundry/Core/FileSystem.h>
#include <Foundry/Core/Log.h>
#include <Foundry/Core/Parallel.h>
#include <Foundry/Renderer/Device.h>

#include <stb_image.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace Foundry
{
	namespace
	{
		constexpr float c_Pi = 3.14159265358979323846f;
		// pi * (3 - sqrt(5)); std::sqrt is only constexpr from C++23.
		constexpr float c_GoldenAngle = 2.39996322972865332f;

		// Monte Carlo samples per prefiltered texel. GeneratePrefiltered drops
		// to one on the smoothest mip, where the GGX integral is degenerate and
		// every extra sample would fetch the same texel anyway.
		constexpr uint32_t c_PrefilteredSamples = 256;

		// Cube-face bases in Vulkan face order: +X, -X, +Y, -Y, +Z, -Z.
		struct FaceBasis
		{
			glm::vec3 U;
			glm::vec3 V;
			glm::vec3 W;
		};

		const FaceBasis c_FaceBases[6] = {
		    {{0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}, {1.0f, 0.0f, 0.0f}},
		    {{0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {-1.0f, 0.0f, 0.0f}},
		    {{1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}},
		    {{1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}, {0.0f, -1.0f, 0.0f}},
		    {{1.0f, 0.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
		    {{-1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}},
		};

		glm::vec3 FaceDirection(const FaceBasis& basis, uint32_t x, uint32_t y, uint32_t size)
		{
			const float u = 2.0f * (static_cast<float>(x) + 0.5f) / static_cast<float>(size) - 1.0f;
			const float v = 2.0f * (static_cast<float>(y) + 0.5f) / static_cast<float>(size) - 1.0f;
			return glm::normalize(basis.W + basis.U * u + basis.V * v);
		}

		// Deterministic tangent basis for a normal; places the GGX and
		// cosine-hemisphere samples used by the integrals.
		void TangentBasis(const glm::vec3& normal, glm::vec3& tangent, glm::vec3& bitangent)
		{
			const glm::vec3 reference = std::fabs(normal.z) < 0.9f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
			tangent = glm::normalize(glm::cross(reference, normal));
			bitangent = glm::cross(normal, tangent);
		}

		float GoldenPhi(uint32_t index)
		{
			return std::fmod(static_cast<float>(index) * c_GoldenAngle, 2.0f * c_Pi);
		}
	}

	Environment::Environment(Device& device) : m_Device(device) {}

	Environment::~Environment() = default;

	bool Environment::LoadFromFile(const std::filesystem::path& path)
	{
		if (!LoadEquirect(path))
			return false;

		GenerateIrradiance();
		GeneratePrefiltered();
		GenerateBrdfLut();
		return true;
	}

	bool Environment::LoadEquirect(const std::filesystem::path& path)
	{
		const std::filesystem::path resolved = FileSystem::Resolve(path);

		int width = 0;
		int height = 0;
		int channels = 0;
		float* pixels = stbi_loadf(resolved.string().c_str(), &width, &height, &channels, 4);
		if (pixels == nullptr)
		{
			FZ_LOG_ERROR("Could not load HDRI '{0}': {1}", resolved.string(), stbi_failure_reason());
			return false;
		}

		m_EquirectWidth = static_cast<uint32_t>(width);
		m_EquirectHeight = static_cast<uint32_t>(height);
		m_Equirect.resize(static_cast<size_t>(width) * static_cast<size_t>(height));
		for (uint32_t y = 0; y < m_EquirectHeight; ++y)
		{
			for (uint32_t x = 0; x < m_EquirectWidth; ++x)
			{
				const float* source = pixels + (static_cast<size_t>(y) * static_cast<size_t>(width) + x) * 4;
				m_Equirect[static_cast<size_t>(y) * m_EquirectWidth + x] = {source[0], source[1], source[2]};
			}
		}
		stbi_image_free(pixels);
		return true;
	}

	Environment::EquirectPixel Environment::SampleEquirect(const glm::vec3& direction) const
	{
		const float u = std::atan2(direction.z, direction.x) / (2.0f * c_Pi) + 0.5f;
		const float v = std::acos(std::clamp(direction.y, -1.0f, 1.0f)) / c_Pi;

		const float sampleX = u * static_cast<float>(m_EquirectWidth) - 0.5f;
		const float sampleY = v * static_cast<float>(m_EquirectHeight) - 0.5f;

		const int32_t x0 = static_cast<int32_t>(std::floor(sampleX));
		const int32_t y0 = static_cast<int32_t>(std::floor(sampleY));
		const float fx = sampleX - static_cast<float>(x0);
		const float fy = sampleY - static_cast<float>(y0);

		const int32_t width = static_cast<int32_t>(m_EquirectWidth);
		const int32_t height = static_cast<int32_t>(m_EquirectHeight);
		const auto wrapX = [width](int32_t x)
		{
			return static_cast<uint32_t>((x % width + width) % width);
		};
		const auto clampY = [height](int32_t y)
		{
			return std::clamp(y, 0, height - 1);
		};

		const auto at = [this, wrapX, clampY](int32_t x, int32_t y)
		{
			return m_Equirect[static_cast<size_t>(clampY(y)) * m_EquirectWidth + wrapX(x)];
		};

		const glm::vec3 p00{at(x0, y0).R, at(x0, y0).G, at(x0, y0).B};
		const glm::vec3 p10{at(x0 + 1, y0).R, at(x0 + 1, y0).G, at(x0 + 1, y0).B};
		const glm::vec3 p01{at(x0, y0 + 1).R, at(x0, y0 + 1).G, at(x0, y0 + 1).B};
		const glm::vec3 p11{at(x0 + 1, y0 + 1).R, at(x0 + 1, y0 + 1).G, at(x0 + 1, y0 + 1).B};

		const glm::vec3 result = glm::mix(glm::mix(p00, p10, fx), glm::mix(p01, p11, fx), fy);
		return {result.x, result.y, result.z};
	}

	void Environment::GenerateIrradiance()
	{
		nvrhi::IDevice* device = m_Device.GetDevice();

		m_IrradianceMap = CreateCubeTexture("IrradianceMap", c_IrradianceSize, 1);

		const uint32_t samples = 512;

		// One buffer per face, all allocated up front: rows of the same face
		// are filled concurrently, so no buffer may resize mid-loop, and the
		// upload below can only start once every row of that face is finished.
		std::vector<std::vector<float>> faceData(
		    6, std::vector<float>(static_cast<size_t>(c_IrradianceSize) * c_IrradianceSize * 4));

		// A row is the unit of work. Six faces times 32 rows is fine-grained
		// enough to keep every thread supplied, and two rows never share a
		// texel, so their writes cannot interleave.
		const uint32_t rowCount = 6 * c_IrradianceSize;

		ParallelFor(rowCount,
		            [this, &faceData, samples](uint32_t task)
		            {
			            const uint32_t face = task / c_IrradianceSize;
			            const uint32_t y = task % c_IrradianceSize;
			            std::vector<float>& buffer = faceData[face];

			            for (uint32_t x = 0; x < c_IrradianceSize; ++x)
			            {
				            const glm::vec3 normal = FaceDirection(c_FaceBases[face], x, y, c_IrradianceSize);

				            glm::vec3 tangent;
				            glm::vec3 bitangent;
				            TangentBasis(normal, tangent, bitangent);

				            // Cosine-weighted hemisphere average, i.e. E / pi, which is
				            // what pbr.frag multiplies the diffuse albedo with.
				            glm::vec3 accumulation;
				            for (uint32_t sample = 0; sample < samples; ++sample)
				            {
					            const float u1 = (static_cast<float>(sample) + 0.5f) / static_cast<float>(samples);
					            const float cosTheta = std::sqrt(1.0f - u1);
					            const float sinTheta = std::sqrt(u1);
					            const float phi = GoldenPhi(sample);

					            const glm::vec3 direction =
					                glm::normalize(tangent * (sinTheta * std::cos(phi)) +
					                               bitangent * (sinTheta * std::sin(phi)) + normal * cosTheta);

					            const EquirectPixel radiance = SampleEquirect(direction);
					            accumulation += glm::vec3(radiance.R, radiance.G, radiance.B);
				            }
				            accumulation /= static_cast<float>(samples);

				            const size_t offset = static_cast<size_t>(y) * c_IrradianceSize * 4 + static_cast<size_t>(x) * 4;
				            buffer[offset] = accumulation.x;
				            buffer[offset + 1] = accumulation.y;
				            buffer[offset + 2] = accumulation.z;
				            buffer[offset + 3] = 1.0f;
			            }
		            });

		nvrhi::CommandListHandle commandList = device->createCommandList();
		commandList->open();
		for (uint32_t face = 0; face < 6; ++face)
			commandList->writeTexture(m_IrradianceMap.Get(), face, 0, faceData[face].data(),
			                          static_cast<size_t>(c_IrradianceSize) * 4 * sizeof(float));
		commandList->close();
		device->executeCommandList(commandList.Get());
	}

	void Environment::GeneratePrefiltered()
	{
		nvrhi::IDevice* device = m_Device.GetDevice();

		m_PrefilteredMap = CreateCubeTexture("PrefilteredMap", c_PrefilteredSize, c_PrefilteredMipLevels);

		// Every (mip, face) pair owns one buffer, and every row of a face is a
		// task of its own, so a 128x128 face is split into 128 units of work
		// rather than being one task 256x the size of an 8x8 face's. Without
		// that split the largest mip would dominate the schedule and the other
		// threads would finish early and wait.
		struct FaceUpload
		{
			uint32_t Face;
			uint32_t Mip;
			uint32_t Size;
			uint32_t BufferIndex;
		};

		struct RowTask
		{
			uint32_t Face;
			uint32_t Y;
			uint32_t Size;
			uint32_t BufferIndex;
			uint32_t Mip;
		};

		std::vector<FaceUpload> uploads;
		std::vector<RowTask> rows;
		std::vector<std::vector<float>> buffers;

		for (uint32_t mip = 0; mip < c_PrefilteredMipLevels; ++mip)
		{
			const uint32_t size = c_PrefilteredSize >> mip;
			for (uint32_t face = 0; face < 6; ++face)
			{
				buffers.emplace_back(static_cast<size_t>(size) * size * 4);
				const uint32_t bufferIndex = static_cast<uint32_t>(buffers.size()) - 1;

				uploads.push_back(FaceUpload{face, mip, size, bufferIndex});
				for (uint32_t y = 0; y < size; ++y)
					rows.push_back(RowTask{face, y, size, bufferIndex, mip});
			}
		}

		ParallelFor(static_cast<uint32_t>(rows.size()),
		            [&](uint32_t task)
		            {
			            const RowTask row = rows[task];
			            std::vector<float>& buffer = buffers[row.BufferIndex];

			            const float roughness = static_cast<float>(row.Mip) / static_cast<float>(c_PrefilteredMipLevels - 1);
			            const float alpha = roughness * roughness;

			            // The smoothest mip is roughness 0, i.e. alpha 0, which collapses
			            // the VNDF sample: cosTheta reduces to sqrt((1 - u) / (1 - u)) = 1
			            // and sinTheta to 0 for every u, so every sample reflects the
			            // normal onto itself. One fetch is the same average, up to the
			            // floating-point order of the sum.
			            const uint32_t samples = alpha > 0.0f ? c_PrefilteredSamples : 1;

			            for (uint32_t x = 0; x < row.Size; ++x)
			            {
				            const glm::vec3 normal = FaceDirection(c_FaceBases[row.Face], x, row.Y, row.Size);

				            glm::vec3 tangent;
				            glm::vec3 bitangent;
				            TangentBasis(normal, tangent, bitangent);

				            // GGX-prefiltered mean radiance: importance-sample the
				            // VNDF around the normal and average the reflected radiance.
				            glm::vec3 accumulation;
				            for (uint32_t sample = 0; sample < samples; ++sample)
				            {
					            const float u = (static_cast<float>(sample) + 0.5f) / static_cast<float>(samples);
					            const float cosTheta = std::sqrt((1.0f - u) / (1.0f + (alpha * alpha - 1.0f) * u));
					            const float sinTheta = std::sqrt(std::max(0.0f, 1.0f - cosTheta * cosTheta));
					            const float phi = GoldenPhi(sample);

					            const glm::vec3 halfVector =
					                glm::normalize(tangent * (sinTheta * std::cos(phi)) +
					                               bitangent * (sinTheta * std::sin(phi)) + normal * cosTheta);
					            const glm::vec3 reflection = glm::reflect(-normal, halfVector);

					            const EquirectPixel radiance = SampleEquirect(reflection);
					            accumulation += glm::vec3(radiance.R, radiance.G, radiance.B);
				            }
				            accumulation /= static_cast<float>(samples);

				            const size_t offset = static_cast<size_t>(row.Y) * row.Size * 4 + static_cast<size_t>(x) * 4;
				            buffer[offset] = accumulation.x;
				            buffer[offset + 1] = accumulation.y;
				            buffer[offset + 2] = accumulation.z;
				            buffer[offset + 3] = 1.0f;
			            }
		            });

		nvrhi::CommandListHandle commandList = device->createCommandList();
		commandList->open();
		for (const FaceUpload& upload : uploads)
			commandList->writeTexture(m_PrefilteredMap.Get(), upload.Face, upload.Mip, buffers[upload.BufferIndex].data(),
			                          static_cast<size_t>(upload.Size) * 4 * sizeof(float));
		commandList->close();
		device->executeCommandList(commandList.Get());
	}

	void Environment::GenerateBrdfLut()
	{
		nvrhi::IDevice* device = m_Device.GetDevice();

		nvrhi::TextureDesc desc;
		desc.setFormat(nvrhi::Format::RGBA32_FLOAT);
		desc.setWidth(c_BrdfLutSize);
		desc.setHeight(c_BrdfLutSize);
		desc.setDebugName("BrdfLut");
		desc.enableAutomaticStateTracking(nvrhi::ResourceStates::ShaderResource);
		desc.setMipLevels(1);
		m_BrdfLut = device->createTexture(desc);

		const uint32_t samples = 512;
		std::vector<float> data(static_cast<size_t>(c_BrdfLutSize) * c_BrdfLutSize * 4);

		// Every texel integrates against the same up-facing normal, so its
		// tangent basis is identical across the whole 256x256 LUT. Deriving it
		// once per row instead of per texel drops 65k normalize/cross pairs.
		const glm::vec3 normal(0.0f, 1.0f, 0.0f);
		glm::vec3 tangent;
		glm::vec3 bitangent;
		TangentBasis(normal, tangent, bitangent);

		// Rows are independent and write disjoint spans of `data`.
		ParallelFor(c_BrdfLutSize,
		            [&](uint32_t y)
		            {
			            const float roughness = (static_cast<float>(y) + 0.5f) / static_cast<float>(c_BrdfLutSize);
			            const float alpha = roughness * roughness;

			            for (uint32_t x = 0; x < c_BrdfLutSize; ++x)
			            {
				            const float nDotV = (static_cast<float>(x) + 0.5f) / static_cast<float>(c_BrdfLutSize);
				            const glm::vec3 view(std::sqrt(std::max(0.0f, 1.0f - nDotV * nDotV)), 0.0f, nDotV);

				            // Split-sum BRDF integration over the cosine-weighted
				            // hemisphere, split into the F0 = 0 and F0 = 1 terms so that
				            // pbr.frag can combine them with the material's f0.
				            float a = 0.0f;
				            float b = 0.0f;
				            for (uint32_t sample = 0; sample < samples; ++sample)
				            {
					            const float u1 = (static_cast<float>(sample) + 0.5f) / static_cast<float>(samples);
					            const float cosTheta = std::sqrt(1.0f - u1);
					            const float sinTheta = std::sqrt(u1);
					            const float phi = GoldenPhi(sample);

					            const glm::vec3 light =
					                glm::normalize(tangent * (sinTheta * std::cos(phi)) +
					                               bitangent * (sinTheta * std::sin(phi)) + normal * cosTheta);
					            const glm::vec3 halfVector = glm::normalize(view + light);

					            const float nDotH = std::max(glm::dot(normal, halfVector), 0.0f);
					            const float vDotH = std::max(glm::dot(view, halfVector), 0.0f);
					            const float nDotL = std::max(glm::dot(normal, light), 0.0f);
					            if (nDotL <= 0.0f)
						            continue;

					            const float f90 = std::pow(1.0f - vDotH, 5.0f);

					            // Smith visibility with the Schlick-GGX approximation. The
					            // light-side term cancels against f's 1 / nDotL, leaving
					            // nDotL * (1 - k) + k in the denominator.
					            const float k = alpha * 0.5f;
					            const float gView = nDotV / (nDotV * (1.0f - k) + k);

					            const float denominator =
					                c_Pi * nDotH * nDotH * ((alpha * alpha - 1.0f) * nDotH * nDotH + 1.0f);
					            const float distribution = (alpha * alpha) / (denominator * denominator + 0.0000001f);

					            const float scale =
					                c_Pi * distribution * gView / (4.0f * nDotV * (nDotL * (1.0f - k) + k) + 0.0000001f);
					            a += scale * (1.0f - f90);
					            b += scale * f90;
				            }

				            const size_t offset = static_cast<size_t>(y) * c_BrdfLutSize * 4 + static_cast<size_t>(x) * 4;
				            data[offset] = a / static_cast<float>(samples);
				            data[offset + 1] = b / static_cast<float>(samples);
				            data[offset + 2] = 0.0f;
				            data[offset + 3] = 1.0f;
			            }
		            });

		nvrhi::CommandListHandle commandList = device->createCommandList();
		commandList->open();
		commandList->writeTexture(m_BrdfLut.Get(), 0, 0, data.data(), static_cast<size_t>(c_BrdfLutSize) * 4 * sizeof(float));
		commandList->close();
		device->executeCommandList(commandList.Get());
	}

	nvrhi::TextureHandle Environment::CreateCubeTexture(const std::string& debugName, uint32_t size, uint32_t mipLevels) const
	{
		nvrhi::TextureDesc desc;
		desc.setFormat(nvrhi::Format::RGBA32_FLOAT);
		desc.setWidth(size);
		desc.setHeight(size);
		desc.setDimension(nvrhi::TextureDimension::TextureCube);
		desc.setArraySize(6);
		desc.setMipLevels(mipLevels);
		desc.setDebugName(debugName);
		desc.enableAutomaticStateTracking(nvrhi::ResourceStates::ShaderResource);
		return m_Device.GetDevice()->createTexture(desc);
	}
}