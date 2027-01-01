#pragma once

#include "Foundry/Core/Base.h"
#include "Foundry/Core/Events.h"
#include "Foundry/Core/Timestep.h"
#include "Foundry/Platform/Window.h"

#include <string>

namespace Foundry
{
	// Base application: owns the window and the main loop. Subclasses (the
	// editor, the runtime) override OnUpdate and compose their own systems.
	class Application
	{
	public:
		struct Specification
		{
			std::string m_Name = "Foundry";
			int m_Width = 1280;
			int m_Height = 720;
			bool m_VSync = true;
			bool m_Headless = false; // Hidden window (automation / CI).
		};

		explicit Application(const Specification& specification);
		virtual ~Application();

		// Called once per frame with the elapsed time since the previous
		// frame. Subclasses must implement.
		virtual void OnUpdate(const Timestep& timestep) = 0;

		// Runs the main loop until the window closes.
		void Run();

		Window& GetWindow() { return m_Window; }
		const Specification& GetSpecification() const { return m_Specification; }

	protected:
		Specification m_Specification; // Declared before m_Window: initialized first.
		Window m_Window;
		bool m_Running = true;

	private:
		void SubscribeToEvents();
	};
}