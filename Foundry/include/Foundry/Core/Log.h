#pragma once

#include "Foundry/Core/Base.h"

#include <cassert>
#include <format>
#include <mutex>
#include <string>
#include <string_view>

namespace Foundry
{
	enum class LogLevel
	{
		Trace = 0,
		Info = 1,
		Warn = 2,
		Error = 3
	};

	// Engine-wide logger: timestamped, level-tagged messages on stdout
	// (errors additionally on stderr). Thread-safe; filtered by level.
	class Log
	{
	public:
		static void SetLevel(const LogLevel level);
		static LogLevel GetLevel();

		template <typename... Args> static void Trace(const std::format_string<Args...>& format, Args&&... args)
		{
			Write(LogLevel::Trace, std::format(format, std::forward<Args>(args)...));
		}

		template <typename... Args> static void Info(const std::format_string<Args...>& format, Args&&... args)
		{
			Write(LogLevel::Info, std::format(format, std::forward<Args>(args)...));
		}

		template <typename... Args> static void Warn(const std::format_string<Args...>& format, Args&&... args)
		{
			Write(LogLevel::Warn, std::format(format, std::forward<Args>(args)...));
		}

		template <typename... Args> static void Error(const std::format_string<Args...>& format, Args&&... args)
		{
			Write(LogLevel::Error, std::format(format, std::forward<Args>(args)...));
		}

		// Called by FZ_CORE_ASSERT on failure: logs the expression plus a
		// formatted message, then halts debug builds.
		template <typename... Args>
		static void AssertFailed(const char* expression, const std::format_string<Args...>& format, Args&&... args)
		{
			const std::string message = std::format(format, std::forward<Args>(args)...);
			Write(LogLevel::Error, std::format("Assert failed: {}: {}", expression, message));
			assert(false);
		}

	private:
		static void Write(LogLevel level, std::string_view message);

		static std::mutex s_Mutex;
		static LogLevel s_Level;
	};
}

#define FZ_LOG_TRACE(...) ::Foundry::Log::Trace(__VA_ARGS__)
#define FZ_LOG_INFO(...) ::Foundry::Log::Info(__VA_ARGS__)
#define FZ_LOG_WARN(...) ::Foundry::Log::Warn(__VA_ARGS__)
#define FZ_LOG_ERROR(...) ::Foundry::Log::Error(__VA_ARGS__)