# ---------------------------------------------------------------------------
# Foundry third-party dependencies.
#
# Every dependency is pinned here (tag or full SHA). Small/header-only
# libraries are vendored under vendor/ (Lua, miniaudio, stb, ImGuizmo);
# the rest are fetched by FetchContent into the build tree and configured
# from source. No system package manager is required on any platform.
#
# Pins (verified 2026-12-31):
#   glfw        3.5.1
#   glm         1.0.3
#   Jolt        v5.7.0
#   sol2        v3.5.0
#   Catch2      v3.16.1                (tests only)
#   ImGui       v1.93.1-docking        (no upstream CMakeLists; built by FoundryEditor)
#   nlohmann    v3.12.0
#   entt        v3.9.0
#   nvrhi       648f745142a929a1a61c91799a3be1f6969bbcf8  (no tags; Vulkan only)
#   cgltf       v1.15
#   glslang     vulkan-sdk-1.4.370.0   (submodules initialized at configure time)
#   Lua         5.4.9                  (vendored, see vendor/lua)
#   miniaudio   877ea4a7c2601c7b0f2a44e83dfac42e6470fea6 (vendored header)
#   stb         21866938dc8288aec83f31bb02e655a0d3847cd7 (vendored headers)
#   ImGuizmo    218d60bde7d22061ac525d0d71e05360b4dcf978 (vendored; thecherno fork)
# ---------------------------------------------------------------------------
include(FetchContent)

set(FOUNDRY_VENDOR_DIR ${CMAKE_CURRENT_LIST_DIR}/../vendor)

# ---- glfw: window + context creation -------------------------------------
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glfw
	GIT_REPOSITORY https://github.com/glfw/glfw.git
	GIT_TAG        3.5.1)
FetchContent_MakeAvailable(glfw)

# ---- glm: math ------------------------------------------------------------
FetchContent_Declare(glm
	GIT_REPOSITORY https://github.com/g-truc/glm.git
	GIT_TAG        1.0.3)
FetchContent_MakeAvailable(glm)

# ---- Jolt: physics -------------------------------------------------------
# Jolt's CMake project root is Build/ (the repository root has no
# CMakeLists.txt); the physics library target is named "Jolt". Samples and
# the viewer are not needed and would only slow the build down.
set(TARGET_SAMPLES OFF CACHE BOOL "" FORCE)
set(TARGET_VIEWER  OFF CACHE BOOL "" FORCE)
FetchContent_Declare(jolt
	GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
	GIT_TAG        v5.7.0
	SOURCE_SUBDIR  Build)
FetchContent_MakeAvailable(jolt)

# ---- sol2: Lua bindings ---------------------------------------------------
FetchContent_Declare(sol2
	GIT_REPOSITORY https://github.com/ThePhD/sol2.git
	GIT_TAG        v3.5.0)
FetchContent_MakeAvailable(sol2)

# ---- nlohmann/json: scene + project serialization ------------------------
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install    OFF CACHE BOOL "" FORCE)
FetchContent_Declare(nlohmann_json
	GIT_REPOSITORY https://github.com/nlohmann/json.git
	GIT_TAG        v3.12.0)
FetchContent_MakeAvailable(nlohmann_json)

# ---- entt: ECS -----------------------------------------------------------
FetchContent_Declare(entt
	GIT_REPOSITORY https://github.com/skypjack/entt.git
	GIT_TAG        v3.9.0)
FetchContent_MakeAvailable(entt)

# ---- nvrhi: renderer abstraction (Vulkan backend only) -------------------
set(NVRHI_WITH_DX12   OFF CACHE BOOL "" FORCE)
set(NVRHI_WITH_VULKAN ON  CACHE BOOL "" FORCE)
FetchContent_Declare(nvrhi
	GIT_REPOSITORY https://github.com/NVIDIA-RTX/NVRHI.git
	GIT_TAG        648f745142a929a1a61c91799a3be1f6969bbcf8)
FetchContent_MakeAvailable(nvrhi)

# ---- vulkan-loader: resolves the vk* entry points --------------------------
# Neither the Windows SDK nor a Vulkan SDK ships the loader on every machine,
# so it is built from source. Vulkan::Headers already exists (nvrhi fetched it
# above), and the loader forces /MT, which matches the rest of Foundry. This
# provides the `vulkan` target (Vulkan::Loader alias): vulkan-1.lib + vulkan-1.dll.
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(USE_MASM ON CACHE BOOL "" FORCE)
set(LOADER_ASM_DIALECT MASM)
FetchContent_Declare(VulkanLoader
	GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Loader.git
	GIT_TAG        v1.4.304)
FetchContent_MakeAvailable(VulkanLoader)

# FetchContent_Populate is called directly below (cgltf, glslang, imgui)
# because none of them can go through FetchContent_MakeAvailable: cgltf
# ships no CMakeLists.txt, imgui ships none either, and glslang's External
# dependencies must be fetched before its CMakeLists is added. CMake >= 3.30
# deprecates the direct call under CMP0169; keep the old behavior explicit.
if(POLICY CMP0169)
	cmake_policy(SET CMP0169 OLD)
endif()

# ---- cgltf: glTF import (header-only since v1.14; no upstream CMake) -----
# The engine defines CGLTF_IMPLEMENTATION in exactly one translation unit
# (the model loader) and includes <cgltf.h> elsewhere.
FetchContent_Declare(cgltf
	GIT_REPOSITORY https://github.com/jkuhlmann/cgltf.git
	GIT_TAG        v1.15)
FetchContent_Populate(cgltf)
add_library(cgltf INTERFACE)
target_include_directories(cgltf SYSTEM INTERFACE ${cgltf_SOURCE_DIR})

# ---- glslang: GLSL -> SPIR-V ---------------------------------------------
# Since v16 glslang no longer vendors its dependencies as submodules;
# update_glslang_sources.py clones SPIRV-Headers and SPIRV-Tools (pinned by
# known_good.json) into External/ so ENABLE_OPT can build them in-tree.
set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
set(ENABLE_HLSL    OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glslang
	GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git
	GIT_TAG        vulkan-sdk-1.4.370.0)
FetchContent_GetProperties(glslang)
if(NOT glslang_POPULATED)
	FetchContent_Populate(glslang)
endif()
# Fetch glslang's External dependencies on first configure only; the
# existence check keeps incremental configures fast.
if(NOT EXISTS ${glslang_SOURCE_DIR}/External/spirv-tools/CMakeLists.txt)
	find_package(Python3 REQUIRED COMPONENTS Interpreter)
	execute_process(
		COMMAND ${Python3_EXECUTABLE} update_glslang_sources.py
		WORKING_DIRECTORY ${glslang_SOURCE_DIR}
		RESULT_VARIABLE FOUNDRY_GLSLANG_SOURCES_RESULT)
	if(NOT FOUNDRY_GLSLANG_SOURCES_RESULT EQUAL 0)
		message(FATAL_ERROR
			"update_glslang_sources.py failed (exit ${FOUNDRY_GLSLANG_SOURCES_RESULT})")
	endif()
endif()
add_subdirectory(${glslang_SOURCE_DIR} ${glslang_BINARY_DIR} EXCLUDE_FROM_ALL)

# ---- ImGui: editor UI (docking branch; no upstream CMakeLists) -----------
# Populated only; FoundryEditor compiles the sources it needs (with the
# GLFW + Vulkan backends) into its own target.
FetchContent_Declare(imgui
	GIT_REPOSITORY https://github.com/ocornut/imgui.git
	GIT_TAG        v1.93.1-docking)
FetchContent_Populate(imgui)

# ---- Catch2: unit tests (tests only) -------------------------------------
if(FOUNDRY_BUILD_TESTS)
	FetchContent_Declare(Catch2
		GIT_REPOSITORY https://github.com/catchorg/Catch2.git
		GIT_TAG        v3.16.1)
	FetchContent_MakeAvailable(Catch2)
	list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
endif()

# ---- Vendored libraries ---------------------------------------------------
# Lua 5.4.9 -> target foundry-lua. miniaudio.h / stb_*.h are header-only
# (compiled into the Foundry core via their IMPLEMENTATION macros);
# ImGuizmo is compiled by FoundryEditor.
add_subdirectory(${FOUNDRY_VENDOR_DIR}/lua)