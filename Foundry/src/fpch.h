// Precompiled header for the Foundry core library.
//
// Every Foundry .cpp includes this first. It gathers the standard headers,
// glm and the engine's own Base/Log headers so individual sources stay lean.

#pragma once

#include "Foundry/Core/Base.h"
#include "Foundry/Core/Log.h"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>