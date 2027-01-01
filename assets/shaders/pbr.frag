#version 450

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inTexCoord;

layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform CameraBuffer
{
	mat4 viewProjection;
	vec3 cameraPosition;
} camera;

layout(set = 0, binding = 1) uniform LightBuffer
{
	vec4 lightDirectionAndIntensity; // xyz points toward the light, w is intensity
	vec4 lightColor;
	mat4 lightViewProjection;
	vec4 shadowParams; // x: depth bias, y: texel size, z: PCF radius, w: enabled
} light;

layout(set = 1, binding = 1) uniform MaterialBuffer
{
	vec4 albedoFactor;
	float metallicFactor;
	float roughnessFactor;
} material;

layout(set = 2, binding = 0) uniform sampler2D albedoTexture;
layout(set = 2, binding = 1) uniform sampler2D normalTexture;
layout(set = 2, binding = 2) uniform sampler2D metallicRoughnessTexture;
layout(set = 2, binding = 3) uniform samplerCube irradianceTexture;
layout(set = 2, binding = 4) uniform samplerCube prefilteredTexture;
layout(set = 2, binding = 5) uniform sampler2D brdfLutTexture;
layout(set = 2, binding = 6) uniform sampler2D shadowTexture;

const float PI = 3.14159265359;
const float PREFILTER_LOD_MAX = 4.0;

float DistributionGGX(vec3 normal, vec3 halfWay, float roughness)
{
	const float a = roughness * roughness;
	const float a2 = a * a;
	const float nDotH = max(dot(normal, halfWay), 0.0);
	const float nDotH2 = nDotH * nDotH;
	const float denominator = nDotH2 * (a2 - 1.0) + 1.0;
	return a2 / (PI * denominator * denominator);
}

float GeometrySchlickGGX(float nDotV, float roughness)
{
	const float r = roughness + 1.0;
	const float k = (r * r) / 8.0;
	return nDotV / (nDotV * (1.0 - k) + k);
}

float GeometrySmith(vec3 normal, vec3 view, vec3 lightDir, float roughness)
{
	const float nDotV = max(dot(normal, view), 0.0);
	const float nDotL = max(dot(normal, lightDir), 0.0);
	return GeometrySchlickGGX(nDotV, roughness) * GeometrySchlickGGX(nDotL, roughness);
}

vec3 FresnelSchlick(float vDotH, vec3 f0)
{
	return f0 + (1.0 - f0) * pow(clamp(1.0 - vDotH, 0.0, 1.0), 5.0);
}

vec3 FresnelSchlickRoughness(float nDotV, vec3 f0, float roughness)
{
	return f0 + (max(vec3(1.0 - roughness), f0) - f0) * pow(clamp(1.0 - nDotV, 0.0, 1.0), 5.0);
}

// Cotangent-frame normal mapping: derives the TBN basis from screen-space
// derivatives so meshes do not need to carry tangent attributes.
vec3 PerturbNormal(vec3 normal, vec3 position, vec2 texCoord, vec3 normalSample)
{
	const vec3 dp1 = dFdx(position);
	const vec3 dp2 = dFdy(position);
	const vec2 duv1 = dFdx(texCoord);
	const vec2 duv2 = dFdy(texCoord);

	const vec3 tangent = normalize(dp1 * duv2.y - dp2 * duv1.y);
	const vec3 bitangent = cross(normal, tangent);
	const mat3 tbn = mat3(tangent, bitangent, normal);
	return normalize(tbn * normalSample);
}

// 3x3 PCF over the directional light's depth map, with slope-scaled bias.
float ShadowFactor(vec3 worldPos, vec3 normal, vec3 lightDir)
{
	if (light.shadowParams.w < 0.5)
		return 1.0;

	const vec4 lightClip = light.lightViewProjection * vec4(worldPos, 1.0);
	const vec3 projected = lightClip.xyz / lightClip.w * 0.5 + 0.5;
	if (projected.z >= 1.0)
		return 1.0;

	const float nDotL = max(dot(normal, lightDir), 0.0);
	const float bias = light.shadowParams.x * (1.0 - nDotL) + 0.001;
	const float texelSize = light.shadowParams.y;
	const float radius = light.shadowParams.z;

	float visibility = 0.0;
	for (int y = -1; y <= 1; ++y)
	{
		for (int x = -1; x <= 1; ++x)
		{
			const float depth = texture(shadowTexture,
				projected.xy + vec2(float(x), float(y)) * texelSize * radius).r;
			visibility += projected.z - bias <= depth ? 1.0 : 0.0;
		}
	}

	return visibility / 9.0;
}

void main()
{
	const vec3 albedo = pow(texture(albedoTexture, inTexCoord).rgb, vec3(2.2)) * material.albedoFactor.rgb;
	const float metallic = texture(metallicRoughnessTexture, inTexCoord).b * material.metallicFactor;
	const float roughness = max(texture(metallicRoughnessTexture, inTexCoord).g * material.roughnessFactor, 0.05);

	vec3 normal = normalize(inNormal);
	normal = PerturbNormal(normal, inWorldPos, inTexCoord, texture(normalTexture, inTexCoord).rgb * 2.0 - 1.0);

	const vec3 view = normalize(camera.cameraPosition - inWorldPos);
	const vec3 lightDir = normalize(light.lightDirectionAndIntensity.xyz);
	const vec3 halfWay = normalize(view + lightDir);

	const float nDotV = max(dot(normal, view), 0.001);
	const float nDotL = max(dot(normal, lightDir), 0.0);
	const float vDotH = max(dot(view, halfWay), 0.0);

	const vec3 f0 = mix(vec3(0.04), albedo, metallic);
	const vec3 fresnel = FresnelSchlick(vDotH, f0);
	const float distribution = DistributionGGX(normal, halfWay, roughness);
	const float geometry = GeometrySmith(normal, view, lightDir, roughness);
	const vec3 specular = distribution * geometry * fresnel / (4.0 * nDotV * nDotL + 0.0001);

	const vec3 diffuseColor = albedo * (1.0 - metallic);
	const vec3 direct = (diffuseColor / PI + specular) * light.lightColor.rgb
		* light.lightDirectionAndIntensity.w * nDotL * ShadowFactor(inWorldPos, normal, lightDir);

	// Image-based lighting: irradiance for diffuse, prefiltered mips plus the
	// BRDF integration LUT for specular.
	const vec3 irradiance = texture(irradianceTexture, normal).rgb;
	const vec3 prefiltered = textureLod(prefilteredTexture, reflect(-view, normal),
		roughness * PREFILTER_LOD_MAX).rgb;
	const vec2 brdf = texture(brdfLutTexture, vec2(nDotV, roughness)).rg;
	const vec3 iblFresnel = FresnelSchlickRoughness(nDotV, f0, roughness);
	const vec3 indirect = irradiance * diffuseColor
		+ prefiltered * (f0 * brdf.x + brdf.y) * iblFresnel;

	// Linear HDR radiance: tonemapping, occlusion and gamma encoding happen
	// in the fullscreen passes that follow the scene pass.
	outColor = vec4(direct + indirect, 1.0);
}