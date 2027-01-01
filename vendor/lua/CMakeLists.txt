# Lua 5.4.9 - vendored from https://www.lua.org/ftp/lua-5.4.9.tar.gz (MIT license).
#
# Built as a static library consumed by the Foundry core. The interactive
# interpreter (lua.c) and standalone compiler (luac.c) are excluded; only the
# core + standard libraries are compiled.
#
# Upstream updates: re-download the tarball, replace the sources, and bump the
# version comment above.

set(LUA_SOURCES
	lapi.c
	lauxlib.c
	lbaselib.c
	lcode.c
	lcorolib.c
	lctype.c
	ldblib.c
	ldebug.c
	ldo.c
	ldump.c
	lfunc.c
	lgc.c
	linit.c
	liolib.c
	llex.c
	lmathlib.c
	lmem.c
	loadlib.c
	lobject.c
	lopcodes.c
	loslib.c
	lparser.c
	lstate.c
	lstring.c
	lstrlib.c
	ltable.c
	ltablib.c
	ltm.c
	lundump.c
	lutf8lib.c
	lvm.c
	lzio.c)

add_library(foundry-lua STATIC ${LUA_SOURCES})

target_include_directories(foundry-lua PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# Vendored C sources: silence the project's warning level.
if(MSVC)
	target_compile_options(foundry-lua PRIVATE /w0)
else()
	target_compile_options(foundry-lua PRIVATE -w)
endif()

# Platform libraries Lua's standard libraries need (oslib/iolib/loadlib).
if(UNIX AND NOT APPLE)
	target_link_libraries(foundry-lua PUBLIC m dl)
elseif(APPLE)
	target_link_libraries(foundry-lua PUBLIC m)
endif()