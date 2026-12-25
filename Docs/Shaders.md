# Shaders

Shaders are HLSL. A shader is only built if it's listed in its folder's `Shaders.toml`:

- the engine's: `Koi/Engine/Content/Shaders/Shaders.toml`
- your project's: `<project>/Content/Shaders/Shaders.toml`. `KoiGame` picks this file up as soon as it exists.

```toml
shaders = [
	"OutlineVS.hlsl",
	{ source = "OutlinePS.hlsl", defines = ["THICKNESS=2"] },
	{ source = "BlurCS.hlsl", permutations = { HORIZONTAL = [false, true], TAPS = [5, 9] } },
]
```

## The rules

- **The stage comes from the file name.** It must end in `VS`, `PS`, `CS`, `HS`, `DS` or `GS`. The entry point is `<Stage>Main` (`VSMain`, `PSMain`, ...) and the target is Shader Model 6.6.
- **`defines`** apply to that one shader.
- **`permutations`** build one variant for every combination of values. The example above makes 2 × 2 = 4 variants of `BlurCS`. Booleans become `0`/`1`.
- **Includes** are searched in the shader's own folder, the project root and `Koi/Engine`, so `#include "Content/Shaders/Interop/Interop.hlsli"` works from any project.
- Warnings are errors in every mode.

Planned keys, **not implemented yet**: `entry`, `model`, `exclude`, file-wide `defines`/`includes`.

## Build settings

Three keys control how dxc compiles. Each can go at the top of the file (every shader), on a shader, or on a `variants` entry (only the permutations its `when` matches):

| Key | Values | Default |
|---|---|---|
| `optimize` | `0` (off, `-Od`) to `3` (`-O3`) | `0` in `*-debug`, `3` otherwise |
| `debug` | `"none"`, `"embed"` (inside the `.cso`), `"pdb"` (a separate `PDB/<hash>.pdb`) | `"embed"`, `"none"` in `game-release` |
| `args` | a list of extra dxc arguments, e.g. `["-enable-16bit-types"]` | none |

```toml
optimize = 3
shaders = [
	"GBufferVS.hlsl",
	{ source = "BlurCS.hlsl", debug = "pdb",
	  permutations = { HORIZONTAL = [false, true], TAPS = [5, 9] },
	  variants = [ { when = { TAPS = 9 }, optimize = 0 } ] },
]
```

Top-level keys must come before `shaders`. A shader's settings override the file's, and each matching `variants` entry overrides those in order. `args` add up instead of replacing. An unknown key is an error, so typos don't go unnoticed.

The keys work in every mode, so `debug = "embed"` in `game-release` ships debug info inside that shader. `"pdb"` is the safe way to debug a release build: Cook never copies `.pdb` files. PIX finds a PDB by the shader's hash, so point its PDB search path at `Built/Shaders/PDB`. Hashes include the source (`-Zss`), so a PDB never matches a shader built from different code.

## What the build makes

The `KoiShaders` rule runs `ksc` (`Koi/Tools/ShaderCompiler`) during the normal build. It writes to `<target autogendir>/Built/Shaders/`:

- a `.cso` per variant
- a `.refl.toml` per variant: stage, entry, model, the dxc shader hash and `numthreads` (compute). Editor builds also write the required features, input/output signatures (plus `render_targets` and `depth_output` for pixel shaders), cbuffers with every variable and struct member offset, and bound resources
- `PDB/<hash>.pdb` for variants built with `debug = "pdb"`
- `Manifest.toml`, listing each variant's source, defines, outputs and hash. It's what the game reads
- `Build.toml`, the build's own record: every file a variant includes and a hash of its compile arguments. Cook leaves it out

It only recompiles a variant when its source, an included file, its arguments or the dxc version changed. `xmake -r` recompiles everything. Outputs for shaders you remove from `Shaders.toml` are deleted, so they don't end up in a cooked build by mistake.

## Using a shader

Refer to a shader by its virtual path without the extension:

```cpp
constexpr koi::ComputePipeline kBlur{ .ComputeShader = "project://Content/Shaders/BlurCS" };
```

A shader with `permutations` also needs the variant to use, as `NAME=value` pairs separated by spaces:

```cpp
constexpr koi::ComputePipeline kBlur{ .ComputeShader = koi::ShaderRef("project://Content/Shaders/BlurCS", "HORIZONTAL=1 TAPS=9") };
```

Give every permutation a value: there is no default variant, and asking for one that isn't built is an error in the log. In HLSL, test booleans with `#if`, not `#ifdef`, since `false` is defined as `0`.

See [Rendering](Rendering.md) for root constants, the shared Interop structs and binding.

## Bento shaders

Koi is moving from HLSL to [Bento](https://shokado.org), and both work side by side for now. Put a `.bento` file anywhere in `Content/Shaders`, with no `Shaders.toml` entry, and name one of its entry points after a colon:

```cpp
constexpr koi::ComputePipeline kBlur{ .ComputeShader = "project://Content/Shaders/blur.bento:cs_main" };
```

- One file can hold several entry points, such as a vertex and a pixel shader. The stage comes from `[[stage(...)]]`, not the name.
- A file with entry points must declare `[[immediate(...)]]` root constants and the view as `[[constant(0)]] view: view::Constants`, even if it doesn't use them. Buffer registers depend on what a file declares, so every file has to declare the same.
- `import name;` looks for `name.bento` beside the file, then in the engine's `Content/Shaders`. `import std;` is Bento's standard library.
- Static samplers have the same numbers as in `Common.hlsli`: `[[sampler(1)]]` is `s1`.
- The editor compiles Bento itself, so xmake doesn't report its errors. The log does, on first use and on F5.

Names follow Bento's own style, layout follows Koi's C++:

- `snake_case` for files, modules, functions, fields and variables, `PascalCase` for structs and enums, `UPPER_CASE` for constants.
- Braces go on their own line. `with (...)` goes on its own line too, indented under the function.
- Write a variable's type, unless the right side already names it: `let source = input.root.source as [texture; 2]f32;`.
- In a group of fields or variables, line up the `:` and the `=`:

```
let low  : f32x3 = c * 12.92;
let high : f32x3 = 1.055 * std::pow(c, splat3(1.0 / 2.4)) - 0.055;
```

- With a single line, or names of the same length, it's just `let x: f32 = 1.0;`.

## F5 in the editor

**F5** runs the same build as xmake, inside the editor and into the same folder, then rebuilds the pipelines of the shaders it recompiled. **Shift+F5** recompiles everything. The editor also runs it once at startup, which catches edits made since the last xmake build.

If a shader fails to compile, the errors are logged and the editor keeps using its last good build. A shader missing from `Shaders.toml` doesn't load at all: the log names the `Shaders.toml` to add it to.

Cook runs the build first, so the cooked game always gets current shaders.
