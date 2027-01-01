# ---------------------------------------------------------------------------
# Foundry runtime executable: hosts an exported game project with no editor.
#
# TODO (t11): argument parsing (--project), scene load, game loop.
# ---------------------------------------------------------------------------
add_executable(FoundryRuntime main.cpp)

target_link_libraries(FoundryRuntime PRIVATE Foundry)