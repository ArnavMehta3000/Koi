# ImHex patterns

`patterns/Koi.hexpat` decodes every Koi binary asset (`.kmesh`, `.ktex`, `.kmat`, `.kskel`, `.kanim`): the `KOIA` header, the chunk table,
and each chunk's contents (vertices, skin weights, bones, indices, submeshes, material slots, texture mips, material params,
joints, animation channels and keys, import settings).
Names from the `STRS` chunk and UUIDs are resolved inline.

Setup: in ImHex, **Settings → Folders → add `Tools/ImHex`**. Opening a Koi asset then offers the pattern automatically
(it matches the `KOIA` magic); otherwise pick it from **File → Import → Pattern File** or the Pattern Editor.

From the command line (dumps JSON):

```sh
imhex --pl format -I "C:/Program Files/ImHex/includes" -p Tools/ImHex/patterns/Koi.hexpat -i <asset> out.json
```

The structs mirror `Koi/Engine/Assets/{AssetFile,MeshFile,TextureFile,MaterialFile,SkeletonFile,AnimationFile}.h` and the editor's import settings;
update the pattern when a chunk layout changes.
