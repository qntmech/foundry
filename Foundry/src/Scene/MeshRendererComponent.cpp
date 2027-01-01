#include <Foundry/Scene/MeshRendererComponent.h>

namespace Foundry
{
	nlohmann::json MeshRendererComponent::Serialize() const
	{
		nlohmann::json json;
		json["meshAsset"] = m_MeshAssetPath;
		json["albedoFactor"] = {m_AlbedoFactor.x, m_AlbedoFactor.y, m_AlbedoFactor.z, m_AlbedoFactor.w};
		json["metallicFactor"] = m_MetallicFactor;
		json["roughnessFactor"] = m_RoughnessFactor;
		return json;
	}

	void MeshRendererComponent::Deserialize(const nlohmann::json& json)
	{
		m_MeshAssetPath = json.value("meshAsset", m_MeshAssetPath);
		m_MetallicFactor = json.value("metallicFactor", m_MetallicFactor);
		m_RoughnessFactor = json.value("roughnessFactor", m_RoughnessFactor);

		if (const auto factor = json.find("albedoFactor"); factor != json.end() && factor->size() == 4)
			SetAlbedoFactor(
			    {(*factor)[0].get<float>(), (*factor)[1].get<float>(), (*factor)[2].get<float>(), (*factor)[3].get<float>()});
	}
}