#include "fpch.h"

#include "Foundry/Core/Time.h"

#include <chrono>

namespace Foundry
{
	double Time::GetTime()
	{
		const auto now = std::chrono::system_clock::now();
		return std::chrono::duration<double>(now.time_since_epoch()).count();
	}
}