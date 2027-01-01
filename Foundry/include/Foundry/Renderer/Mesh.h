#pragma once

#include <Foundry/Core/Base.h>

#include <glm/glm.hpp>
#include <nvrhi/nvrhi.h>

#include <cstdint>
#include <string>
#include <vector>

namespace Foundry
{
	// The engine's standard mesh vertex: PBR position/normal plus a texture
	// coordinate. Matches the layout the built-in shaders and glTF import
	// expect.
	struct Vertex
	{
		glm::vec3 Position;
		glm::vec3 Normal;
		glm::vec2 TexCoord;
	};

	// GPU-side mesh: vertex and index buffers uploaded once at creation.
	// Ownership stays with the mesh; the scene references it through
	// MeshRendererComponent.
	class Mesh
	{
	public:
		Mesh(nvrhi::IDevice* device,
		     const std::string& debugName,
		     const std::vector<Vertex>& vertices,
		     const std::vector<uint32_t>& indices);

		nvrhi::IBuffer* GetVertexBuffer() const { return m_VertexBuffer.Get(); }
		nvrhi::IBuffer* GetIndexBuffer() const { return m_IndexBuffer.Get(); }
		uint32_t GetVertexCount() const { return m_VertexCount; }
		uint32_t GetIndexCount() const { return m_IndexCount; }

	private:
		nvrhi::BufferHandle m_VertexBuffer;
		nvrhi::BufferHandle m_IndexBuffer;
		uint32_t m_VertexCount = 0;
		uint32_t m_IndexCount = 0;
	};
}