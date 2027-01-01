#include "EditorCamera.h"

#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>

namespace FoundryEditor
{
	EditorCamera::EditorCamera(const glm::vec3& position) : m_Position(position)
	{
		UpdateRotation();
		UpdateMatrices();
	}

	void EditorCamera::OnUpdate(const Input& input)
	{
		const glm::vec3 forward = GetForward();
		const glm::vec3 right = GetRight();
		const glm::vec3 up = GetUp();

		if (input.Fly)
		{
			// Free movement; the focal point tracks the camera so a later
			// switch back to orbit keeps the same framing.
			m_Position += input.MoveDirection * (m_MoveSpeed * input.DeltaTime);
			m_FocalPoint = m_Position + forward * m_Distance;
		}

		if (input.Orbit)
		{
			m_Yaw -= input.MouseDelta.x * m_RotateSpeed;
			m_Pitch -= input.MouseDelta.y * m_RotateSpeed;
			m_Pitch = glm::clamp(m_Pitch, -89.0f, 89.0f);
			UpdateRotation();
		}

		if (input.Pan)
		{
			const glm::vec3 panDelta = (-right * input.MouseDelta.x + up * input.MouseDelta.y) * (m_PanSpeed * m_Distance);
			m_Position += panDelta;
			m_FocalPoint += panDelta;
		}

		if (!input.Fly)
		{
			// Orbit and pan keep the camera on its orbit sphere around the
			// focal point; recompute the position from the stored radius.
			m_Position = m_FocalPoint - forward * m_Distance;
		}

		if (input.ScrollOffset != 0.0f)
		{
			if (input.Fly)
			{
				m_Position += forward * (input.ScrollOffset * m_MoveSpeed);
			}
			else
			{
				m_Distance *= (1.0f - input.ScrollOffset * m_ZoomSpeed);
				m_Distance = glm::clamp(m_Distance, 0.05f, 500.0f);
				m_FocalPoint = m_Position + forward * m_Distance;
			}
		}

		UpdateMatrices();
	}

	void EditorCamera::FocusOn(const glm::vec3& target)
	{
		const glm::vec3 forward = GetForward();
		m_FocalPoint = target;
		m_Position = target - forward * m_Distance;
		UpdateMatrices();
	}

	void EditorCamera::SetPosition(const glm::vec3& position)
	{
		const glm::vec3 offset = position - m_Position;
		m_Position = position;
		m_FocalPoint += offset;
		UpdateMatrices();
	}

	void EditorCamera::SetYawPitch(const float yaw, const float pitch)
	{
		m_Yaw = yaw;
		m_Pitch = glm::clamp(pitch, -89.0f, 89.0f);
		UpdateRotation();

		const glm::vec3 forward = GetForward();
		m_Position = m_FocalPoint - forward * m_Distance;
		UpdateMatrices();
	}

	glm::vec3 EditorCamera::GetForward() const
	{
		return m_Rotation * glm::vec3(0.0f, 0.0f, -1.0f);
	}

	glm::vec3 EditorCamera::GetRight() const
	{
		return m_Rotation * glm::vec3(1.0f, 0.0f, 0.0f);
	}

	glm::vec3 EditorCamera::GetUp() const
	{
		return m_Rotation * glm::vec3(0.0f, 1.0f, 0.0f);
	}

	void EditorCamera::UpdateRotation()
	{
		// Yaw about world up, then pitch about the yawed right axis: the
		// standard first-person ordering, which is also what orbit needs.
		const glm::quat yawRotation = glm::angleAxis(glm::radians(m_Yaw), glm::vec3(0.0f, 1.0f, 0.0f));
		const glm::quat pitchRotation = glm::angleAxis(glm::radians(m_Pitch), glm::vec3(1.0f, 0.0f, 0.0f));
		m_Rotation = yawRotation * pitchRotation;
	}

	void EditorCamera::UpdateMatrices()
	{
		m_View = glm::lookAt(m_Position, m_FocalPoint, glm::vec3(0.0f, 1.0f, 0.0f));
		m_Projection = glm::perspective(glm::radians(m_FOV), m_AspectRatio, m_NearClip, m_FarClip);
		// Vulkan's clip space has +Y down; flip it so the matrices match the
		// engine's GLM convention.
		m_Projection[1][1] *= -1.0f;

		m_ViewProjection = m_Projection * m_View;
		m_InverseViewProjection = glm::inverse(m_ViewProjection);
		m_MatricesDirty = false;
	}
} // namespace FoundryEditor