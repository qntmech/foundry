#include "fpch.h"

#include "Foundry/Platform/Window.h"

#include "Foundry/Core/Events.h"
#include "Foundry/Platform/Events.h"
#include "Foundry/Platform/Input.h"

namespace Foundry
{
	Window::Window(const WindowSpecification& specification)
	{
		m_Data.m_Name = specification.m_Name;
		m_Data.m_Width = specification.m_Width;
		m_Data.m_Height = specification.m_Height;
		m_Data.m_VSync = specification.m_VSync;

		// GLFW is initialized once per process.
		static bool s_GLFWInitialized = false;
		if (!s_GLFWInitialized)
		{
			if (glfwInit() != GLFW_TRUE)
				FZ_CORE_ASSERT(false, "glfwInit failed");
			s_GLFWInitialized = true;
			FZ_LOG_INFO("GLFW initialized");
		}

		if (specification.m_Headless)
			glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

		m_Handle =
		    glfwCreateWindow(specification.m_Width, specification.m_Height, specification.m_Name.c_str(), nullptr, nullptr);
		if (!m_Handle)
			FZ_CORE_ASSERT(false, "Failed to create window '{}'", specification.m_Name);

		glfwSetWindowUserPointer(m_Handle, this);

		glfwSetFramebufferSizeCallback(m_Handle, OnFramebufferSizeCallback);
		glfwSetWindowCloseCallback(m_Handle, OnCloseCallback);
		glfwSetKeyCallback(m_Handle, OnKeyCallback);
		glfwSetMouseButtonCallback(m_Handle, OnMouseButtonCallback);
		glfwSetCursorPosCallback(m_Handle, OnCursorPosCallback);
		glfwSetScrollCallback(m_Handle, OnScrollCallback);

		SetVSync(specification.m_VSync);
	}

	Window::~Window()
	{
		glfwDestroyWindow(m_Handle);
	}

	void Window::SetVSync(const bool enabled)
	{
		m_Data.m_VSync = enabled;
		glfwSwapInterval(enabled ? 1 : 0);
	}

	void Window::OnFramebufferSizeCallback(GLFWwindow* handle, int width, int height)
	{
		Window* const self = static_cast<Window*>(glfwGetWindowUserPointer(handle));
		self->m_Data.m_Width = width;
		self->m_Data.m_Height = height;
		GetEventBus<WindowResizeEvent>().Publish({width, height});
	}

	void Window::OnCloseCallback(GLFWwindow* handle)
	{
		(void)handle;
		GetEventBus<WindowCloseEvent>().Publish({});
	}

	void Window::OnKeyCallback(GLFWwindow* handle, int key, int scancode, int action, int mods)
	{
		(void)handle;
		(void)scancode;
		(void)mods;

		if (action == GLFW_PRESS || action == GLFW_REPEAT)
			GetEventBus<KeyPressedEvent>().Publish({key});
		else if (action == GLFW_RELEASE)
			GetEventBus<KeyReleasedEvent>().Publish({key});
	}

	void Window::OnMouseButtonCallback(GLFWwindow* handle, int button, int action, int mods)
	{
		(void)handle;
		(void)action;
		(void)mods;

		if (action == GLFW_PRESS)
			GetEventBus<MouseButtonPressedEvent>().Publish({button});
		else if (action == GLFW_RELEASE)
			GetEventBus<MouseButtonReleasedEvent>().Publish({button});
	}

	void Window::OnCursorPosCallback(GLFWwindow* handle, double x, double y)
	{
		(void)handle;
		GetEventBus<MouseMovedEvent>().Publish({static_cast<float>(x), static_cast<float>(y)});
	}

	void Window::OnScrollCallback(GLFWwindow* handle, double x, double y)
	{
		(void)handle;
		Input::AddScrollOffset(static_cast<float>(x), static_cast<float>(y));
		GetEventBus<MouseScrollEvent>().Publish({static_cast<float>(x), static_cast<float>(y)});
	}
}