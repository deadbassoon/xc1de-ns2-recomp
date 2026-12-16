# Other areas (pointers until a page is written)

Conventions: [README.md](README.md). Nothing here has had its facts harvested yet; each line says where they are now.

- **Shaders / NVN state**: `xc1de/src/features/gfx_ns2.cpp` (lib_nx.ini overrides section 1, shadow constants section 4; the `kGfxVerified` option list), `shader_prepare.cpp`, issues 0046, 0061 (shadow samplers), 0059 (descriptor sets), 0068 (DLSS mode follows input size). Shadow resolve filter fs hashes are listed in gfx_ns2.cpp near line 2014. [pointer]
- **lib_nx.ini**: `romfs/monolib/shader/lib_nx.ini` is the engine's render tuning file read once at boot; the port rewrites a copy into `work/xc1de_gfx/romfs` (RomFS overlay). Keys relevant to resolution: framerate.md. [read] (gfx_ns2.cpp)
- **Input**: `input.cpp` (controls.ini factory text, live input source, scripted input), `prompts.cpp` / `prompts_live.h` (button atlas swap, 0dd8e91). Addresses: not harvested. [pointer]
- **Saves**: issues 0011 (slot pictures / textures garble), 0048 (fixture library). The fixtures' slot numbering is the load menu's, not the file's (colony9-shadow-tree: file slot 02 = menu slot 1). [pointer]
- **Hook sites**: `xc1de/sites/sites-{main,sdk,rtld}.txt` list every entry hook (chunk decompressors, the dense grass draw, X's constructor / teardown, the graphics heaps' creator `0x75b2a0`; sdk: nn::os thread manager ctor `sdk+0x170030`, VAMM region init `sdk+0x16dcc0`; rtld `+0x1470`).
