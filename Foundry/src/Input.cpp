#include "fpch.h"

#include "Foundry/Platform/Input.h"

namespace Foundry
{
	bool Input::IsKeyDown(const KeyCode code)
	{
		return code >= -1 && code < s_MaxKeys - 1 && s_KeyState[code + 1];
	}

	bool Input::IsKeyPressed(const KeyCode code)
	{
		if (code < -1 || code >= s_MaxKeys - 1)
			return false;
		const int index = code + 1;
		return s_KeyState[index] && !s_KeyStatePrevious[index];
	}

	bool Input::IsKeyReleased(const KeyCode code)
	{
		if (code < -1 || code >= s_MaxKeys - 1)
			return false;
		const int index = code + 1;
		return !s_KeyState[index] && s_KeyStatePrevious[index];
	}

	bool Input::IsMouseDown(const MouseCode button)
	{
		return button >= 1 && button < s_MaxMouseButtons && s_MouseState[button];
	}

	bool Input::IsMousePressed(const MouseCode button)
	{
		if (button < 1 || button >= s_MaxMouseButtons)
			return false;
		return s_MouseState[button] && !s_MouseStatePrevious[button];
	}

	bool Input::IsMouseReleased(const MouseCode button)
	{
		if (button < 1 || button >= s_MaxMouseButtons)
			return false;
		return !s_MouseState[button] && s_MouseStatePrevious[button];
	}

	glm::vec2 Input::GetMousePosition()
	{
		return s_MousePosition;
	}

	glm::vec2 Input::GetMouseDelta()
	{
		return s_MousePosition - s_MousePositionPrevious;
	}

	glm::vec2 Input::GetScrollOffset()
	{
		return s_ScrollOffset;
	}

	void Input::Update(GLFWwindow* window)
	{
		for (int i = 0; i < s_MaxKeys; ++i)
		{
			s_KeyStatePrevious[i] = s_KeyState[i];
			s_KeyState[i] = ReadKeyState(window, i);
		}

		for (int i = 0; i < s_MaxMouseButtons; ++i)
		{
			s_MouseStatePrevious[i] = s_MouseState[i];
			s_MouseState[i] = ReadMouseState(window, i);
		}

		double x = 0.0;
		double y = 0.0;
		if (window)
			glfwGetCursorPos(window, &x, &y);
		s_MousePositionPrevious = s_MousePosition;
		s_MousePosition = {static_cast<float>(x), static_cast<float>(y)};

		s_ScrollOffset = s_ScrollAccumulator;
		s_ScrollAccumulator = {0.0f, 0.0f};
	}

	void Input::Reset()
	{
		s_KeyState.fill(false);
		s_KeyStatePrevious.fill(false);
		s_MouseState.fill(false);
		s_MouseStatePrevious.fill(false);
		s_MousePosition = {0.0f, 0.0f};
		s_MousePositionPrevious = {0.0f, 0.0f};
		s_ScrollAccumulator = {0.0f, 0.0f};
		s_ScrollOffset = {0.0f, 0.0f};
	}

	void Input::AddScrollOffset(const float x, const float y)
	{
		s_ScrollAccumulator += glm::vec2(x, y);
	}

	bool Input::ReadKeyState(GLFWwindow* window, const int index)
	{
		if (!window)
			return false;
		return glfwGetKey(window, index - 1) == GLFW_PRESS;
	}

	bool Input::ReadMouseState(GLFWwindow* window, const int index)
	{
		if (!window)
			return false;
		return glfwGetMouseButton(window, index) == GLFW_PRESS;
	}
}