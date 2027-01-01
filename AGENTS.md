# AGENTS.md — Foundry

Concrete development guidelines for this repository.

## What Foundry is

A production-grade, straightforward 3D game engine for Windows, macOS and
Linux (Ubuntu 24+). Stable, fully tested, real-world deployable — no hacks,
no shortcuts. Three products:

- **Foundry** — static core engine library (renderer, ECS, physics,
  scripting, audio, file services).
- **FoundryEditor** — standalone editor. Authors games; fully automatable
  by AI agents (hierarchy/inspector/content browser/viewport, gizmos,
  play/stop, export).
- **FoundryRuntime** — distributable game executable. Loads a project and
  runs with no editing ability.

Stack: C++20 · CMake + Ninja · MSVC v143 (Windows) / Clang / GCC ·
GLFW · nvrhi with the Vulkan backend on every platform · Vulkan-Loader ·
glm · EnTT · Jolt Physics · Lua 5.4 via sol2 · miniaudio · ImGui +
ImGuizmo · nlohmann/json · cgltf · glslang · Catch2.

## Ground rules

1. Work autonomously. Ask only when the answer changes what gets built.
2. Never reference code outside this repository.
3. Every feature ships Catch2 unit tests; `ctest` must pass before commit.
4. Production-grade: no hacks, no shortcuts, no dead code.
5. Style is `.clang-format` (Hazel-derived): Allman braces, tabs,
   PascalCase types/functions, `m_`/`s_` members, `FZ_` macros,
   `#pragma once`, `namespace Foundry`, public before private.
   `/W4` + `-Wall -Wextra` stay clean.

## Build and test

CMake and Ninja come from WinGet and are NOT on the default PATH:

```bash
export PATH="/c/Program Files/CMake/bin:/c/Users/qntme/AppData/Local/Microsoft/WinGet/Packages/Ninja-build.Ninja_Microsoft.Winget.Source_8wekyb3d8bbwe:$PATH"
cmake --preset debug
cmake --build build/debug
ctest --test-dir build/debug --output-on-failure
```

- MSVC v143 is enforced by `cmake/FoundryMSVC.cmake` (vswhere → vcvars64 →
  environment import, idempotent via a `VCINSTALLDIR` guard).
- Presets: debug / release / ci — all Ninja, out-of-tree under
  `build/<preset>`.
- Wipe `build/` whenever preset or toolchain behavior changes.
- `CONFIGURE_DEPENDS` GLOB re-runs configure when sources are added
  mid-build; batch source additions between builds. A new test `.cpp`
  therefore costs no CMake edit.
- **Use `--parallel 6` after touching headers.** At ninja's default
  parallelism the C: drive (chronically ~98 % full) exhausts virtual memory
  and the build dies with `C3859: Failed to create virtual memory for PCH`
  plus `C1076: compiler limit: internal heap limit reached`. That is a
  resource failure, not a code defect — read the message, not the exit code.
- **A zero-warning incremental build is not a `/W4` claim.** To make the
  claim real, force the recompile first:
  `find Foundry FoundryEditor FoundryRuntime tests -name '*.cpp' -o -name '*.h' -o -name '*.inl' | xargs touch`
- Native Windows tools (git, clang-format, node) do not resolve MSYS
  `/tmp/...`; pass `C:/Users/qntme/AppData/Local/Temp/...` instead.
- A PATH list joined with **semicolons** merges every directory after the
  first into one entry. The symptom is `diff`/`grep`/`tail` vanishing and a
  whole turn spent on a false verdict, not a build failure.

## Repository layout

- `Foundry/` — core engine: `include/Foundry/**` public headers,
  `src/**` implementations (Core, Platform, Renderer, Scene, Physics,
  Scripting, Audio).
- `FoundryEditor/`, `FoundryRuntime/` — the two executables.
- `tests/` — Catch2 test suite (ctest-discoverable).
- `cmake/` — dependency pins (`FoundryDependencies.cmake`) and the MSVC
  toolchain helper.
- `vendor/` — pinned single-header/single-file dependencies (Lua, stb,
  miniaudio, ImGuizmo).
- `assets/` — shaders, models, textures, HDRI, audio used by tests and
  the test scene.
- `projects/` — sample project files.

## Engine conventions

- ECS: `Scene` owns an `entt::registry` plus `EntityInfo{handle, UUID,
  name}` per entity; components are constructed `(Scene&, entt::entity)`;
  add them via `Entity::AddComponent<T>(...)`. `Entity` is a value handle;
  validity comes from the registry (handles get recycled).
- Components stored in EnTT must be move-assignable — EnTT instantiates
  `swap_and_pop`; no `= delete` copy ops without defaulted moves.
- Serialization: register with `Scene::RegisterComponentType<T>("Tag")`;
  the tag is the stable JSON key; UUIDs are minted at `CreateEntity`.
- **A prefab is a scene, not a second format.** A `.fprefab.json` file is
  the same `{ version, name, entities }` document `Scene::Deserialize`
  reads, and `InstantiatePrefab` reuses its per-entity path
  (`AppendEntityFromJson`) instead of growing a second deserializer. The
  only difference is `keepUuid`: dropping one prefab twice must produce
  two entities the registry can tell apart.
- Placement is an offset applied to every transform, because the entity
  list is **flat** — there is no `Parent`/`GetChild`/`Children`.
- `AssetLibrary` manages **prefabs only**, deliberately. Search paths are
  ordered and the first root holding a name wins, so a project's prefabs
  shadow the engine's; an unparseable file is skipped rather than blanking
  the whole library.
- The `.fprefab` suffix convention is owned by `Prefab.h` as
  `inline constexpr`. Two matching literals in two files drift silently.
- Scripting: Lua 5.4 via sol2; scripts implement OnCreate/OnUpdate/OnDestroy.
- Logging `FZ_LOG_*` only; asserts `FZ_CORE_ASSERT` (engine) / `REQUIRE`
  (tests); all paths through `FileSystem` (project-relative).
- GPU-bearing tests build the device through the engine path:
  headless `Foundry::Window` → `Foundry::Device` → `GetDevice()`.
- CPU-heavy one-shot work fans out through `Foundry::ParallelFor`
  (`Core/Parallel.h`): indices are claimed from an atomic counter rather
  than cut into bands, because per-index cost is wildly uneven, and the
  calling thread participates — worker count is
  `hardware_concurrency() - 1`, the same reservation PhysicsWorld makes
  for Jolt's job system. A body is entered concurrently, so it must not
  share mutable state across indices.
- Both executables log `startup:` phase timings against a
  `c_ProcessStart` steady-clock reference. Keep that convention when
  adding a phase: it is what localised the 80 s environment load to the
  HDRI convolution, and re-measuring it after the fix costs one run.
- Tests resolve assets via `FOUNDRY_TEST_SOURCE_DIR` +
  `FileSystem::SetProjectPath`.
- A Catch2 name filter needs a **trailing wildcard**: `"ProjectExporter"`
  matches nothing and reports `No tests ran`, while `ctest` still runs them
  all. Prefer `ctest --test-dir build/debug` and read
  `build/debug/Testing/Temporary/LastTest.log` for failures.

## Export

`File > Export Project...` (and the `ExportProject` automation binding)
bakes a project into a distributable folder: the runtime executable, the
loader DLLs beside it, and every content directory.

The layout rule is that **each source directory keeps its position relative
to the common root** of the project and its content directories. Every
project-relative path therefore stays valid untouched and no path rewriting
happens anywhere — a manifest's `"../../assets"` resolves inside the export
exactly as it does in the source tree. Do not "simplify" this by rewriting
asset paths; the whole point is that there are none.

The exporter is pure filesystem logic in the core library so the test suite
asserts on it directly; the editor only supplies UI. A missing runtime
executable degrades the export to content-only rather than failing it.

Three defects here are worth not repeating, because each produced a *green
build and a passing-looking export*:

- `FindCommonRoot` built the root by appending path components. On Windows
  the root name and root directory are separate elements, so `C:` + `Users`
  becomes `C:Users` — a root-relative path matching nothing, which sent
  every copy somewhere unrecognisable. Walk **up** with `parent_path()`.
- `CopyTree` mirrored `entry.path().filename()`, flattening every
  subdirectory into the destination root. Mirror the path **relative to
  source** instead, or the tree's shape — the entire point — is lost.
- `recursive_directory_iterator(entry).disable_recursion_pending()` prunes
  a **temporary**. Use an explicit iterator or the pruning never happens.

One symptom, three causes: re-run the failing test after *each* fix rather
than assuming the first was sufficient.

## Automation API

Two `set_function` sites define the whole Lua surface:
`EditorApplication::RegisterAutomationBindings` (21 editor bindings) and
`ScriptBindings` (5 bindings every script gets). **26 in total.**

- **Editor** — `OpenProject`, `SaveProject`, `ExportProject`, `Log`,
  `Play`, `Stop`, `IsPlaying`, `GetEntity`, `GetEntities`,
  `SelectEntity`, `RenameEntity`, `SetPosition`, `SetRotation`,
  `SetScale`, `AddMeshRenderer`, `SetColor`, `AddRigidBody`,
  `AddAudioSource`, `AddScript`, `GetPrefabNames`, `InstantiatePrefab`.
- **Shared** — `CreateEntity`, `DestroyEntity`, `IsKeyDown`,
  `IsKeyPressed`, `IsKeyReleased`.

Binding shapes worth knowing before adding one:

- `GetEntities` returns userdata Lua **cannot iterate**; `GetPrefabNames`
  returns a `sol::table` precisely for that reason. Return a table.
- `AddMeshRenderer` is a void binding, so it reports no success value.
- Lua's standard library is opened with **only `base, math, string,
  table`** (`ScriptBindings.cpp`), so `io` and `os` are nil globals. Probe
  scripts must use `print(string.format(...))`, never `io.write`.
- `--script` is **project-relative**: pass `scripts/foo.lua`, not
  `projects/test/scripts/foo.lua`.

A headless editor run has **no frame bound**: it runs until the window
closes, so bound it with an external `timeout` when driving it from a
script. Exit code **124 is the expected result**, not a failure — it
means the script finished and the window was still open. Startup is
~6 s, so a `timeout` below ~30 s can kill the process before the script
ever runs and the log looks empty.

## Pitfalls

- Jolt has NO root CMakeLists: `SOURCE_SUBDIR Build`, samples/viewer OFF.
- nvrhi is SHA-pinned; its Vulkan backend builds as the separate static
  library `nvrhi_vk` — link it explicitly. `nvrhi/nvrhi.h` declares no
  backend types; `nvrhi::vulkan::DeviceDesc` takes raw Vk handles.
- The Vulkan loader is built from source (`Vulkan::Loader`, vulkan-1.lib +
  vulkan-1.dll); the DLL must sit next to each executable that runs.
- Vulkan headers come from nvrhi's fetched Vulkan-Headers as
  `Vulkan::Headers` — PUBLIC (`Renderer/Device.h` includes vulkan headers).
- glslang >= v16 ships no .gitmodules: `update_glslang_sources.py` clones
  its dependencies at configure time (guarded); GLSLANG_TESTS/ENABLE_HLSL OFF.
- cgltf >= v1.14 is header-only: exactly one TU defines CGLTF_IMPLEMENTATION.
- Lua 5.4.9 has no `lbitlib.c`/`lopnames.c`: LUA_SOURCES = 32.
- Catch2 v3: `Catch::Approx` needs `#include <catch2/catch_approx.hpp>`;
  a top-level `||`/`&&` in REQUIRE needs one extra paren group.
- MSVC parse recovery turns one bad header token into a cascade of bogus
  member errors in every including TU — fix the first error, re-read.
- sol2: `safe_script_file`'s error handler receives `lua_State*`;
  `sol::table_proxy` has `.get<T>()`, not `.as<T>()`.
- A failing build's tail is usually EnTT storage noise — grep `FAILED`,
  `LNK2019`, `error C` to triage.
- nvrhi one-shot uploads: `writeTexture` lives on `ICommandList`;
  `createShader` takes raw SPIR-V; stage enum is `ShaderType::Pixel`.
- `clang-format` on PATH is an ARM64 3.9.1 that cannot parse this
  `.clang-format`. Use the x64 BuildTools copy
  (`.../VC/Tools/Llvm/x64/bin/clang-format.exe`, 19.1.5).
- `bc` is not installed in the MSYS shell; do the arithmetic in Python or
  read the millisecond timestamps the engine already logs.

## Git

- Branch `main`. Conventional, descriptive commits.
- Code review before committing: style compliance, production quality,
  tests passing.
- GitHub auth uses a **classic PAT** piped to `gh auth login --with-token`
  (scopes `repo`, `workflow`, `read:org`, `read:user`). Device flow
  (`gh auth login --web`) is the fallback; a fine-grained PAT is the worse
  fit because it has to name target repos in advance.
- `gh repo create` requires an explicit `--public`/`--private`/`--internal`.
  Without one it prints its help text and exits **0**, so confirm with
  `git remote -v` rather than trusting the exit code.
- The token may carry only `read:user`, so `gh api user/emails` 404s; build
  the noreply address as `<id>+<login>@users.noreply.github.com` from
  `gh api user --jq .id`.
- A commit is not a push.
