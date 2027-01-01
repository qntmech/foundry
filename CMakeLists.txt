cmake_minimum_required(VERSION 3.30)

project(Foundry
	VERSION 0.1.0
	DESCRIPTION "Foundry - a simple, production-grade 3D game engine"
	LANGUAGES C CXX)

# Some vendored dependencies declare older cmake_minimum_required versions;
# CMake 4 rejects those without this floor.
set(CMAKE_POLICY_VERSION_MINIMUM 3.15)

# ---------------------------------------------------------------------------
# Language standards
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static-only dependency graph: every Foundry executable ends up self
# contained apart from system libraries.
set(BUILD_SHARED_LIBS OFF CACHE STRING "" FORCE)

# One CRT per configuration across the whole dependency graph (Jolt and nvrhi
# force the static runtime themselves). A single heap avoids the classic
# cross-DLL CRT bugs and drops the VC++ Redistributable dependency from
# exported games.
if(MSVC)
	set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------
option(FOUNDRY_BUILD_TESTS   "Build the unit test suite"          ON)
option(FOUNDRY_BUILD_EDITOR  "Build the Foundry editor"           ON)
option(FOUNDRY_BUILD_RUNTIME "Build the Foundry runtime"          ON)

# ---------------------------------------------------------------------------
# Warnings
# ---------------------------------------------------------------------------
if(MSVC)
	add_compile_options(
		$<$<COMPILE_LANGUAGE:C,CXX>:/W4>
		$<$<COMPILE_LANGUAGE:C,CXX>:/permissive->
		$<$<COMPILE_LANGUAGE:C,CXX>:/Zc:__cplusplus>
		$<$<COMPILE_LANGUAGE:C,CXX>:/utf-8>)
else()
	add_compile_options(
		$<$<COMPILE_LANGUAGE:C,CXX>:-Wall>
		$<$<COMPILE_LANGUAGE:C,CXX>:-Wextra>)
endif()

# ---------------------------------------------------------------------------
# Output layout
# ---------------------------------------------------------------------------
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY  ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY  ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY  ${CMAKE_BINARY_DIR}/lib)

# ---------------------------------------------------------------------------
# Third-party dependencies (all pinned in cmake/FoundryDependencies.cmake)
# ---------------------------------------------------------------------------
include(cmake/FoundryDependencies.cmake)

# ---------------------------------------------------------------------------
# Targets
# ---------------------------------------------------------------------------
add_subdirectory(Foundry)

if(FOUNDRY_BUILD_EDITOR)
	add_subdirectory(FoundryEditor)
endif()

if(FOUNDRY_BUILD_RUNTIME)
	add_subdirectory(FoundryRuntime)
endif()

if(FOUNDRY_BUILD_TESTS)
	enable_testing()
	add_subdirectory(tests)
endif()