#pragma once

#include "Foundry/Core/Base.h"
#include "Foundry/Platform/KeyCodes.h"

#include <GLFW/glfw3.h>

#include <array>

#include <glm/glm.hpp>

namespace Foundry
{
	// Per-frame input state. Application calls Update once per frame (after
	// glfwPollEvents); queries read the current frame's state. Pressed /
	// released edges are computed against the previous frame's state.
	//
	// Scroll offset accumulates between frames via Input::AddScrollOffset
	// (fed by the window scroll callback) and is snapshotted per frame.
	class Input
	{
	public:
		static bool IsKeyDown(const KeyCode code);     // Held right now.
		static bool IsKeyPressed(const KeyCode code);  // Went down this frame.
		static bool IsKeyReleased(const KeyCode code); // Went up this frame.

		static bool IsMouseDown(const MouseCode button);
		static bool IsMousePressed(const MouseCode button);
		static bool IsMouseReleased(const MouseCode button);

		static glm::vec2 GetMousePosition();
		static glm::vec2 GetMouseDelta();
		static glm::vec2 GetScrollOffset(); // This frame's accumulated scroll.

		// Feeds the per-frame scroll accumulator; called by the window
		// scroll callback between frames.
		static void AddScrollOffset(const float x, const float y);

		// Reads GLFW state and recomputes edges. Called by Application once
		// per frame, after glfwPollEvents.
		static void Update(GLFWwindow* window);

		// Clears all state (used by tests).
		static void Reset();

	private:
		static constexpr int s_MaxKeys = 512;        // GLFW keys live in [-1, ~350]; indexed by code + 1.
		static constexpr int s_MaxMouseButtons = 16; // Indexed by button number (1-based).

		static inline std::array<bool, s_MaxKeys> s_KeyState{};
		static inline std::array<bool, s_MaxKeys> s_KeyStatePrevious{};
		static inline std::array<bool, s_MaxMouseButtons> s_MouseState{};
		static inline std::array<bool, s_MaxMouseButtons> s_MouseStatePrevious{};
		static inline glm::vec2 s_MousePosition{};
		static inline glm::vec2 s_MousePositionPrevious{};
		static inline glm::vec2 s_ScrollAccumulator{}; // Fed by the scroll callback.
		static inline glm::vec2 s_ScrollOffset{};      // Snapshot for this frame.

		static bool ReadKeyState(GLFWwindow* window, const int index);
		static bool ReadMouseState(GLFWwindow* window, const int index);
	};
}