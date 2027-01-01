#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inTexCoord;

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec2 outTexCoord;

layout(set = 0, binding = 0) uniform CameraBuffer
{
	mat4 viewProjection;
	vec3 cameraPosition;
} camera;

layout(set = 1, binding = 0) uniform MeshBuffer
{
	mat4 model;
} mesh;

void main()
{
	const vec4 worldPos = mesh.model * vec4(inPosition, 1.0);
	outWorldPos = worldPos.xyz;
	outNormal = mat3(mesh.model) * inNormal;
	outTexCoord = inTexCoord;
	gl_Position = camera.viewProjection * worldPos;
}