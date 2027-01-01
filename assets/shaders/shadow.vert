#version 450

// Depth-only vertex stage for the directional-light shadow pass. The block
// layouts must match the engine's std140 buffers: LightBuffer lives in set 0
// (the per-frame layout) and MeshBuffer in set 1 (the per-object layout),
// exactly as pbr.vert declares them.
layout(location = 0) in vec3 inPosition;

layout(set = 0, binding = 1) uniform LightBuffer
{
	vec4 lightDirectionAndIntensity; // xyz points toward the light, w is intensity
	vec4 lightColor;
	mat4 lightViewProjection;
	vec4 shadowParams;
} light;

layout(set = 1, binding = 0) uniform MeshBuffer
{
	mat4 model;
} mesh;

void main()
{
	// mesh.model is what places each caster in world space. Without it every
	// shadow collapses onto the origin and the whole scene shares one shadow,
	// which is what this pass did while the model matrix went unread.
	gl_Position = light.lightViewProjection * mesh.model * vec4(inPosition, 1.0);
}