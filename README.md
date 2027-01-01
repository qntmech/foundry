# Foundry

A simple, straight-forward, production-grade 3D game engine for
**Windows**, **macOS** and **Linux** (Ubuntu 24+).

Foundry pairs a standalone **editor** — ECS scene authoring, PBR materials,
physics, gizmos, Lua behavior — with an **export** step that produces a
distributable **runtime** executable containing no editing ability. The
editor is fully automatable, so games can be built by an AI agent without
any mouse input.

> Status: under active development (v0.1).

## Features

- **Engine core** — C++20 static library; CMake + Ninja on all platforms;
  code style derived from [TheCherno/Hazel](https://github.com/TheCherno/Hazel).
- **Scene/ECS** — entt-based entities and components, JSON scene
  serialization, and JSON prefabs (reusable entity templates) discovered
  by an asset library from a project's content paths.
- **Renderer** — nvrhi (Vulkan): PBR metallic-roughness materials, IBL from
  Poly Haven HDRIs, soft shadow maps, SSAO, HDR pipeline with tonemapping,
  glTF mesh import (cgltf).
- **Physics** — Jolt rigid bodies, authored via components, controlled from
  scripts.
- **Scripting** — Lua 5.4 (sol2): per-entity scripts with
  `OnCreate`/`OnUpdate`/`OnDestroy`, entity spawn/destroy.
- **Audio** — miniaudio: sound effects and 3D positional audio.
- **Editor** — ImGui + ImGuizmo: hierarchy, inspector, content browser,
  viewport gizmos, play/stop, export — plus a full automation API
  (Lua console + CLI flags) for AI-driven workflows.
- **Testing** — Catch2 unit tests for every module plus an all-features
  test scene, all headless and automated.

## Building

Prerequisites: CMake ≥ 3.30, Ninja, and a C++20 compiler
(Windows: VS2022 Build Tools; Linux: GCC 13+ / Clang 16+; macOS: Xcode CLT +
`brew install molten-vulkan`).

```bash
cmake --preset debug          # configure
cmake --build --preset debug  # build
ctest --preset debug          # run the unit tests
```

Presets: `debug` (Debug), `release` (RelWithDebInfo), `ci`.

## Running

```bash
./build/debug/bin/FoundryEditor.exe --project projects/test
./build/debug/bin/FoundryRuntime.exe --project projects/test --frames 90
```

`--project` accepts either a project directory or a path to its
`project.json`; a directory is shorthand for the manifest inside it, so
both executables take the same argument.

Both support `--script <file.lua>`, `--headless` and `--width`/`--height`.
The runtime additionally takes `--frames <count>`, which bounds the run so
a headless smoke test terminates by itself. The editor has no frame bound
and runs until closed, so bound it externally when scripting it.

`projects/test` ships a sample game built entirely through the automation
API — no mouse input and no scene editing:

```bash
./build/debug/bin/FoundryEditor.exe --project projects/test \
  --script scripts/tetris_bootstrap.lua
```

It autoplays as a self-playing demo; the first key press hands control to
you. `--script` is project-relative, so the path is relative to
`--project`.

## Repository layout

```
Foundry/          Core engine static library (Core, Scene, Renderer,
                  Physics, Scripting, Audio, Assets modules)
FoundryEditor/    Editor executable
FoundryRuntime/   Runtime executable
tests/            Catch2 unit tests + all-features test scene
assets/           HDRIs, models, textures, audio, prefabs and GLSL shaders
projects/         Game projects (project.json + scenes + scripts)
vendor/           Vendored dependencies (Lua, miniaudio, stb, ImGuizmo)
cmake/            Dependency pins (FoundryDependencies.cmake)
```

See **AGENTS.md** for the full development guidelines.

## Credits

- HDRIs from [Poly Haven](https://polyhaven.com/hdris) (CC0).
- Code style and architecture inspired by
  [TheCherno/Hazel](https://github.com/TheCherno/Hazel).
- Dependencies: GLFW, glm, nvrhi, Jolt Physics, sol2, Lua, entt,
  nlohmann/json, cgltf, glslang, ImGui, ImGuizmo, miniaudio, stb, Catch2.

## License

MIT — see LICENSE.