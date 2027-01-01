#pragma once

#include <Foundry/Core/Base.h>

#include <glm/glm.hpp>
#include <nvrhi/nvrhi.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

namespace Foundry
{
	class Device;
	class Environment;
	class Mesh;
	class Texture;

	// A single mesh submission: the model matrix and material parameters
	// consumed by the built-in PBR shader.
	struct MeshDrawCommand
	{
		const Mesh* Mesh = nullptr;
		glm::mat4 Model = glm::mat4(1.0f);
		glm::vec4 AlbedoFactor{1.0f, 1.0f, 1.0f, 1.0f};
		float MetallicFactor = 0.0f;
		float RoughnessFactor = 0.5f;
		const Texture* AlbedoTexture = nullptr;
		const Texture* NormalTexture = nullptr;
		const Texture* MetallicRoughnessTexture = nullptr;
	};

	// Draws the scene's meshes through the built-in PBR pipeline: a shadow
	// map pass, an HDR scene pass, an SSAO pass and an ACES tonemap pass into
	// the swapchain. The caller brackets a frame with Device::BeginFrame and
	// Device::EndFrame and passes the returned image index to
	// Renderer::BeginFrame; Renderer::EndFrame records and executes the
	// frame's command list.
	class Renderer
	{
	public:
		static constexpr uint32_t c_ShadowMapSize = 2048;

		explicit Renderer(Device& device);
		~Renderer();

		void BeginFrame(uint32_t imageIndex, const glm::mat4& viewProjection, const glm::vec3& cameraPosition);
		void SetDirectionalLight(const glm::vec3& direction, float intensity, const glm::vec4& color);
		// Sets the light-space projection used by the shadow pass; call once
		// per frame (or whenever the light rig changes) before EndFrame.
		void SetShadowViewProjection(const glm::mat4& lightViewProjection);
		void AddDraw(const MeshDrawCommand& draw);

		// The statistics panel reports this; the renderer owns the list.
		uint32_t GetDrawCount() const { return static_cast<uint32_t>(m_Draws.size()); }
		void EndFrame();

		// Loads and regenerates the IBL maps from an equirectangular HDRI.
		bool LoadEnvironment(const std::filesystem::path& path);

	private:
		// std140 layouts matching assets/shaders/pbr.vert, pbr.frag,
		// shadow.vert and ssao.frag.
		struct CameraBuffer
		{
			glm::mat4 ViewProjection;
			glm::vec3 CameraPosition;
			glm::mat4 InverseViewProjection;
		};

		struct MaterialBuffer
		{
			glm::vec4 AlbedoFactor;
			float MetallicFactor;
			float RoughnessFactor;
		};

		struct LightBuffer
		{
			glm::vec4 DirectionAndIntensity;
			glm::vec4 Color;
			glm::mat4 LightViewProjection;
			// x: depth bias, y: shadow texel size, z: PCF radius in texels,
			// w: 1 when shadows are rendered, 0 otherwise.
			glm::vec4 ShadowParams;
		};

		void CreateUniformBuffers();
		void CreateBindingLayouts();
		void CreateSamplers();
		void CreateShadowResources();
		void UpdateRenderTargets();
		void UploadLightBuffer();
		static nvrhi::ViewportState MakeViewportState(float width, float height);
		void RecordShadowPass(nvrhi::CommandListHandle& commandList);
		void RecordScenePass(nvrhi::CommandListHandle& commandList);
		void RecordSsaoPass(nvrhi::CommandListHandle& commandList);
		void RecordPresentPass(nvrhi::CommandListHandle& commandList);
		void UpdateUniform(nvrhi::IBuffer* buffer, const void* data, size_t size);
		void
		AddTextureBinding(nvrhi::BindingSetDesc& desc, uint32_t slot, nvrhi::ITexture* texture, nvrhi::SamplerHandle& sampler);

		Device& m_Device;

		nvrhi::ShaderHandle m_VertexShader;
		nvrhi::ShaderHandle m_PixelShader;
		nvrhi::ShaderHandle m_ShadowVertexShader;
		nvrhi::ShaderHandle m_ShadowPixelShader;
		nvrhi::ShaderHandle m_FullscreenVertexShader;
		nvrhi::ShaderHandle m_SsaoPixelShader;
		nvrhi::ShaderHandle m_TonemapPixelShader;
		nvrhi::InputLayoutHandle m_InputLayout;
		nvrhi::InputLayoutHandle m_FullscreenInputLayout;

		nvrhi::GraphicsPipelineHandle m_Pipeline;
		nvrhi::GraphicsPipelineHandle m_ShadowPipeline;
		nvrhi::GraphicsPipelineHandle m_SsaoPipeline;
		nvrhi::GraphicsPipelineHandle m_TonemapPipeline;

		nvrhi::BufferHandle m_CameraBuffer;
		nvrhi::BufferHandle m_MeshBuffer;
		nvrhi::BufferHandle m_MaterialBuffer;
		nvrhi::BufferHandle m_LightBuffer;

		nvrhi::BindingLayoutHandle m_PerFrameLayout;
		nvrhi::BindingLayoutHandle m_PerObjectLayout;
		nvrhi::BindingLayoutHandle m_TextureLayout;
		nvrhi::BindingLayoutHandle m_SsaoLayout;
		nvrhi::BindingLayoutHandle m_PostLayout;
		nvrhi::BindingSetHandle m_PerFrameSet;

		nvrhi::SamplerHandle m_RepeatSampler;
		nvrhi::SamplerHandle m_ClampSampler;
		std::unique_ptr<Texture> m_WhiteTexture;
		std::unique_ptr<Environment> m_Environment;

		// Shadow map: rendered once per frame from the directional light.
		nvrhi::TextureHandle m_ShadowMap;
		nvrhi::FramebufferHandle m_ShadowFramebuffer;

		// Offscreen HDR chain: scene color plus depth, then the SSAO buffer.
		nvrhi::TextureHandle m_SceneColor;
		nvrhi::TextureHandle m_SceneDepth;
		nvrhi::FramebufferHandle m_SceneFramebuffer;
		nvrhi::TextureHandle m_OcclusionTexture;
		nvrhi::FramebufferHandle m_SsaoFramebuffer;
		uint32_t m_RenderTargetWidth = 0;
		uint32_t m_RenderTargetHeight = 0;

		glm::vec4 m_DirectionalLightAndIntensity{0.0f, -1.0f, 0.0f, 1.0f};
		glm::vec4 m_DirectionalLightColor{1.0f, 1.0f, 1.0f, 1.0f};
		glm::mat4 m_ShadowViewProjection;
		bool m_ShadowViewProjectionSet = false;

		std::vector<MeshDrawCommand> m_Draws;
		uint32_t m_ImageIndex = 0;
		nvrhi::FramebufferHandle m_Framebuffer;
	};
}
