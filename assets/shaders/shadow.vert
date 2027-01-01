#version 450

// Depth-only vertex stage for the directional-light shadow pass. The block
// layout must match the engine's LightBuffer (std140).
layout(location = 0) in vec3 inPosition;

layout(set = 0, binding = 1) uniform LightBuffer
{
	vec4 lightDirectionAndIntensity; // xyz points toward the light, w is intensity
	vec4 lightColor;
	mat4 lightViewProjection;
	vec4 shadowParams;
} light;

void main()
{
	gl_Position = light.lightViewProjection * vec4(inPosition, 1.0);
}