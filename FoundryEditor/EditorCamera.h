#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace FoundryEditor
{
	// The editor viewport's camera, independent of any scene CameraComponent:
	// the viewport always renders through this one so the editor can move
	// around a scene without editing it.
	//
	// Three interaction modes, all driven by the caller (which knows whether
	// the viewport - rather than another ImGui window - owns the mouse):
	//   Orbit  rotate around the focal point; the camera stays on its sphere.
	//   Pan    slide the focal point and the camera in the view plane.
	//   Fly    free movement along the view axes; the focal point follows.
	//
	// Scroll dollies in orbit and pan modes and moves along the view
	// direction in fly mode. Yaw and pitch are stored in degrees so the
	// inspector can show and edit them.
	class EditorCamera
	{
	public:
		EditorCamera() = default;
		explicit EditorCamera(const glm::vec3& position);

		// Everything the camera needs for one frame. MoveDirection is a
		// world-space wish direction (normally normalised); the camera does
		// not know about key codes.
		struct Input
		{
			glm::vec2 MouseDelta{};    // Pixels moved this frame.
			glm::vec3 MoveDirection{}; // Fly-mode movement, world space.
			float ScrollOffset = 0.0f; // Accumulated scroll this frame.
			float DeltaTime = 0.0f;    // Seconds since the previous frame.
			bool Orbit = false;        // Orbit drag held.
			bool Pan = false;          // Pan drag held.
			bool Fly = false;          // Fly mode engaged.
		};

		void OnUpdate(const Input& input);

		// Centres the focal point on a world position, keeping the current
		// orbit distance and orientation.
		void FocusOn(const glm::vec3& target);

		const glm::vec3& GetPosition() const { return m_Position; }
		void SetPosition(const glm::vec3& position);

		const glm::vec3& GetFocalPoint() const { return m_FocalPoint; }

		float GetYaw() const { return m_Yaw; }
		float GetPitch() const { return m_Pitch; }
		void SetYawPitch(const float yaw, const float pitch);

		glm::mat4 GetViewMatrix() const { return m_View; }
		glm::mat4 GetProjectionMatrix() const { return m_Projection; }
		glm::mat4 GetViewProjectionMatrix() const { return m_ViewProjection; }
		const glm::mat4& GetInverseViewProjection() const { return m_InverseViewProjection; }

		float GetFOV() const { return m_FOV; }
		void SetFOV(const float fov)
		{
			m_FOV = fov;
			UpdateMatrices();
		}
		float GetAspectRatio() const { return m_AspectRatio; }
		void SetAspectRatio(const float aspectRatio)
		{
			m_AspectRatio = aspectRatio;
			UpdateMatrices();
		}
		float GetNearClip() const { return m_NearClip; }
		void SetNearClip(const float nearClip)
		{
			m_NearClip = nearClip;
			UpdateMatrices();
		}
		float GetFarClip() const { return m_FarClip; }
		void SetFarClip(const float farClip)
		{
			m_FarClip = farClip;
			UpdateMatrices();
		}

		// Camera axes in world space, used to orient gizmo planes.
		glm::vec3 GetForward() const;
		glm::vec3 GetRight() const;
		glm::vec3 GetUp() const;

		// Distance from the camera to the focal point (orbit radius).
		float GetDistance() const { return m_Distance; }

	private:
		void UpdateRotation();
		void UpdateMatrices();

		glm::vec3 m_Position{5.0f, 4.0f, 5.0f};
		glm::vec3 m_FocalPoint{};
		float m_Yaw = -135.0f;  // Degrees around world up.
		float m_Pitch = -25.0f; // Degrees around the camera's right axis.
		float m_Distance = 7.0f;

		// Cached orientation; recomputed by UpdateRotation.
		glm::quat m_Rotation{1.0f, 0.0f, 0.0f, 0.0f};

		float m_FOV = 45.0f;
		float m_AspectRatio = 16.0f / 9.0f;
		float m_NearClip = 0.1f;
		float m_FarClip = 1000.0f;

		float m_MoveSpeed = 8.0f;
		float m_RotateSpeed = 0.008f; // Radians per pixel.
		float m_PanSpeed = 0.002f;    // View-plane units per pixel per unit distance.
		float m_ZoomSpeed = 0.1f;

		glm::mat4 m_View{};
		glm::mat4 m_Projection{};
		glm::mat4 m_ViewProjection{};
		glm::mat4 m_InverseViewProjection{};
		bool m_MatricesDirty = true;
	};
} // namespace FoundryEditor