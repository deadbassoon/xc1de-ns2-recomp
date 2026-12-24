# Other areas (pointers until a page is written)

Conventions: [README.md](README.md). Nothing here has had its facts harvested yet; each line says where they are now.

- **Shaders / NVN state**: `xc1de/src/features/gfx_ns2.cpp` (lib_nx.ini overrides section 1, shadow constants section 4; the `kGfxVerified` option list), `shader_prepare.cpp`, issues 0046, 0061 (shadow samplers), 0059 (descriptor sets), 0068 (DLSS mode follows input size). Shadow resolve filter fs hashes are listed in gfx_ns2.cpp near line 2014. [pointer]
- **NVN barriers around skinning**: the game issues an NVN barrier inside a render pass between character draws that read blended bone matrices and the next skinning draw that rewrites them; it orders those reads before the writes (write-after-read). A replay that drops it (RT `[nvn] barrier_keeps_pass` before the 0073 fix) shows one-frame hair / body explosions in bursts (Juju, Sharla, Dunban close-ups). [measured: bisected, 8/8 runs clean without the drop vs 4/8 exploding] (issue 0073). Which buffer holds the palette (UBO or SSBO) is not established.
- **Shadow-map samplers (fragment shaders with a depth-compare sample, shader cache 2026-12-16: 20 of 11829)**:
  `ef5a50554a300cb9` - forward shader (perspective, 7 more samplers) with the sun-shadow code of the resolve 477de85c: cascade
  matrices `fp_c3[4..15]`, 4 taps `[16..27]` for tcb_A / C / E by sampler2DShadow; not in `kShadowResolveRules`. [read in SPIR-V] (issue 0087)
  `90c5f2462fd81f4f` - volumetric slices: 34 full-screen draws a frame into two R8 160x90 targets (blend ADD / MIN), one compare tap per
  sample of cascade t139 (tcb_8) and t141 (tcb_A), no texel-size constants. These are the "32 forward compare draws" of issue 0046 run I. [measured: trace, Colony 9 residential 17:0x] (issue 0087)
  The other 16 take 1-3 compare taps (525769925600bbd5, 7db58a4d0cd5863d: tcb_E; 18c1fa553659bb56: tcb_A / tcb_C, constants in fp_c4; 97609f8637aef66a: tcb_8); layouts not read. [measured: SPIR-V scan] (issue 0087)
- **lib_nx.ini** and the post-effect switches: [render-settings.md](render-settings.md). Keys relevant to resolution: framerate.md.
- **Input**: `input.cpp` (controls.ini factory text, live input source, scripted input), `prompts.cpp` / `prompts_live.h` (button atlas swap, 0dd8e91). Addresses: not harvested. [pointer]
- **Saves**: issues 0011 (slot pictures / textures garble), 0048 (fixture library). The fixtures' slot numbering is the load menu's, not the file's (colony9-shadow-tree: file slot 02 = menu slot 1). [pointer]
- **Hook sites**: `xc1de/sites/sites-{main,sdk,rtld}.txt` list every entry hook (chunk decompressors, the dense grass draw, X's constructor / teardown, the graphics heaps' creator `0x75b2a0`; sdk: nn::os thread manager ctor `sdk+0x170030`, VAMM region init `sdk+0x16dcc0`; rtld `+0x1470`).
- **Map ids** (`/seamwork/mpfmap/<id>/bin` in the area-load log lines): `ma0101` Colony 9, `ma0301` Gaur Plain, `ma0501` Satorl Marsh; `ma0000` is loaded first, before any save. [measured: play and fixture logs] (0048, 0135)
