#version 450

// Hemisphere SSAO from the scene depth buffer. Reconstructs view-space
// positions with the camera's inverse view-projection, then compares each
// kernel sample against the depth at its projected screen position.
layout(location = 0) in vec2 inTexCoord;

layout(location = 0) out float outOcclusion;

layout(set = 0, binding = 0) uniform CameraBuffer
{
	mat4 viewProjection;
	vec3 cameraPosition;
	mat4 inverseViewProjection;
} camera;

layout(set = 3, binding = 0) uniform sampler2D depthTexture;

const float c_Radius = 0.5;
const float c_Bias = 0.02;
const int c_SampleCount = 16;

// Hemisphere-aligned kernel samples in view space (z toward the viewer).
const vec3 c_Kernel[c_SampleCount] = vec3[c_SampleCount](
	vec3( 0.19,  0.31,  0.93), vec3(-0.42,  0.17,  0.89),
	vec3( 0.08, -0.47,  0.88), vec3(-0.21, -0.23,  0.95),
	vec3( 0.55,  0.05,  0.83), vec3(-0.09,  0.58,  0.81),
	vec3( 0.31, -0.35,  0.88), vec3(-0.51, -0.31,  0.80),
	vec3( 0.13,  0.11,  0.98), vec3(-0.17,  0.41,  0.90),
	vec3( 0.47,  0.29,  0.83), vec3(-0.39, -0.09,  0.92),
	vec3( 0.05, -0.61,  0.79), vec3(-0.63,  0.23,  0.74),
	vec3( 0.27,  0.49,  0.83), vec3(-0.25, -0.52,  0.82));

// Reconstructs the view-space position of a depth-buffer texel.
vec3 ViewPosition(vec2 texCoord, float depth)
{
	const vec4 clip = vec4(texCoord * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
	const vec4 view = camera.inverseViewProjection * clip;
	return view.xyz / view.w;
}

void main()
{
	const float depth = texture(depthTexture, inTexCoord).r;
	if (depth >= 1.0)
	{
		outOcclusion = 1.0;
		return;
	}

	const vec3 viewPos = ViewPosition(inTexCoord, depth);

	// Screen-space derivatives give a tangent basis without normals.
	const vec3 dp1 = dFdx(viewPos);
	const vec3 dp2 = dFdy(viewPos);
	vec3 normal = normalize(cross(dp1, dp2));
	vec3 tangent = normalize(dp1 - normal * dot(normal, dp1));
	vec3 bitangent = cross(normal, tangent);

	// Per-pixel rotation keeps the sampling pattern from banding.
	const float angle = fract(sin(dot(inTexCoord, vec2(12.9898, 78.233))) * 43758.5453) * 6.2831853;
	const float cosAngle = cos(angle);
	const float sinAngle = sin(angle);
	const vec3 rotatedTangent = normalize(tangent * cosAngle + bitangent * sinAngle);
	const vec3 rotatedBitangent = normalize(bitangent * cosAngle - tangent * sinAngle);
	tangent = rotatedTangent;
	bitangent = rotatedBitangent;

	float occlusion = 0.0;
	for (int i = 0; i < c_SampleCount; ++i)
	{
		const vec3 samplePosition = viewPos
			+ (tangent * c_Kernel[i].x + bitangent * c_Kernel[i].y + normal * c_Kernel[i].z) * c_Radius;

		const vec4 clip = camera.viewProjection * vec4(samplePosition, 1.0);
		const vec2 sampleTexCoord = clip.xy / clip.w * 0.5 + 0.5;
		if (sampleTexCoord.x < 0.0 || sampleTexCoord.x > 1.0
			|| sampleTexCoord.y < 0.0 || sampleTexCoord.y > 1.0)
			continue;

		const float sampleDepth = texture(depthTexture, sampleTexCoord).r;
		const vec3 sampleViewPos = ViewPosition(sampleTexCoord, sampleDepth);
		// View-space z grows toward the camera, so a surface occludes a
		// sample when it sits closer than the sample point.
		occlusion += sampleViewPos.z > samplePosition.z + c_Bias ? 1.0 : 0.0;
	}

	outOcclusion = 1.0 - occlusion / float(c_SampleCount);
}