#version 450

// Final pass: applies ambient occlusion to the HDR scene color, tonemaps
// with the ACES filmic curve and encodes for the sRGB backbuffer.
layout(location = 0) in vec2 inTexCoord;

layout(location = 0) out vec4 outColor;

layout(set = 4, binding = 0) uniform sampler2D sceneTexture;
layout(set = 4, binding = 1) uniform sampler2D occlusionTexture;

const float c_AoStrength = 0.85;

vec3 ACESFilm(vec3 color)
{
	const mat3 acesIn = mat3(
		0.59719, 0.07600, 0.02840,
		0.35458, 0.90834, 0.13383,
		0.04823, 0.01566, 0.83777);
	const mat3 acesOut = mat3(
		 1.60475, -0.10208, -0.00327,
		-0.53108,  1.10813, -0.07276,
		-0.07367, -0.00605,  1.07602);

	const vec3 mapped = acesIn * color;
	const vec3 rrt = mapped * (mapped + 0.0245786) - 0.000090537;
	const vec3 rrtOpposite = mapped * (0.983729 * mapped + 0.4329510) + 0.238081;
	return clamp(acesOut * (rrt / rrtOpposite), 0.0, 1.0);
}

void main()
{
	const vec3 hdr = texture(sceneTexture, inTexCoord).rgb;
	const float occlusion = texture(occlusionTexture, inTexCoord).r;

	vec3 color = ACESFilm(hdr);
	color *= mix(1.0, occlusion, c_AoStrength);
	outColor = vec4(pow(max(color, vec3(0.0)), vec3(1.0 / 2.2)), 1.0);
}