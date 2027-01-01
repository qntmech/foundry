#pragma once

#include <GLFW/glfw3.h>

namespace Foundry
{
	// Key and mouse button codes mirror the GLFW constants (GLFW_KEY_*,
	// GLFW_MOUSE_BUTTON_*). Plain integers keep the engine independent of
	// GLFW's enum naming across versions.
	using KeyCode = int;
	using MouseCode = int;
}