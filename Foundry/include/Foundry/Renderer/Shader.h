#pragma once

#include <Foundry/Core/Base.h>

#include <nvrhi/nvrhi.h>

#include <string>

namespace Foundry
{
	// Compiles GLSL to SPIR-V with glslang and wraps the result as an nvrhi
	// shader. The source must carry its own #version directive and a main()
	// entry point; the stage is chosen by shaderType.
	class Shader
	{
	public:
		Shader(nvrhi::IDevice* device,
		       nvrhi::ShaderType shaderType,
		       const std::string& debugName,
		       const std::string& glslSource);

		nvrhi::ShaderHandle GetHandle() const { return m_Handle; }
		nvrhi::IShader* GetShader() const { return m_Handle.Get(); }

	private:
		nvrhi::ShaderHandle m_Handle;
	};
}