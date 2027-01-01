#pragma once

namespace Foundry
{
	// Per-frame timing values handed to update callbacks.
	struct Timestep
	{
		float m_Time = 0.0f; // Seconds elapsed since the previous frame.
	};
}