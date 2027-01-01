#include "Foundry/Renderer/Shader.h"

#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>
#include <SPIRV/GlslangToSpv.h>

#include <vector>

namespace Foundry
{
	namespace
	{
		// glslang wants a process-wide initialization; run it once on first use.
		void EnsureGlslangInitialized()
		{
			static const bool initialized = []
			{
				glslang::InitializeProcess();
				return true;
			}();
			(void)initialized;
		}

		EShLanguage ToGlslangStage(nvrhi::ShaderType shaderType)
		{
			switch (shaderType)
			{
				case nvrhi::ShaderType::Vertex:
					return EShLangVertex;
				case nvrhi::ShaderType::Hull:
					return EShLangTessControl;
				case nvrhi::ShaderType::Domain:
					return EShLangTessEvaluation;
				case nvrhi::ShaderType::Geometry:
					return EShLangGeometry;
				case nvrhi::ShaderType::Pixel:
					return EShLangFragment;
				case nvrhi::ShaderType::Compute:
					return EShLangCompute;
				default:
					FZ_CORE_ASSERT(false, "Unsupported shader type for GLSL compilation.");
					return EShLangVertex;
			}
		}
	}

	Shader::Shader(nvrhi::IDevice* device,
	               nvrhi::ShaderType shaderType,
	               const std::string& debugName,
	               const std::string& glslSource)
	{
		EnsureGlslangInitialized();

		glslang::TShader shader(ToGlslangStage(shaderType));
		const char* source = glslSource.c_str();
		shader.setStrings(&source, 1);

		const EShMessages messages = static_cast<EShMessages>(EShMsgSpvRules | EShMsgVulkanRules);
		if (!shader.parse(GetDefaultResources(), 450, true, messages))
		{
			FZ_LOG_ERROR("Shader '{0}': GLSL compilation failed:\n{1}", debugName, shader.getInfoLog());
			FZ_CORE_ASSERT(false, "Shader '{0}' failed to compile.", debugName);
			return;
		}

		glslang::TIntermediate* intermediate = shader.getIntermediate();
		FZ_CORE_ASSERT(intermediate != nullptr, "Shader '{0}' produced no intermediate representation.", debugName);

		std::vector<uint32_t> spirv;
		glslang::GlslangToSpv(*intermediate, spirv);

		nvrhi::ShaderDesc desc;
		desc.setShaderType(shaderType);
		desc.setDebugName(debugName);

		m_Handle = device->createShader(desc, spirv.data(), spirv.size() * sizeof(uint32_t));
		FZ_CORE_ASSERT(m_Handle.Get() != nullptr, "Device rejected shader '{0}'.", debugName);
	}
}