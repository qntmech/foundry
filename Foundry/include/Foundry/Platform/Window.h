#pragma once

#include "Foundry/Core/Base.h"
#include "Foundry/Platform/KeyCodes.h"

#include <GLFW/glfw3.h>

#include <string>

namespace Foundry
{
	struct WindowSpecification
	{
		std::string m_Name = "Foundry";
		int m_Width = 1280;
		int m_Height = 720;
		bool m_VSync = true;
		bool m_Headless = false; // Hidden window (automation / CI).
	};

	// Thin GLFW window wrapper. Callbacks publish events on the typed event
	// buses (see Foundry/Platform/Events.h).
	class Window
	{
	public:
		explicit Window(const WindowSpecification& specification);
		~Window();

		// Non-copyable, non-movable: owns a GLFW window.
		Window(const Window&) = delete;
		Window& operator=(const Window&) = delete;

		GLFWwindow* GetHandle() const { return m_Handle; }

		const std::string& GetName() const { return m_Data.m_Name; }
		int GetWidth() const { return m_Data.m_Width; }
		int GetHeight() const { return m_Data.m_Height; }

		void SetVSync(const bool enabled);

	private:
		struct WindowData
		{
			std::string m_Name;
			int m_Width = 0;
			int m_Height = 0;
			bool m_VSync = false;
		};

		static void OnFramebufferSizeCallback(GLFWwindow* handle, int width, int height);
		static void OnCloseCallback(GLFWwindow* handle);
		static void OnKeyCallback(GLFWwindow* handle, int key, int scancode, int action, int mods);
		static void OnMouseButtonCallback(GLFWwindow* handle, int button, int action, int mods);
		static void OnCursorPosCallback(GLFWwindow* handle, double x, double y);
		static void OnScrollCallback(GLFWwindow* handle, double x, double y);

		GLFWwindow* m_Handle = nullptr;
		WindowData m_Data;
	};
}