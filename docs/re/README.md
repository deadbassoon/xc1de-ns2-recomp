# Reverse-engineering knowledge base (issue 0069)

What we have worked out about XC1 DE NS2 2.0.0 (`main`, the lifted binary in `xc1de/`), so a function, struct or
global is looked up here before it is re-derived. Look here **before** grepping closed issues or reading the lift.

Addresses, names, offsets and descriptions only: no game bytes, no lifted code (docs/INVARIANTS.md). A hash or a
size is fine; a hex dump of code or data is not.

## Pages

| page | covers |
|---|---|
| [animation.md](animation.md) | pose objects, the pose blend `main+0x19e20` (layouts, exact float semantics), its caller |
| [app-components.md](app-components.md) | process / framework / app / component chain, the owner O, renderer, ctx, S, W (one of each per process) |
| [renderer-fx-arena.md](renderer-fx-arena.md) | the per-ctx object X, its 128 KiB fx arena, the instance stream, the grass cell pool |
| [grass.md](grass.md) | grass / foliage: the dense group draw, record layout, map chunk decompressors, distance options |
| [props.md](props.md) | placed map props: distance tables, placement chunks and their culling nodes, limits (0137) |
| [memory-heaps.md](memory-heaps.md) | the game's heaps and allocators (survey in progress, issue 0066) |
| [render-settings.md](render-settings.md) | lib_nx.ini, the settings object S, the post-effect slots P, who reads which effect switch (0115), the tone map and the formats around it (0136) |
| [framerate.md](framerate.md) | frame limiter, 120 fps guard, UI lerp, dynamic resolution |
| [frame-jobs.md](frame-jobs.md) | main's frame order, the job system object G, the render job, the worker update passes A/B/C (0077) |
| [film-media.md](film-media.md) | pre-rendered film playback, cutscene crash (0026, 0027) |
| [misc.md](misc.md) | shaders / NVN state, input, saves: pointers to the code until a page is written |

Machine-readable names: [`xc1de/re/symbols.tsv`](../../xc1de/re/symbols.tsv) (see below).

## Conventions

- **Address**: `main+0x6aa520` is the offset from the module base; the guest VA is `0x7100000000 + offset`
  (`f_71006aa520` in the lift, the map and thread dumps). Pages use the `main+0x...` form, `symbols.tsv` the full VA.
  Other modules: `sdk+0x...`, `rtld+0x...`, `subsdk0+0x...`.
- **Struct fields**: `[X+0x7150]` is the field at offset 0x7150 of the object X; `u32 [X+8]` names the type.
- **Fact format** (one bullet or table row each):
  `address or field - what it is / does. [confidence] (issue NNNN)`
- **Confidence**: `[read]` read in the lift or disassembly; `[measured]` seen in a run (say which); `[guess]` a
  hypothesis, kept so nobody has to re-think it. A later fact that contradicts an earlier one does not delete it:
  both are recorded with their issue numbers under "Conflicts" on the page.
- **Source**: the issue that established it (`0064`), or the commit/file for older work. The issue holds the long
  evidence; the page holds the result.
- A page says at its head which issues it is built from and what is known to be missing ("Open").

## symbols.tsv

`address<TAB>module<TAB>kind<TAB>name<TAB>note<TAB>issue`, sorted by address, one line per address; only functions,
globals and vtables that are worth seeing by name in a dump. `kind` is `fn`, `global` or `vtable`. Names are
`Class::method` style when a class is known, otherwise `area::what` (`grass::DrawDenseGroup`). `tools/ci/check.ps1`
checks the file (sorted, unique, well-formed, inside the module's range).

`tools/build/guest-symbols.ps1` merges it into the names sidecar (`xc1de_boot.names`) next to the dynsym names; ours
win where both name an address. Thread dumps, the profiler and crash reports then show our name, e.g. `main
grass::DrawDenseGroup` instead of `f_71006aa520`. A rebuild of the sidecar (`tools\build\build.ps1` or
`build-release.ps1`) is needed for a change to show up in a run; no re-lift is needed.

## Adding a fact

1. Put it on the page of its subsystem (or start a page and list it above), in the fact format.
2. If it names a function or global worth seeing in dumps, add a `symbols.tsv` line (keep it sorted).
3. Same branch as the work that established it (docs/ISSUES.md, definition of done, point 8). Briefs for new issues
   point at the pages before the lift is read.
