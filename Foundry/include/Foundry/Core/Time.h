#pragma once

namespace Foundry
{
	// Engine clock helpers.
	class Time
	{
	public:
		// Seconds since the Unix epoch (UTC).
		static double GetTime();
	};
}