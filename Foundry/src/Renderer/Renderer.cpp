#include <Foundry/Renderer/Renderer.h>

#include <Foundry/Core/FileSystem.h>
#include <Foundry/Core/Log.h>
#include <Foundry/Renderer/Device.h>
#include <Foundry/Renderer/Environment.h>
#include <Foundry/Renderer/Mesh.h>
#include <Foundry/Renderer/Shader.h>
#include <Foundry/Renderer/Texture.h>

#include <glm/gtc/matrix_inverse.hpp>

#include <cstring>
#include <vector>

namespace Foundry
{
	Renderer::Renderer(Device& device) : m_Device(device)
	{
		nvrhi::IDevice* nvrhiDevice = device.GetDevice();

		// The built-in shaders compile from GLSL at startup; every file lives
		// in assets/shaders and resolves through the project path.
		const auto readShader = [](const std::string& name)
		{
			const std::string source = FileSystem::ReadFile(std::string("assets/shaders/") + name);
			FZ_CORE_ASSERT(!source.empty(), "Missing built-in shader assets/shaders/{}.", name);
			return source;
		};

		m_VertexShader = Shader(nvrhiDevice, nvrhi::ShaderType::Vertex, "pbr.vert", readShader("pbr.vert")).GetHandle();
		m_PixelShader = Shader(nvrhiDevice, nvrhi::ShaderType::Pixel, "pbr.frag", readShader("pbr.frag")).GetHandle();
		m_ShadowVertexShader =
		    Shader(nvrhiDevice, nvrhi::ShaderType::Vertex, "shadow.vert", readShader("shadow.vert")).GetHandle();
		m_ShadowPixelShader =
		    Shader(nvrhiDevice, nvrhi::ShaderType::Pixel, "shadow.frag", readShader("shadow.frag")).GetHandle();
		m_FullscreenVertexShader =
		    Shader(nvrhiDevice, nvrhi::ShaderType::Vertex, "fullscreen.vert", readShader("fullscreen.vert")).GetHandle();
		m_SsaoPixelShader = Shader(nvrhiDevice, nvrhi::ShaderType::Pixel, "ssao.frag", readShader("ssao.frag")).GetHandle();
		m_TonemapPixelShader =
		    Shader(nvrhiDevice, nvrhi::ShaderType::Pixel, "tonemap.frag", readShader("tonemap.frag")).GetHandle();

		nvrhi::VertexAttributeDesc attributes[3];
		attributes[0]
		    .setName("inPosition")
		    .setFormat(nvrhi::Format::RGB32_FLOAT)
		    .setOffset(static_cast<uint32_t>(offsetof(Vertex, Position)))
		    .setElementStride(static_cast<uint32_t>(sizeof(Vertex)));
		attributes[1]
		    .setName("inNormal")
		    .setFormat(nvrhi::Format::RGB32_FLOAT)
		    .setOffset(static_cast<uint32_t>(offsetof(Vertex, Normal)))
		    .setElementStride(static_cast<uint32_t>(sizeof(Vertex)));
		attributes[2]
		    .setName("inTexCoord")
		    .setFormat(nvrhi::Format::RG32_FLOAT)
		    .setOffset(static_cast<uint32_t>(offsetof(Vertex, TexCoord)))
		    .setElementStride(static_cast<uint32_t>(sizeof(Vertex)));
		m_InputLayout = nvrhiDevice->createInputLayout(attributes, 3);

		// fullscreen.vert generates its triangle from gl_VertexIndex and
		// consumes no vertex attributes, so the post-process pipelines bind
		// an empty input layout.
		m_FullscreenInputLayout = nvrhiDevice->createInputLayout(nullptr, 0);

		CreateUniformBuffers();
		CreateBindingLayouts();
		CreateSamplers();
		CreateShadowResources();

		// Pipelines are format-bound, and every format is fixed once the
		// device owns its swapchain, so they are created here and never
		// rebuilt.
		{
			nvrhi::GraphicsPipelineDesc desc;
			desc.setPrimType(nvrhi::PrimitiveType::TriangleList);
			desc.setInputLayout(m_InputLayout.Get());
			desc.setVertexShader(m_ShadowVertexShader.Get());
			desc.setPixelShader(m_ShadowPixelShader.Get());

			nvrhi::RenderState renderState;
			renderState.rasterState.setCullBack().setFrontCounterClockwise(true);
			desc.setRenderState(renderState);

			// The shadow pass binds the per-object set as well as the per-frame
			// one (Renderer::RecordShadowPass adds both), because shadow.vert
			// needs mesh.model to place each caster in world space. A pipeline
			// that declares fewer layouts than the state provides fails
			// setGraphicsState outright, which silently emptied the shadow map.
			desc.bindingLayouts = {m_PerFrameLayout.Get(), m_PerObjectLayout.Get()};

			nvrhi::FramebufferInfo framebufferInfo;
			framebufferInfo.setDepthFormat(nvrhi::Format::D32);
			m_ShadowPipeline = m_Device.GetDevice()->createGraphicsPipeline(desc, framebufferInfo);
			FZ_CORE_ASSERT(m_ShadowPipeline.Get() != nullptr, "Failed to create the shadow pipeline.");
		}
		{
			nvrhi::GraphicsPipelineDesc desc;
			desc.setPrimType(nvrhi::PrimitiveType::TriangleList);
			desc.setInputLayout(m_InputLayout.Get());
			desc.setVertexShader(m_VertexShader.Get());
			desc.setPixelShader(m_PixelShader.Get());

			nvrhi::RenderState renderState;
			renderState.rasterState.setCullBack().setFrontCounterClockwise(true);
			desc.setRenderState(renderState);

			desc.bindingLayouts = {m_PerFrameLayout.Get(), m_PerObjectLayout.Get(), m_TextureLayout.Get()};

			nvrhi::FramebufferInfo framebufferInfo;
			framebufferInfo.addColorFormat(nvrhi::Format::RGBA16_FLOAT);
			framebufferInfo.setDepthFormat(nvrhi::Format::D32);
			m_Pipeline = m_Device.GetDevice()->createGraphicsPipeline(desc, framebufferInfo);
			FZ_CORE_ASSERT(m_Pipeline.Get() != nullptr, "Failed to create the PBR graphics pipeline.");
		}
		{
			nvrhi::GraphicsPipelineDesc desc;
			desc.setPrimType(nvrhi::PrimitiveType::TriangleList);
			desc.setInputLayout(m_FullscreenInputLayout.Get());
			desc.setVertexShader(m_FullscreenVertexShader.Get());
			desc.setPixelShader(m_SsaoPixelShader.Get());

			nvrhi::RenderState renderState;
			renderState.rasterState.setCullBack().setFrontCounterClockwise(true);
			renderState.depthStencilState.depthTestEnable = false;
			renderState.depthStencilState.depthWriteEnable = false;
			desc.setRenderState(renderState);

			desc.bindingLayouts = {m_PerFrameLayout.Get(), m_SsaoLayout.Get()};

			nvrhi::FramebufferInfo framebufferInfo;
			framebufferInfo.addColorFormat(nvrhi::Format::R8_UNORM);
			m_SsaoPipeline = m_Device.GetDevice()->createGraphicsPipeline(desc, framebufferInfo);
			FZ_CORE_ASSERT(m_SsaoPipeline.Get() != nullptr, "Failed to create the SSAO pipeline.");
		}
		{
			nvrhi::GraphicsPipelineDesc desc;
			desc.setPrimType(nvrhi::PrimitiveType::TriangleList);
			desc.setInputLayout(m_FullscreenInputLayout.Get());
			desc.setVertexShader(m_FullscreenVertexShader.Get());
			desc.setPixelShader(m_TonemapPixelShader.Get());

			nvrhi::RenderState renderState;
			renderState.rasterState.setCullBack().setFrontCounterClockwise(true);
			renderState.depthStencilState.depthTestEnable = false;
			renderState.depthStencilState.depthWriteEnable = false;
			desc.setRenderState(renderState);

			desc.bindingLayouts = {m_PostLayout.Get()};

			nvrhi::FramebufferInfo framebufferInfo;
			framebufferInfo.addColorFormat(m_Device.GetBackbufferFormat());
			m_TonemapPipeline = m_Device.GetDevice()->createGraphicsPipeline(desc, framebufferInfo);
			FZ_CORE_ASSERT(m_TonemapPipeline.Get() != nullptr, "Failed to create the tone-mapping pipeline.");
		}

		// A single white pixel stands in for any missing texture slot.
		const uint8_t white[4] = {255, 255, 255, 255};
		m_WhiteTexture = std::make_unique<Texture>(nvrhiDevice, "White", white, 1, 1, false);
		m_Environment = std::make_unique<Environment>(device);

		nvrhi::BindingSetDesc perFrameDesc;
		perFrameDesc.bindings.push_back(nvrhi::BindingSetItem::ConstantBuffer(0, m_CameraBuffer.Get()));
		perFrameDesc.bindings.push_back(nvrhi::BindingSetItem::ConstantBuffer(1, m_LightBuffer.Get()));
		m_PerFrameSet = nvrhiDevice->createBindingSet(perFrameDesc, m_PerFrameLayout.Get());
	}

	Renderer::~Renderer() = default;

	void Renderer::BeginFrame(uint32_t imageIndex, const glm::mat4& viewProjection, const glm::vec3& cameraPosition)
	{
		m_Draws.clear();
		m_ImageIndex = imageIndex;
		m_Framebuffer = m_Device.GetBackbufferFramebuffer(imageIndex);

		// The offscreen chain follows the backbuffer; it is (re)created on
		// the first frame and whenever the window changes size.
		UpdateRenderTargets();

		CameraBuffer camera;
		camera.ViewProjection = viewProjection;
		camera.CameraPosition = cameraPosition;
		camera.InverseViewProjection = glm::inverse(viewProjection);
		UpdateUniform(m_CameraBuffer.Get(), &camera, sizeof(CameraBuffer));
	}

	void Renderer::SetDirectionalLight(const glm::vec3& direction, float intensity, const glm::vec4& color)
	{
		const glm::vec3 normalized = glm::length(direction) > 0.0f ? glm::normalize(direction) : glm::vec3(0.0f, -1.0f, 0.0f);
		m_DirectionalLightAndIntensity = glm::vec4(normalized, intensity);
		m_DirectionalLightColor = color;
	}

	void Renderer::SetShadowViewProjection(const glm::mat4& lightViewProjection)
	{
		m_ShadowViewProjection = lightViewProjection;
		m_ShadowViewProjectionSet = true;
	}

	void Renderer::AddDraw(const MeshDrawCommand& draw)
	{
		m_Draws.push_back(draw);
	}

	void Renderer::EndFrame()
	{
		nvrhi::IDevice* device = m_Device.GetDevice();

		UploadLightBuffer();

		nvrhi::CommandListHandle commandList = device->createCommandList();
		commandList->open();

		RecordShadowPass(commandList);
		RecordScenePass(commandList);
		RecordSsaoPass(commandList);
		RecordPresentPass(commandList);

		commandList->close();
		device->executeCommandList(commandList.Get());

		// nvrhi reclaims resources whose command lists have finished
		// executing; this must happen at least once per frame.
		device->runGarbageCollection();

		m_Draws.clear();
	}

	bool Renderer::LoadEnvironment(const std::filesystem::path& path)
	{
		return m_Environment->LoadFromFile(path);
	}

	void Renderer::CreateUniformBuffers()
	{
		nvrhi::IDevice* device = m_Device.GetDevice();

		nvrhi::BufferDesc cameraDesc;
		cameraDesc.setByteSize(sizeof(CameraBuffer));
		cameraDesc.setDebugName("CameraBuffer");
		cameraDesc.cpuAccess = nvrhi::CpuAccessMode::Write;
		cameraDesc.setIsConstantBuffer(true);
		m_CameraBuffer = device->createBuffer(cameraDesc);

		nvrhi::BufferDesc meshDesc;
		meshDesc.setByteSize(sizeof(glm::mat4));
		meshDesc.setDebugName("MeshBuffer");
		meshDesc.cpuAccess = nvrhi::CpuAccessMode::Write;
		meshDesc.setIsConstantBuffer(true);
		m_MeshBuffer = device->createBuffer(meshDesc);

		nvrhi::BufferDesc materialDesc;
		materialDesc.setByteSize(sizeof(MaterialBuffer));
		materialDesc.setDebugName("MaterialBuffer");
		materialDesc.cpuAccess = nvrhi::CpuAccessMode::Write;
		materialDesc.setIsConstantBuffer(true);
		m_MaterialBuffer = device->createBuffer(materialDesc);

		nvrhi::BufferDesc lightDesc;
		lightDesc.setByteSize(sizeof(LightBuffer));
		lightDesc.setDebugName("LightBuffer");
		lightDesc.cpuAccess = nvrhi::CpuAccessMode::Write;
		lightDesc.setIsConstantBuffer(true);
		m_LightBuffer = device->createBuffer(lightDesc);
	}

	void Renderer::CreateBindingLayouts()
	{
		nvrhi::IDevice* device = m_Device.GetDevice();

		{
			// Descriptor set 0: per-frame scene data (camera + light). Every
			// stage of every pass reads it from the same set, matching the
			// shaders' layout(set = 0, ...) declarations.
			nvrhi::BindingLayoutDesc desc;
			desc.setVisibility(nvrhi::ShaderType::Vertex | nvrhi::ShaderType::Pixel);
			desc.setRegisterSpaceAndDescriptorSet(0);
			desc.addItem(nvrhi::BindingLayoutItem::ConstantBuffer(0));
			desc.addItem(nvrhi::BindingLayoutItem::ConstantBuffer(1));
			m_PerFrameLayout = device->createBindingLayout(desc);
		}
		{
			// Descriptor set 1: per-object data (mesh + material).
			nvrhi::BindingLayoutDesc desc;
			desc.setVisibility(nvrhi::ShaderType::Vertex | nvrhi::ShaderType::Pixel);
			desc.setRegisterSpaceAndDescriptorSet(1);
			desc.addItem(nvrhi::BindingLayoutItem::ConstantBuffer(0));
			desc.addItem(nvrhi::BindingLayoutItem::ConstantBuffer(1));
			m_PerObjectLayout = device->createBindingLayout(desc);
		}
		{
			// Descriptor set 2: albedo/normal/metallicRoughness plus the three
			// IBL maps and the shadow map. Each sampler shares the slot of its
			// texture, matching the shader's sampler2D declarations.
			nvrhi::BindingLayoutDesc desc;
			desc.setVisibility(nvrhi::ShaderType::Pixel);
			desc.setRegisterSpaceAndDescriptorSet(2);
			for (uint32_t slot = 0; slot < 7; ++slot)
			{
				desc.addItem(nvrhi::BindingLayoutItem::Texture_SRV(slot));
				desc.addItem(nvrhi::BindingLayoutItem::Sampler(slot));
			}
			m_TextureLayout = device->createBindingLayout(desc);
		}
		{
			// Descriptor set 3: the scene depth buffer sampled by SSAO.
			nvrhi::BindingLayoutDesc desc;
			desc.setVisibility(nvrhi::ShaderType::Pixel);
			desc.setRegisterSpaceAndDescriptorSet(3);
			desc.addItem(nvrhi::BindingLayoutItem::Texture_SRV(0));
			desc.addItem(nvrhi::BindingLayoutItem::Sampler(0));
			m_SsaoLayout = device->createBindingLayout(desc);
		}
		{
			// Descriptor set 4: post-process inputs (scene color + occlusion).
			nvrhi::BindingLayoutDesc desc;
			desc.setVisibility(nvrhi::ShaderType::Pixel);
			desc.setRegisterSpaceAndDescriptorSet(4);
			desc.addItem(nvrhi::BindingLayoutItem::Texture_SRV(0));
			desc.addItem(nvrhi::BindingLayoutItem::Sampler(0));
			desc.addItem(nvrhi::BindingLayoutItem::Texture_SRV(1));
			desc.addItem(nvrhi::BindingLayoutItem::Sampler(1));
			m_PostLayout = device->createBindingLayout(desc);
		}
	}

	void Renderer::CreateSamplers()
	{
		nvrhi::IDevice* device = m_Device.GetDevice();

		nvrhi::SamplerDesc repeatDesc;
		repeatDesc.addressU = nvrhi::SamplerAddressMode::Repeat;
		repeatDesc.addressV = nvrhi::SamplerAddressMode::Repeat;
		repeatDesc.addressW = nvrhi::SamplerAddressMode::Repeat;
		m_RepeatSampler = device->createSampler(repeatDesc);

		nvrhi::SamplerDesc clampDesc;
		clampDesc.addressU = nvrhi::SamplerAddressMode::Clamp;
		clampDesc.addressV = nvrhi::SamplerAddressMode::Clamp;
		clampDesc.addressW = nvrhi::SamplerAddressMode::Clamp;
		m_ClampSampler = device->createSampler(clampDesc);
	}

	void Renderer::CreateShadowResources()
	{
		nvrhi::IDevice* device = m_Device.GetDevice();

		nvrhi::TextureDesc shadowDesc;
		shadowDesc.setWidth(c_ShadowMapSize);
		shadowDesc.setHeight(c_ShadowMapSize);
		shadowDesc.setFormat(nvrhi::Format::D32);
		shadowDesc.setDebugName("ShadowMap");
		shadowDesc.isRenderTarget = true;
		// The shadow pass writes this map and every lit fragment samples it
		// before the frame ends, so ShaderResource is the state it is genuinely
		// left in. Without an initial state nvrhi seeds tracking at Unknown and
		// has no prior state to barrier from, logging "Unknown prior state" on
		// the map's first use every frame.
		shadowDesc.enableAutomaticStateTracking(nvrhi::ResourceStates::ShaderResource);
		m_ShadowMap = device->createTexture(shadowDesc);

		nvrhi::FramebufferDesc framebufferDesc;
		framebufferDesc.setDepthAttachment(m_ShadowMap.Get());
		m_ShadowFramebuffer = device->createFramebuffer(framebufferDesc);
	}

	void Renderer::UpdateRenderTargets()
	{
		nvrhi::IDevice* device = m_Device.GetDevice();

		const uint32_t width = m_Device.GetWidth();
		const uint32_t height = m_Device.GetHeight();
		if (width == 0 || height == 0)
			return;
		if (width == m_RenderTargetWidth && height == m_RenderTargetHeight && m_SceneColor.Get() != nullptr)
			return;

		m_RenderTargetWidth = width;
		m_RenderTargetHeight = height;

		m_SceneColor = nullptr;
		m_SceneDepth = nullptr;
		m_OcclusionTexture = nullptr;
		m_SceneFramebuffer = nullptr;
		m_SsaoFramebuffer = nullptr;

		nvrhi::TextureDesc colorDesc;
		colorDesc.setWidth(width);
		colorDesc.setHeight(height);
		colorDesc.setFormat(nvrhi::Format::RGBA16_FLOAT);
		colorDesc.setDebugName("SceneColor");
		colorDesc.isRenderTarget = true;
		// Sampled by SSAO and the tone mapper before the frame ends - see
		// CreateShadowResources for why the initial state has to be set.
		colorDesc.enableAutomaticStateTracking(nvrhi::ResourceStates::ShaderResource);
		m_SceneColor = device->createTexture(colorDesc);

		nvrhi::TextureDesc depthDesc;
		depthDesc.setWidth(width);
		depthDesc.setHeight(height);
		depthDesc.setFormat(nvrhi::Format::D32);
		depthDesc.setDebugName("SceneDepth");
		depthDesc.isRenderTarget = true;
		// Sampled by SSAO before the frame ends; see CreateShadowResources.
		depthDesc.enableAutomaticStateTracking(nvrhi::ResourceStates::ShaderResource);
		m_SceneDepth = device->createTexture(depthDesc);

		nvrhi::TextureDesc occlusionDesc;
		occlusionDesc.setWidth(width);
		occlusionDesc.setHeight(height);
		occlusionDesc.setFormat(nvrhi::Format::R8_UNORM);
		occlusionDesc.setDebugName("Occlusion");
		occlusionDesc.isRenderTarget = true;
		// Sampled by the tone mapper before the frame ends; see
		// CreateShadowResources.
		occlusionDesc.enableAutomaticStateTracking(nvrhi::ResourceStates::ShaderResource);
		m_OcclusionTexture = device->createTexture(occlusionDesc);

		nvrhi::FramebufferDesc sceneFramebufferDesc;
		sceneFramebufferDesc.addColorAttachment(m_SceneColor.Get());
		sceneFramebufferDesc.setDepthAttachment(m_SceneDepth.Get());
		m_SceneFramebuffer = device->createFramebuffer(sceneFramebufferDesc);

		nvrhi::FramebufferDesc ssaoFramebufferDesc;
		ssaoFramebufferDesc.addColorAttachment(m_OcclusionTexture.Get());
		m_SsaoFramebuffer = device->createFramebuffer(ssaoFramebufferDesc);
	}

	void Renderer::UploadLightBuffer()
	{
		LightBuffer light;
		light.DirectionAndIntensity = m_DirectionalLightAndIntensity;
		light.Color = m_DirectionalLightColor;
		light.LightViewProjection = m_ShadowViewProjection;
		// x: depth bias, y: shadow texel size, z: PCF radius in texels,
		// w: 1 when the shadow pass ran and shadows are valid.
		light.ShadowParams =
		    glm::vec4(0.02f, 1.0f / static_cast<float>(c_ShadowMapSize), 1.0f, m_ShadowViewProjectionSet ? 1.0f : 0.0f);
		UpdateUniform(m_LightBuffer.Get(), &light, sizeof(LightBuffer));
	}

	nvrhi::ViewportState Renderer::MakeViewportState(float width, float height)
	{
		nvrhi::ViewportState viewportState;
		viewportState.addViewportAndScissorRect(nvrhi::Viewport(width, height));
		return viewportState;
	}

	void Renderer::RecordShadowPass(nvrhi::CommandListHandle& commandList)
	{
		if (!m_ShadowViewProjectionSet || m_ShadowPipeline.Get() == nullptr)
			return;

		const nvrhi::TextureSubresourceSet entireShadowMap(0, nvrhi::TextureSubresourceSet::AllMipLevels, 0,
		                                                   nvrhi::TextureSubresourceSet::AllArraySlices);
		commandList->clearDepthStencilTexture(m_ShadowMap.Get(), entireShadowMap, true, 1.0f, false, 0);

		std::vector<nvrhi::BindingSetHandle> liveSets;

		for (const MeshDrawCommand& draw : m_Draws)
		{
			if (draw.Mesh == nullptr)
				continue;

			// The shadow pass only needs the model matrix; the material
			// buffer is uploaded anyway so the shared per-object layout stays
			// fully bound.
			UpdateUniform(m_MeshBuffer.Get(), &draw.Model, sizeof(glm::mat4));

			MaterialBuffer material;
			material.AlbedoFactor = draw.AlbedoFactor;
			material.MetallicFactor = draw.MetallicFactor;
			material.RoughnessFactor = draw.RoughnessFactor;
			UpdateUniform(m_MaterialBuffer.Get(), &material, sizeof(MaterialBuffer));

			nvrhi::GraphicsState state;
			state.setPipeline(m_ShadowPipeline.Get())
			    .setFramebuffer(m_ShadowFramebuffer.Get())
			    .setViewport(MakeViewportState(static_cast<float>(c_ShadowMapSize), static_cast<float>(c_ShadowMapSize)))
			    .addBindingSet(m_PerFrameSet.Get());

			nvrhi::BindingSetDesc objectSetDesc;
			objectSetDesc.bindings.push_back(nvrhi::BindingSetItem::ConstantBuffer(0, m_MeshBuffer.Get()));
			objectSetDesc.bindings.push_back(nvrhi::BindingSetItem::ConstantBuffer(1, m_MaterialBuffer.Get()));
			const nvrhi::BindingSetHandle objectSet =
			    m_Device.GetDevice()->createBindingSet(objectSetDesc, m_PerObjectLayout.Get());
			state.addBindingSet(objectSet.Get());
			liveSets.push_back(objectSet);

			state.addVertexBuffer(nvrhi::VertexBufferBinding().setBuffer(draw.Mesh->GetVertexBuffer()).setSlot(0).setOffset(0));
			state.setIndexBuffer(nvrhi::IndexBufferBinding()
			                         .setBuffer(draw.Mesh->GetIndexBuffer())
			                         .setFormat(nvrhi::Format::R32_UINT)
			                         .setOffset(0));

			commandList->setGraphicsState(state);

			nvrhi::DrawArguments drawArguments;
			drawArguments.setVertexCount(draw.Mesh->GetIndexCount());
			commandList->drawIndexed(drawArguments);
		}
	}

	void Renderer::RecordScenePass(nvrhi::CommandListHandle& commandList)
	{
		nvrhi::IDevice* device = m_Device.GetDevice();

		const nvrhi::TextureSubresourceSet entireTarget(0, nvrhi::TextureSubresourceSet::AllMipLevels, 0,
		                                                nvrhi::TextureSubresourceSet::AllArraySlices);
		commandList->clearTextureFloat(m_SceneColor.Get(), entireTarget, nvrhi::Color(0.0f, 0.0f, 0.0f, 1.0f));
		commandList->clearDepthStencilTexture(m_SceneDepth.Get(), entireTarget, true, 1.0f, false, 0);

		const auto textureOrNull = [](const Texture* texture)
		{
			return texture != nullptr ? texture->GetTexture() : nullptr;
		};

		std::vector<nvrhi::BindingSetHandle> liveSets;

		for (const MeshDrawCommand& draw : m_Draws)
		{
			if (draw.Mesh == nullptr)
				continue;

			MaterialBuffer material;
			material.AlbedoFactor = draw.AlbedoFactor;
			material.MetallicFactor = draw.MetallicFactor;
			material.RoughnessFactor = draw.RoughnessFactor;
			UpdateUniform(m_MeshBuffer.Get(), &draw.Model, sizeof(glm::mat4));
			UpdateUniform(m_MaterialBuffer.Get(), &material, sizeof(MaterialBuffer));

			nvrhi::GraphicsState state;
			state.setPipeline(m_Pipeline.Get())
			    .setFramebuffer(m_SceneFramebuffer.Get())
			    .setViewport(
			        MakeViewportState(static_cast<float>(m_RenderTargetWidth), static_cast<float>(m_RenderTargetHeight)))
			    .addBindingSet(m_PerFrameSet.Get());

			nvrhi::BindingSetDesc objectSetDesc;
			objectSetDesc.bindings.push_back(nvrhi::BindingSetItem::ConstantBuffer(0, m_MeshBuffer.Get()));
			objectSetDesc.bindings.push_back(nvrhi::BindingSetItem::ConstantBuffer(1, m_MaterialBuffer.Get()));
			const nvrhi::BindingSetHandle objectSet = device->createBindingSet(objectSetDesc, m_PerObjectLayout.Get());
			state.addBindingSet(objectSet.Get());
			liveSets.push_back(objectSet);

			nvrhi::BindingSetDesc textureSetDesc;
			AddTextureBinding(textureSetDesc, 0, textureOrNull(draw.AlbedoTexture), m_RepeatSampler);
			AddTextureBinding(textureSetDesc, 1, textureOrNull(draw.NormalTexture), m_RepeatSampler);
			AddTextureBinding(textureSetDesc, 2, textureOrNull(draw.MetallicRoughnessTexture), m_RepeatSampler);
			AddTextureBinding(textureSetDesc, 3, m_Environment->GetIrradianceMap().Get(), m_ClampSampler);
			AddTextureBinding(textureSetDesc, 4, m_Environment->GetPrefilteredMap().Get(), m_ClampSampler);
			AddTextureBinding(textureSetDesc, 5, m_Environment->GetBrdfLut().Get(), m_ClampSampler);
			AddTextureBinding(textureSetDesc, 6, m_ShadowMap.Get(), m_ClampSampler);
			const nvrhi::BindingSetHandle textureSet = device->createBindingSet(textureSetDesc, m_TextureLayout.Get());
			state.addBindingSet(textureSet.Get());
			liveSets.push_back(textureSet);

			state.addVertexBuffer(nvrhi::VertexBufferBinding().setBuffer(draw.Mesh->GetVertexBuffer()).setSlot(0).setOffset(0));
			state.setIndexBuffer(nvrhi::IndexBufferBinding()
			                         .setBuffer(draw.Mesh->GetIndexBuffer())
			                         .setFormat(nvrhi::Format::R32_UINT)
			                         .setOffset(0));

			commandList->setGraphicsState(state);

			nvrhi::DrawArguments drawArguments;
			drawArguments.setVertexCount(draw.Mesh->GetIndexCount());
			commandList->drawIndexed(drawArguments);
		}
	}

	void Renderer::RecordSsaoPass(nvrhi::CommandListHandle& commandList)
	{
		if (m_SsaoPipeline.Get() == nullptr)
			return;

		nvrhi::GraphicsState state;
		state.setPipeline(m_SsaoPipeline.Get())
		    .setFramebuffer(m_SsaoFramebuffer.Get())
		    .setViewport(MakeViewportState(static_cast<float>(m_RenderTargetWidth), static_cast<float>(m_RenderTargetHeight)))
		    .addBindingSet(m_PerFrameSet.Get());

		nvrhi::BindingSetDesc depthSetDesc;
		AddTextureBinding(depthSetDesc, 0, m_SceneDepth.Get(), m_ClampSampler);
		const nvrhi::BindingSetHandle depthSet = m_Device.GetDevice()->createBindingSet(depthSetDesc, m_SsaoLayout.Get());
		state.addBindingSet(depthSet.Get());

		commandList->setGraphicsState(state);

		// The fullscreen vertex shader emits one oversized triangle; there is
		// no vertex or index buffer to bind.
		nvrhi::DrawArguments drawArguments;
		drawArguments.setVertexCount(3);
		commandList->draw(drawArguments);
	}

	void Renderer::RecordPresentPass(nvrhi::CommandListHandle& commandList)
	{
		if (m_TonemapPipeline.Get() == nullptr)
			return;

		nvrhi::GraphicsState state;
		state.setPipeline(m_TonemapPipeline.Get())
		    .setFramebuffer(m_Framebuffer.Get())
		    .setViewport(MakeViewportState(static_cast<float>(m_Device.GetWidth()), static_cast<float>(m_Device.GetHeight())));

		nvrhi::BindingSetDesc postSetDesc;
		AddTextureBinding(postSetDesc, 0, m_SceneColor.Get(), m_ClampSampler);
		AddTextureBinding(postSetDesc, 1, m_OcclusionTexture.Get(), m_ClampSampler);
		const nvrhi::BindingSetHandle postSet = m_Device.GetDevice()->createBindingSet(postSetDesc, m_PostLayout.Get());
		state.addBindingSet(postSet.Get());

		commandList->setGraphicsState(state);

		nvrhi::DrawArguments drawArguments;
		drawArguments.setVertexCount(3);
		commandList->draw(drawArguments);
	}

	void Renderer::UpdateUniform(nvrhi::IBuffer* buffer, const void* data, size_t size)
	{
		nvrhi::IDevice* device = m_Device.GetDevice();
		void* mapped = device->mapBuffer(buffer, nvrhi::CpuAccessMode::Write);
		std::memcpy(mapped, data, size);
		device->unmapBuffer(buffer);
	}

	void Renderer::AddTextureBinding(nvrhi::BindingSetDesc& desc,
	                                 uint32_t slot,
	                                 nvrhi::ITexture* texture,
	                                 nvrhi::SamplerHandle& sampler)
	{
		if (texture == nullptr)
			texture = m_WhiteTexture->GetTexture();
		desc.bindings.push_back(nvrhi::BindingSetItem::Texture_SRV(slot, texture));
		desc.bindings.push_back(nvrhi::BindingSetItem::Sampler(slot, sampler.Get()));
	}
}
