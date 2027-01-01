#include <Foundry/Scene/Component.h>

#include <Foundry/Scene/Scene.h>

namespace Foundry
{

	Component::Component(Scene& scene, entt::entity entity) : m_Scene(&scene), m_Entity(entity) {}

	void Component::OnUpdate(const Timestep&) {}

} // namespace Foundry