#pragma once

#include <cassert>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#define FZ_MAJOR_VERSION 0
#define FZ_MINOR_VERSION 1
#define FZ_PATCH_VERSION 0

// Packed engine version: 0xMMmmpp.
#define FZ_VERSION ((FZ_MAJOR_VERSION << 16) | (FZ_MINOR_VERSION << 8) | FZ_PATCH_VERSION)

#define FZ_VERSION_STRING "0.1.0"

namespace Foundry
{
	class Log;
}

// Contract assert: logs the failing expression plus a formatted message and
// halts debug builds. The message is a std::format string.
#define FZ_CORE_ASSERT(condition, ...)                                                                                         \
	do                                                                                                                         \
	{                                                                                                                          \
		if (!(condition))                                                                                                      \
			::Foundry::Log::AssertFailed(#condition, __VA_ARGS__);                                                             \
	} while (false)