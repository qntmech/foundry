# MSVC toolchain helper for Foundry.
#
# The Ninja generator does not support CMake toolsets, so on Windows this
# toolchain file locates the Visual Studio (or Build Tools) installation with
# vswhere, imports its vcvars64 environment into the CMake process, and lets
# CMake's regular compiler detection pick up cl.exe from PATH. On macOS and
# Linux the file is a no-op and the native toolchain is used unchanged.

if(NOT WIN32)
	return()
endif()

# Nested CMake invocations (try_compile's compiler ABI test, for example)
# inherit the already-imported Developer Command Prompt environment from the
# outer configure. Running vcvars64 again with that enlarged environment
# overflows cmd's 8191-character line limit ("The input line is too long"),
# so the import is idempotent: it only runs when the environment is absent.
if(DEFINED ENV{VCINSTALLDIR})
	message(STATUS "Foundry MSVC toolchain: vcvars environment already present; skipping import")
	return()
endif()

# --- Locate Visual Studio / Build Tools ------------------------------------

set(FZ_VSWHERE
	"C:/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe"
	CACHE FILEPATH "Path to vswhere.exe")

if(NOT EXISTS "${FZ_VSWHERE}")
	message(FATAL_ERROR
		"vswhere.exe not found at ${FZ_VSWHERE}; install Visual Studio 2022 or the Build Tools.")
endif()

execute_process(
	COMMAND "${FZ_VSWHERE}" -latest -products *
		-requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64
		-property installationPath
	OUTPUT_VARIABLE FZ_VS_INSTALL_DIR
	OUTPUT_STRIP_TRAILING_WHITESPACE
	RESULT_VARIABLE FZ_VSWHERE_RESULT)

if(NOT FZ_VSWHERE_RESULT EQUAL 0 OR FZ_VS_INSTALL_DIR STREQUAL "")
	message(FATAL_ERROR
		"No Visual Studio installation with the MSVC v143 toolset found by vswhere.")
endif()

# --- Import the vcvars64 environment ---------------------------------------

set(FZ_VCVARS "${FZ_VS_INSTALL_DIR}/VC/Auxiliary/Build/vcvars64.bat")
if(NOT EXISTS "${FZ_VCVARS}")
	message(FATAL_ERROR "vcvars64.bat not found at ${FZ_VCVARS}.")
endif()

# cmd's command-line quoting rules make an inline "cmd /c \"bat\" && set"
# unreliable (the && gets quoted and swallowed), so a small batch file is
# generated that calls vcvars64 and dumps the resulting environment. All
# paths are normalized to native separators first.
file(TO_NATIVE_PATH "${FZ_VCVARS}" FZ_VCVARS_NATIVE)
set(FZ_VCVARS_DUMP "${CMAKE_BINARY_DIR}/foundry-vcvars-dump.bat")
file(TO_NATIVE_PATH "${FZ_VCVARS_DUMP}" FZ_VCVARS_DUMP_NATIVE)
# file(WRITE) must stay here: file(GENERATE) defers the write until CMake's
# generate phase, but this import runs during configure, so the batch file
# would not exist yet when cmd is invoked. LF-only content avoids any
# Windows text conversion turning line endings into double CRs.
file(WRITE "${FZ_VCVARS_DUMP}" "@call \"${FZ_VCVARS_NATIVE}\"\n@set\n")
execute_process(
	COMMAND cmd /c "${FZ_VCVARS_DUMP_NATIVE}"
	OUTPUT_VARIABLE FZ_VCVARS_OUTPUT
	RESULT_VARIABLE FZ_VCVARS_RESULT)

if(NOT FZ_VCVARS_RESULT EQUAL 0)
	message(FATAL_ERROR "Running ${FZ_VCVARS} failed.")
endif()

# `set` emits KEY=VALUE lines; mirror them into the process environment so
# compiler detection sees INCLUDE, LIB and PATH. Banner lines printed by the
# batch file contain no '=' and are skipped by the match. Keys are upper-cased
# because CMake's environment map may be case-sensitive while Windows is not.
# Lines are walked by offset rather than split into a CMake list because the
# values themselves contain ';' separators (PATH, INCLUDE and LIB all do).
string(LENGTH "${FZ_VCVARS_OUTPUT}" FZ_TOTAL_LENGTH)
set(FZ_POSITION 0)
while(FZ_POSITION LESS FZ_TOTAL_LENGTH)
	string(SUBSTRING "${FZ_VCVARS_OUTPUT}" ${FZ_POSITION} ${FZ_TOTAL_LENGTH} FZ_REST)
	string(FIND "${FZ_REST}" "\n" FZ_NEWLINE)
	if(FZ_NEWLINE EQUAL -1)
		string(SUBSTRING "${FZ_REST}" 0 ${FZ_TOTAL_LENGTH} FZ_LINE)
		set(FZ_POSITION ${FZ_TOTAL_LENGTH})
	else()
		string(SUBSTRING "${FZ_REST}" 0 ${FZ_NEWLINE} FZ_LINE)
		math(EXPR FZ_POSITION "${FZ_POSITION} + ${FZ_NEWLINE} + 1")
	endif()
	string(REGEX REPLACE "\r$" "" FZ_LINE "${FZ_LINE}")
	if(FZ_LINE MATCHES "^([A-Za-z_][A-Za-z0-9_]*)=(.*)$")
		string(TOUPPER "${CMAKE_MATCH_1}" FZ_KEY)
		set(ENV{${FZ_KEY}} "${CMAKE_MATCH_2}")
		math(EXPR FZ_IMPORTED_COUNT "${FZ_IMPORTED_COUNT} + 1")
	endif()
endwhile()

# Diagnostics: the import must have produced environment lines, and the
# imported PATH must contain the MSVC tools directory.
message(STATUS "Foundry MSVC toolchain: imported ${FZ_IMPORTED_COUNT} environment variables")
string(FIND "$ENV{PATH}" "VC\\Tools\\MSVC" FZ_PATH_HAS_MSVC)
message(STATUS "Foundry MSVC toolchain: MSVC tools dir on PATH at offset ${FZ_PATH_HAS_MSVC}")

# --- Locate the Windows SDK resource compiler -------------------------------

# rc.exe ships with the Windows SDK; hint CMake at the newest installed copy
# so resource compilation works even when the SDK bin directory is not on PATH.
file(GLOB FZ_SDK_RC_EXES "C:/Program Files (x86)/Windows Kits/10/bin/*/x64/rc.exe")
list(SORT FZ_SDK_RC_EXES)
list(LENGTH FZ_SDK_RC_EXES FZ_SDK_RC_COUNT)
if(FZ_SDK_RC_COUNT GREATER 0)
	math(EXPR FZ_SDK_RC_LAST "${FZ_SDK_RC_COUNT} - 1")
	list(GET FZ_SDK_RC_EXES ${FZ_SDK_RC_LAST} FZ_RC_EXE)
	set(CMAKE_RC_COMPILER "${FZ_RC_EXE}" CACHE FILEPATH
		"Windows SDK resource compiler" FORCE)
endif()

# --- Build-time MSVC environment --------------------------------------------

# `cmake --build` runs in its own process: the environment imported above
# dies with the configure process, so Ninja would launch cl.exe without
# INCLUDE/LIB and every compile would fail ("cannot open stddef.h"). Wrap
# the make program in a batch file that re-runs vcvars64 and then forwards
# to ninja, giving every compile and link a complete MSVC environment.
find_program(FOUNDRY_NINJA_PROGRAM ninja)
if(NOT FOUNDRY_NINJA_PROGRAM)
	message(FATAL_ERROR
		"ninja not found on PATH; run cmake from a shell that has ninja.")
endif()

set(FZ_NINJA_WRAPPER "${CMAKE_BINARY_DIR}/foundry-ninja.bat")
file(TO_NATIVE_PATH "${FZ_NINJA_WRAPPER}" FZ_NINJA_WRAPPER_NATIVE)
file(TO_NATIVE_PATH "${FOUNDRY_NINJA_PROGRAM}" FZ_NINJA_NATIVE)
file(WRITE "${FZ_NINJA_WRAPPER}"
	"@echo off
if not defined VCINSTALLDIR call \"${FZ_VCVARS_NATIVE}\" >nul\n\"${FZ_NINJA_NATIVE}\" %*\n")
set(CMAKE_MAKE_PROGRAM "${FZ_NINJA_WRAPPER}"
	CACHE FILEPATH "vcvars64 + ninja wrapper batch" FORCE)