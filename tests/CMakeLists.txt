# ---------------------------------------------------------------------------
# Foundry unit tests (Catch2). Headless; ctest-discoverable.
# ---------------------------------------------------------------------------
file(GLOB_RECURSE FOUNDRY_TEST_SOURCES CONFIGURE_DEPENDS
	${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)

add_executable(FoundryTests ${FOUNDRY_TEST_SOURCES})

target_compile_definitions(FoundryTests PRIVATE
	FOUNDRY_TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

target_link_libraries(FoundryTests PRIVATE
	Foundry
	Catch2::Catch2WithMain)

if(WIN32)
	# CrashBacktrace.cpp resolves the faulting frames against the PDB so a
	# headless SIGSEGV inside a dependency names its function and source line.
	target_link_libraries(FoundryTests PRIVATE dbghelp)
endif()

# The Vulkan loader is a shared library; place its DLL next to the test
# binary so ctest can run FoundryTests without a system-wide Vulkan runtime.
add_custom_command(TARGET FoundryTests POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		$<TARGET_FILE:vulkan>
		$<TARGET_FILE_DIR:FoundryTests>)

include(Catch)
catch_discover_tests(FoundryTests)