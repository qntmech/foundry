# ---------------------------------------------------------------------------
# Foundry core engine static library.
# ---------------------------------------------------------------------------
file(GLOB_RECURSE FOUNDRY_SOURCES CONFIGURE_DEPENDS
	${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)

add_library(Foundry STATIC ${FOUNDRY_SOURCES})

target_include_directories(Foundry PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# Vendored single-header dependencies (stb, miniaudio) live outside include/.
target_include_directories(Foundry PRIVATE ${FOUNDRY_VENDOR_DIR})

target_precompile_headers(Foundry PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/fpch.h)

# nvrhi builds its Vulkan backend as the separate static library `nvrhi_vk`
# (NVRHI_WITH_VULKAN, static build); linking only `nvrhi` core leaves
# nvrhi::vulkan::createDevice unresolved. Vulkan::Loader provides the vk*
# entry points that Device.cpp calls (vulkan-1.lib).
target_link_libraries(Foundry PUBLIC
	glfw
	glm::glm
	EnTT::EnTT
	nvrhi
	nvrhi_vk
	Vulkan::Headers
	Vulkan::Loader
	Jolt
	sol2::sol2
	nlohmann_json::nlohmann_json
	foundry-lua)

# Implementation-only dependencies: glslang compiles shaders inside the core
# and cgltf parses glTF files; neither type appears in a public header.
#
# GetDefaultResources() lives in glslang's OWN second target, not in glslang:
# the main library excludes ResourceLimits.cpp, so Shader.cpp's parse() call
# only resolves once this is linked too. Static-lib PRIVATE deps still reach
# the executables via LINK_ONLY, which is why the editor — the first target to
# reference Shader — is the one that surfaced the missing symbol.
target_link_libraries(Foundry PRIVATE
	glslang
	glslang::glslang-default-resource-limits
	cgltf)

# The cocoa Vulkan surface uses Objective-C messaging (NSWindow/NSView).
if(APPLE)
	set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/src/Renderer/Device.cpp
		PROPERTIES LANGUAGE OBJCXX)
endif()

# Platform libraries.
if(WIN32)
	target_link_libraries(Foundry PUBLIC winmm)
elseif(UNIX AND NOT APPLE)
	target_link_libraries(Foundry PUBLIC dl pthread)
endif()