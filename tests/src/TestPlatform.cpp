#include <catch2/catch_test_macros.hpp>

#include "Foundry/Core/Application.h"
#include "Foundry/Core/Events.h"
#include "Foundry/Platform/Events.h"
#include "Foundry/Platform/Input.h"

namespace
{
	// Minimal concrete application: counts frames and closes itself after
	// a few, exercising Application + Window + Input end to end.
	class FrameCountingApplication : public Foundry::Application
	{
	public:
		using Foundry::Application::Application;

		void OnUpdate(const Foundry::Timestep&) override
		{
			++m_Frames;
			if (m_Frames >= 3)
				Foundry::GetEventBus<Foundry::WindowCloseEvent>().Publish({});
		}

		int GetFrames() const { return m_Frames; }

	private:
		int m_Frames = 0;
	};
}

TEST_CASE("Input is safe with out-of-range codes and a null window", "[input]")
{
	Foundry::Input::Reset();
	Foundry::Input::Update(nullptr);

	REQUIRE_FALSE(Foundry::Input::IsKeyDown(-1));
	REQUIRE_FALSE(Foundry::Input::IsKeyDown(0));
	REQUIRE_FALSE(Foundry::Input::IsKeyPressed(9999));
	REQUIRE_FALSE(Foundry::Input::IsKeyReleased(9999));
	REQUIRE_FALSE(Foundry::Input::IsMouseDown(0));
	REQUIRE_FALSE(Foundry::Input::IsMousePressed(99));
	REQUIRE_FALSE(Foundry::Input::IsMouseReleased(99));
	REQUIRE(Foundry::Input::GetMousePosition() == glm::vec2{0.0f, 0.0f});
	REQUIRE(Foundry::Input::GetMouseDelta() == glm::vec2{0.0f, 0.0f});
}

TEST_CASE("Input snapshots and resets scroll accumulation", "[input]")
{
	Foundry::Input::Reset();

	Foundry::Input::AddScrollOffset(1.0f, 2.0f);
	Foundry::Input::Update(nullptr);
	REQUIRE(Foundry::Input::GetScrollOffset() == glm::vec2{1.0f, 2.0f});

	// The accumulator is consumed: the next frame reports no scroll.
	Foundry::Input::Update(nullptr);
	REQUIRE(Foundry::Input::GetScrollOffset() == glm::vec2{0.0f, 0.0f});
}

TEST_CASE("Application runs a headless loop until the window closes", "[application]")
{
	Foundry::Application::Specification specification;
	specification.m_Name = "FoundryTests";
	specification.m_Headless = true;
	specification.m_VSync = false;

	FrameCountingApplication application(specification);
	application.Run();

	REQUIRE(application.GetFrames() >= 3);
}