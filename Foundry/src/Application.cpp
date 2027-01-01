#include "fpch.h"

#include "Foundry/Core/Application.h"

#include "Foundry/Platform/Events.h"
#include "Foundry/Platform/Input.h"

#include <chrono>

namespace Foundry
{
	Application::Application(const Specification& specification)
	    : m_Specification(specification)
	    , m_Window(WindowSpecification{.m_Name = specification.m_Name,
	                                   .m_Width = specification.m_Width,
	                                   .m_Height = specification.m_Height,
	                                   .m_VSync = specification.m_VSync,
	                                   .m_Headless = specification.m_Headless})
	{
		SubscribeToEvents();
	}

	Application::~Application() {}

	void Application::Run()
	{
		auto lastFrameTime = std::chrono::steady_clock::now();

		while (m_Running)
		{
			glfwPollEvents();
			Input::Update(m_Window.GetHandle());

			const auto now = std::chrono::steady_clock::now();
			const float time = std::chrono::duration<float>(now - lastFrameTime).count();
			lastFrameTime = now;

			OnUpdate({time});
		}
	}

	void Application::SubscribeToEvents()
	{
		GetEventBus<WindowCloseEvent>().Subscribe(
		    [this](const WindowCloseEvent&)
		    {
			    m_Running = false;
		    });
	}
}