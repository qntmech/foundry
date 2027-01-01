#pragma once

#include "Foundry/Platform/KeyCodes.h"

namespace Foundry
{
	struct WindowCloseEvent
	{
	};

	struct WindowResizeEvent
	{
		WindowResizeEvent(int width, int height) : m_Width(width), m_Height(height) {}

		int m_Width;
		int m_Height;
	};

	struct KeyPressedEvent
	{
		KeyPressedEvent(KeyCode keyCode) : m_KeyCode(keyCode) {}

		KeyCode m_KeyCode;
	};

	struct KeyReleasedEvent
	{
		KeyReleasedEvent(KeyCode keyCode) : m_KeyCode(keyCode) {}

		KeyCode m_KeyCode;
	};

	struct MouseButtonPressedEvent
	{
		MouseButtonPressedEvent(MouseCode mouseCode) : m_MouseCode(mouseCode) {}

		MouseCode m_MouseCode;
	};

	struct MouseButtonReleasedEvent
	{
		MouseButtonReleasedEvent(MouseCode mouseCode) : m_MouseCode(mouseCode) {}

		MouseCode m_MouseCode;
	};

	struct MouseMovedEvent
	{
		MouseMovedEvent(float x, float y) : m_X(x), m_Y(y) {}

		float m_X;
		float m_Y;
	};

	struct MouseScrollEvent
	{
		MouseScrollEvent(float x, float y) : m_X(x), m_Y(y) {}

		float m_X;
		float m_Y;
	};
}