# Koi

Koi is a DirectX 12 game engine I'm writing to learn. It uses bindless resources and C++23, and it only runs on Windows.

You make a game in the editor (`<Game>-Editor.exe`). When you're done, you Cook the content and ship a standalone Release `<Game>.exe` that runs without the editor. See [Architecture](Docs/Architecture.md) for more info.

## Requirements

- Windows 10/11 with a D3D12 GPU that supports Shader Model 6.6
- MSVC / VS2026 (needs C++23 support)
- [xmake](https://xmake.io) 3.1.1+

Run xmake from PowerShell or cmd. Under Git Bash, xmake thinks the platform is mingw.

## Quick start

```sh
git clone https://github.com/ArnavMehta3000/Koi.git
cd Koi
xmake run Sandbox        # builds and launches Sandbox-Editor.exe
```

A plain `xmake` builds the engine and every project in `Projects/`.
`xmake koi check` builds everything in `editor-debug` and `game-release`, then switches back to `editor-debug`.
Run `GenerateProjectFiles.bat` to generate a Visual Studio solution.

## Build modes

The prefix decides what the game exe is. `editor-*` builds `<Game>-Editor.exe` with the editor linked in. `game-*` builds the standalone `<Game>.exe`.

| Mode | What you get |
|---|---|
| `editor-debug` | Editor, unoptimized. This is the default |
| `editor-releasedbg` | Editor, optimized |
| `editor-profile` | Editor, optimized, with Tracy |
| `game-debug` | Standalone, unoptimized, with a console |
| `game-release` | Standalone, optimized and stripped. This is what you ship |
| `game-profile` | Standalone, optimized, with Tracy |

```sh
xmake f -m game-release
xmake
```

Every mode writes a PDB and has its own build directory. In profile modes, `KOI_PROFILING` and `TRACY_ENABLE` are on, and `xmake koi tracy` opens the matching Tracy viewer.

### Options

| Option | Values | |
|---|---|---|
| `--LogLevel` | `0`–`4` | Compile-time log floor: 0 trace, 1 debug, 2 info, 3 warn, 4 error. Anything below it isn't compiled in |

```sh
xmake f -m editor-debug --LogLevel=2
```

## Command line

No exe needs arguments. The optional flags are `-p <project.toml>`, `--d3ddebug`, `--gpuvalidation`, `--log Cat=Level,...` and, outside `game-release`, `--timeout <seconds>`. See [Command line](Docs/CommandLine.md) for what they do and how a game adds its own.

## Projects

A project is any folder `Projects/<Name>/` that holds a `<Name>.koi.toml`. Xmake finds it from that file. `Sandbox` is the testbed for engine features, one scene per feature; `Surf` is a small Subway Surfers style game.

```sh
xmake koi new MyGame     # scaffold Projects/MyGame from Xmake/Plugins/Koi/Template
xmake run MyGame         # build and open the editor
```

The layout, the project file and where code goes are in [Starting a project](Docs/NewProject.md). To ship a standalone build, Cook in the editor and then `xmake install` from `game-release`. The steps are in [Shipping a game](Docs/Packaging.md).

## Engine layout

Everything links statically. The engine is split into small libraries, and nothing in `Koi/Engine` knows about the editor or any game.

| Target | What it holds |
|---|---|
| `Koi.Core` | Logging, diagnostics, IO, math, memory and reflection. No D3D |
| `Koi.Platform` | The window and input devices |
| `Koi.RHI` | D3D12 wrappers, the render graph, shader and pipeline caches |
| `Koi.Assets` | Readers for Koi's asset formats, and the asset index |
| `Koi.ECS` | The sparse-set ECS core |
| `Koi.Engine` | The rest: renderer, world and scenes, GPU asset loading, the app loop. Depends on all of the above |
| `Koi.Editor` | Panels, inspectors, importers and Cook. `editor-*` modes only |
| `Koi.Module.<Name>` | An optional feature a game opts into |

## Modules

A module is an optional engine feature in `Koi/Modules/<Name>/`, with a `Source/` half and an editor-only `Editor/` half. Physics (Box3D) is the only one so far. To use it, add it to your project's `xmake.lua` and your app class:

```lua
add_deps("Koi.Module.Physics")
```

```cpp
using Modules = koi::ModuleList<koi::PhysicsModule>;
void OnRegister(koi::Registries& r) override { Modules::Register(r); }  // after the game's own types
```

Then call `koi::editor::EditorModules<MyGameApp::Modules>::Register(ctx)` from your editor extension to get its editor half. `Projects/Sandbox` does all three.

## Docs

- [Architecture](Docs/Architecture.md): how the engine, the editor and your game fit together
- [Lifecycle](Docs/Lifecycle.md): startup, what one frame does, and shutdown
- [Starting a project](Docs/NewProject.md): `xmake koi new`, the project layout and the project file
- [Components and serialization](Docs/Components.md): components, systems and `Serializer<T>`
- [Editor extensions](Docs/EditorExtensions.md): inspectors, panels, commands and ImGui widgets
- [Customization](Docs/Customization.md): everything a game can change
- [Assets](Docs/Assets.md): formats, UUIDs, importing and reimporting
- [Shaders](Docs/Shaders.md): `Shaders.toml`, what the build makes, and F5
- [Rendering](Docs/Rendering.md): custom pipelines, features and render graph passes
- [Logging](Docs/Logging.md): categories, levels and where logs go
- [Input](Docs/Input.md): actions, every binding name, and the focus rule
- [Play mode](Docs/PlayMode.md): what runs when, and what survives Stop
- [Error handling](Docs/ErrorHandling.md): `Result<T>`, exceptions, asserts and crash dumps
- [Command line](Docs/CommandLine.md): flags, and adding your own
- [Shipping a game](Docs/Packaging.md): Cook and `xmake install`

## Assets and shaders

At runtime Koi only reads its own `.kmesh`, `.kmat` and `.ktex` files. You get them by dragging glTFs and images onto the editor, and files refer to each other by UUID. Shaders are HLSL listed in a `Shaders.toml`, compiled by the build, and reloaded with F5. See [Assets](Docs/Assets.md) and [Shaders](Docs/Shaders.md).

## Xmake rules and plugins

| | |
|---|---|
| `KoiGame` | Turns a target into a game: adds the right launcher main, links `Koi.Editor` in editor modes, bakes the source paths into the exe, and handles `xmake install` |
| `KoiModule` | Turns a target into a module: a static lib on `Koi.Engine`, plus `Koi.Editor` and its `Editor/` folder in editor modes |
| `KoiShaders` | Runs `ksc` on a `Shaders.toml` into `<autogendir>/Built/Shaders`: a `.cso` + `.refl.toml` per variant and a `Manifest.toml`. Only rebuilds what changed |
| `KoiMode` | Applies the mode table in `Xmake/Modes.lua` |
| `Natvis` | Adds packages' `.natvis` files to the VS solution |
| `xmake koi` | `new`, `list`, `tracy`, `check` (`Xmake/Plugins/Koi`) |

## Dependencies

Xmake fetches everything. Each package uses a recipe in `Xmake/Packages/` that was adapted from xmake-repo, and is pinned to a git commit in `Xmake/Packages.lua`. So a build is reproducible, and upgrading a package means changing its pin.

| Package | Used for |
|---|---|
| `directx-headers` | D3D12 / DXGI headers |
| `dxc` | Shader compiler (release binaries) |
| `toml++` | Project, scene and settings files |
| `spdlog` | Logging |
| `cli11` | Command-line parsing |
| `stduuid` | Asset IDs |
| `box3d` | Physics (`Koi.Module.Physics` only) |
| `tracy-profiler`, `tracy-tools` | Profiling (the tools only install in profile modes) |
| `directxtex` | Texture import and BC compression (editor only) |
| `fastgltf` (+ `simdjson`, `simdutf`) | glTF import (editor only) |
| `stb` | Image loading (editor only) |

Kept in `External/` and built from source:

| Library | Used for |
|---|---|
| `SimpleMath` | Math, from DirectXTK, on top of DirectXMath |
| `GameInput` | Gamepad input and rumble |
| `ScreenGrab` | Screenshots, from DirectXTex |
| `ImGui` (docking) + `ImGuizmo` | Editor UI and gizmos |
| `IconFontCppHeaders` | Font Awesome icons in the editor |
| `KoiProfiler` | The editor's in-app profiler |
| `ml.hlsli` (NVIDIA MathLib) | HLSL helpers and BRDF terms, in `Koi/Engine/Content/Shaders/External/` |

## License

See [LICENSE](LICENSE).
