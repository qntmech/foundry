#include "Foundry/Renderer/Mesh.h"

#include <cstring>

namespace Foundry
{
	Mesh::Mesh(nvrhi::IDevice* device,
	           const std::string& debugName,
	           const std::vector<Vertex>& vertices,
	           const std::vector<uint32_t>& indices)
	{
		FZ_CORE_ASSERT(!vertices.empty(), "Mesh '{0}' has no vertices.", debugName);
		FZ_CORE_ASSERT(!indices.empty(), "Mesh '{0}' has no indices.", debugName);

		const uint64_t vertexBytes = static_cast<uint64_t>(vertices.size()) * sizeof(Vertex);
		nvrhi::BufferDesc vertexDesc;
		vertexDesc.setByteSize(vertexBytes);
		vertexDesc.setDebugName(debugName + " VertexBuffer");
		vertexDesc.setIsVertexBuffer(true);
		vertexDesc.cpuAccess = nvrhi::CpuAccessMode::Write;
		m_VertexBuffer = device->createBuffer(vertexDesc);
		FZ_CORE_ASSERT(m_VertexBuffer.Get() != nullptr, "Failed to create the vertex buffer for '{0}'.", debugName);

		void* vertexData = device->mapBuffer(m_VertexBuffer.Get(), nvrhi::CpuAccessMode::Write);
		std::memcpy(vertexData, vertices.data(), vertexBytes);
		device->unmapBuffer(m_VertexBuffer.Get());

		const uint64_t indexBytes = static_cast<uint64_t>(indices.size()) * sizeof(uint32_t);
		nvrhi::BufferDesc indexDesc;
		indexDesc.setByteSize(indexBytes);
		indexDesc.setDebugName(debugName + " IndexBuffer");
		indexDesc.setIsIndexBuffer(true);
		indexDesc.cpuAccess = nvrhi::CpuAccessMode::Write;
		m_IndexBuffer = device->createBuffer(indexDesc);
		FZ_CORE_ASSERT(m_IndexBuffer.Get() != nullptr, "Failed to create the index buffer for '{0}'.", debugName);

		void* indexData = device->mapBuffer(m_IndexBuffer.Get(), nvrhi::CpuAccessMode::Write);
		std::memcpy(indexData, indices.data(), indexBytes);
		device->unmapBuffer(m_IndexBuffer.Get());

		m_VertexCount = static_cast<uint32_t>(vertices.size());
		m_IndexCount = static_cast<uint32_t>(indices.size());
	}
}