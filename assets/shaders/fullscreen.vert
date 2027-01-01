#version 450

// Vertex-less fullscreen triangle used by the SSAO and tonemap passes.
// The three vertices oversize the clip-space quad so a single draw covers
// the whole framebuffer without a vertex buffer.
layout(location = 0) out vec2 outTexCoord;

void main()
{
	const vec2 positions[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
	const vec2 position = positions[gl_VertexIndex];

	gl_Position = vec4(position, 0.0, 1.0);
	outTexCoord = position * 0.5 + 0.5;
}