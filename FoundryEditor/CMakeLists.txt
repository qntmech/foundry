# ---------------------------------------------------------------------------
# Foundry editor executable: the ImGui tooling shell.
#
# The ImGui docking branch ships no upstream CMakeLists, so its core sources
# and the GLFW + Vulkan backends are compiled into this target directly. The
# paths come from FetchContent_Populate in cmake/FoundryDependencies.cmake,
# which sets imgui_SOURCE_DIR. ImGuizmo is vendored under vendor/ImGuizmo.
#
# Third-party sources are compiled with warnings off: the engine's /W4 (and
# -Wall -Wextra) standard applies to Foundry's own code, not to dependencies.
# ---------------------------------------------------------------------------

set(IMGUI_DIR ${imgui_SOURCE_DIR})

set(FOUNDRY_EDITOR_THIRD_PARTY_SOURCES
	# ImGui core.
	${IMGUI_DIR}/imgui.cpp
	${IMGUI_DIR}/imgui_demo.cpp
	${IMGUI_DIR}/imgui_draw.cpp
	${IMGUI_DIR}/imgui_tables.cpp
	${IMGUI_DIR}/imgui_widgets.cpp

	# Backends: GLFW input plumbing and Vulkan rendering.
	${IMGUI_DIR}/backends/imgui_impl_glfw.cpp
	${IMGUI_DIR}/backends/imgui_impl_vulkan.cpp

	# Gizmo manipulation.
	${FOUNDRY_VENDOR_DIR}/ImGuizmo/ImGuizmo.cpp)

add_executable(FoundryEditor
	main.cpp
	EditorApplication.cpp
	EditorCamera.cpp
	${FOUNDRY_EDITOR_THIRD_PARTY_SOURCES})

target_include_directories(FoundryEditor PRIVATE
	${CMAKE_CURRENT_SOURCE_DIR}
	${IMGUI_DIR}
	${IMGUI_DIR}/backends
	${FOUNDRY_VENDOR_DIR}
	${FOUNDRY_VENDOR_DIR}/ImGuizmo)

# Foundry links glfw, glm, nvrhi and the Vulkan loader publicly, so the editor
# inherits every include path and import library it needs.
target_link_libraries(FoundryEditor PRIVATE Foundry)

if(MSVC)
	set_source_files_properties(${FOUNDRY_EDITOR_THIRD_PARTY_SOURCES}
		PROPERTIES COMPILE_OPTIONS "/w")
else()
	set_source_files_properties(${FOUNDRY_EDITOR_THIRD_PARTY_SOURCES}
		PROPERTIES COMPILE_OPTIONS "-w")
endif()