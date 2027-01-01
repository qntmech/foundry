#include <Foundry/Scene/Entity.h>

#include <Foundry/Scene/Scene.h>

namespace Foundry
{

	UUID Entity::GetUUID() const
	{
		return m_Scene ? m_Scene->GetEntityUUID(m_Handle) : UUID{};
	}

	std::string Entity::GetName() const
	{
		return m_Scene ? m_Scene->GetEntityName(m_Handle) : std::string{};
	}

	void Entity::SetName(const std::string& name) const
	{
		if (m_Scene)
			m_Scene->SetEntityName(m_Handle, name);
	}

} // namespace Foundry