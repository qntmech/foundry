#include "fpch.h"

#include "Foundry/Core/Log.h"

#include <chrono>
#include <cstdio>

namespace Foundry
{
	std::mutex Log::s_Mutex;
	LogLevel Log::s_Level = LogLevel::Info;

	void Log::SetLevel(const LogLevel level)
	{
		s_Level = level;
	}

	LogLevel Log::GetLevel()
	{
		return s_Level;
	}

	void Log::Write(const LogLevel level, std::string_view message)
	{
		if (level < s_Level)
			return;

		// HH:MM:SS.mmm timestamp (UTC).
		const auto now = std::chrono::system_clock::now();
		const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
		const auto totalSeconds = milliseconds / 1000;
		const int hours = static_cast<int>((totalSeconds / 3600) % 24);
		const int minutes = static_cast<int>((totalSeconds / 60) % 60);
		const int seconds = static_cast<int>(totalSeconds % 60);
		const int millis = static_cast<int>(milliseconds % 1000);

		static const char* const LevelNames[] = {"TRACE", "INFO", "WARN", "ERROR"};
		const char* const levelName = LevelNames[static_cast<int>(level)];

		std::lock_guard lock(s_Mutex);
		std::FILE* const output = (level == LogLevel::Error) ? stderr : stdout;
		std::fprintf(output, "%02d:%02d:%02d.%03d [%s] %.*s\n", hours, minutes, seconds, millis, levelName,
		             static_cast<int>(message.size()), message.data());
		std::fflush(output);
	}
}