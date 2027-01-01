# ---------------------------------------------------------------------------
# Foundry runtime executable: the distributable game host.
#
# This is what an exported project ships as. It carries no ImGui, no gizmos
# and no editing surface -- only the engine library and this host, so a
# player's machine needs nothing beyond the runtime DLLs.
# ---------------------------------------------------------------------------

add_executable(FoundryRuntime
	main.cpp
	RuntimeApplication.cpp
	RuntimeApplication.h)

# Foundry links glfw, glm, nvrhi, Jolt, Lua, sol2, miniaudio and the Vulkan
# loader publicly, so the runtime inherits every include path and import
# library it needs from the single engine target.
target_link_libraries(FoundryRuntime PRIVATE Foundry)