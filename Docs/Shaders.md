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
- **Flags follow the build mode.** Every mode but `game-release` embeds debug info (`-Zi -Qembed_debug`) for PIX. Modes other than `*-debug` pass `-O3`. Warnings are errors in every mode.

Planned keys, **not implemented yet**: file/shader/variant-level `optimize`, `debug` and `args`; `entry`, `model`, `exclude`, file-wide `defines`/`includes`.

## What the build makes

The `KoiShaders` rule runs `ksc` (`Koi/Tools/ShaderCompiler`) during the normal build. It writes to `<target autogendir>/Built/Shaders/`:

- a `.cso` per variant
- a `.refl.toml` per variant: stage, entry, model, the dxc shader hash and, for compute, `numthreads`
- `Manifest.toml`, listing each variant's source, defines, outputs, hash, every file it includes and a hash of its compile arguments

It only recompiles a variant when its source, an included file, its arguments or the dxc version changed. `xmake -r` recompiles everything. Outputs for shaders you remove from `Shaders.toml` are deleted, so they don't end up in a cooked build by mistake.

## Using a shader

Refer to a shader by its virtual path without the extension:

```cpp
constexpr koi::ComputePipeline kBlur{ .ComputeShader = "project://Content/Shaders/BlurCS" };
```

**Pipelines can't pick a permutation yet.** `RasterPipeline` / `ComputePipeline` only know the path, so a shader used through them must have no `permutations`. Variants are only reachable through `ShaderCache::Get().GetShader(path, defines)` for now.

See [Rendering](Rendering.md) for root constants, the shared Interop structs and binding.

## F5 in the editor

The editor compiles too. **F5** recompiles every shader whose source or includes are newer than its `.cso`, then rebuilds the pipelines that use it. **Shift+F5** recompiles everything. If a shader fails to compile, the errors are logged and any pass using it draws nothing until you fix it.

Shaders that F5 compiled aren't seen by Cook; Cook only takes what the xmake build produced. It warns if a built shader is stale or missing, so **build before you Cook**. A shader that F5 compiles but `Shaders.toml` doesn't list works in the editor and is missing from the shipped game.
