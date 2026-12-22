---
id: 0050
title: Write-watch poll: hot/cold split of the 1.1 ms GetWriteWatch on the frame builder (0047 item 5)
type: feature
status: resolved
severity: S3
area: fps
found_in: dev@55194a0
branch: feature/write-watch-split
plan:
reports: []
soak:
---

<!--
type:     bug | feature | chore
status:   new | triaged | in-progress | fix-ready | verifying | resolved | wontfix | duplicate | cant-repro | reopened
severity: S1 crash, softlock or save risk | S2 wrong in normal play | S3 minor | S4 polish
area:     gfx | fps | ui | input | audio | media | load | launcher | setup | tooling | runtime
found_in: the commit in F:\Games\XB\INSTALLED.txt when it was seen
reports:  F:\Games\XB\work\reports\<stamp> folders (evidence stays there, never committed: it is game content)
soak:     intermittent issues only: how long without a recurrence before it can be resolved ("3 sessions", "2 h")
The lifecycle and the definition of done: docs/ISSUES.md.
-->

## Summary
From the 0047 survey (ranked item 5; read `docs/issues/0047-performance-survey-ranked-speed-ups-for-weaker-h.md` "Survey findings, leg 2" and "Ranked list"): the write-watch poll at
each submit of the frame builder (guest-83) is one `GetWriteWatch` over the ~46 MiB working set, 1.07-1.11 ms per frame
(0.73-0.88 on the V-cache CCD). Watch only pages written lately; protect the rest so the first write faults once and moves
the page into the watched set.

## Repro
1. `perf_rotate.tt` (film-0027, reference ini, fps 120): `mirror_capture time: at submit ... poll 1.07-1.11 ms` lines.

## Expected / Actual
- Expected: poll <= 0.15 ms; builder -0.8 to -1.0 ms.
- Actual: 1.1 ms.

## Evidence
`mem/write_watch.cpp:750`, `nvn_gpu_pool.cpp:1610` (0047 table). `[nvn] mirror_valid_s=5` did not help (0047).

## Root cause
Not a defect: a cost of the full-range write-watch design. Measured (see Regression check): the poll is ~1,500 GetWriteWatch
calls a capture over a fragmented armed set of ~18k VAMM pages, of which ~400 are written within any 120 polls.

**Where the time goes (2026-12-14 evening, measured; replaces "one big span" and "wider coalescing" above and in History):**
- `GetWriteWatch` **fails (ERROR_INVALID_PARAMETER) on a range that crosses two host reservations** (two adjacent 64 KiB
  `MEM_RESERVE|MEM_WRITE_WATCH` allocations, queried in one call: error 87; ctypes test). MapPhysicalMemory reserved every 64 KiB
  granule on its own (`svc_memory.cpp`), so the `[memory] ww_span` path of `capture_poll` failed at its first span longer than a
  granule and the per-granule pass did the work: **one call per granule that holds a watched page**. Gap coalescing can never
  help with that layout, and the split was already at its floor (~160 granules hold a pinned or lately written page).
- Costs fitted from the runs below (key off 1,500 calls = 2.04 ms; split 177 calls = 0.44 ms; one reservation 3.5 calls a
  region = 0.36 ms): a call ~1.2 us, a page passed over ~2.5 ns, and **each page reported with RESET ~0.8 us** (the dirty bit
  cleared and flushed). ~270 pages are written every frame (20.7 a region poll, the same ~400 pages), so **~0.22 ms of the poll
  is the reset of written pages**, whatever the layout. Poll <= 0.15 ms is not reachable with GetWriteWatch(RESET) each frame.
- `VirtualQuery` walks every page of the block it answers for: 1.5 us for 64 KiB, 5.9 us for 1 MiB, 9.3 us for 2 MiB,
  373 us for 64 MiB, 5.3 ms for 640 MiB (ctypes, committed and touched pages). `mem::is_mapped` (the game hooks call it many
  times a frame) and write-watch arming use it: long reservations need both bounded.

## Fix
xc1de-feature (Opus; design first, written into the issue before code). Risks named by 0047: pages made read-only must never
break host-side writes into guest memory (file reads, kernel/HLE copies, DMA-like paths: every host write path must unprotect
first or go through a helper); the mirror_capture flicker fixes (0011's gate, the waterfall mist, 0027's film slots) rest on this
code. Behind a config key, default off until the soak passes; diagnostics first (0047 "Diagnostics wanted": GetWriteWatch
calls / span / hot-page count on the `mirror_capture time` line, a write-fault counter).
Guards: poll <= 0.15 ms; save_pictures_0011 check; film_0027 + film_slots.py at present_ahead=1 render_scale=3; event_theater_0026
at max multipliers; a 20-minute soak with 0 errors; unit tests for the hot/cold page set (fault moves a page, decay moves it back).

### Design (xc1de-feature, 2026-12-14, before code)

Scope: VAMM regions only (`Region::vamm`, the MapPhysicalMemory pools in the alias window, polled by `capture_poll`). Heap
regions already work by protection and are not touched. Keys: `[memory] ww_hot_cold` (default 0, read once at start) and
`[memory] ww_hot_polls` (default 120: polls without a write before a watched page is protected again; ~1 s at 120 fps).

**A finding the brief did not name.** VAMM pages are write-*watched* rather than protected on purpose: "a protection change
under a live GPU import of these pages hung the NVIDIA GPU once the CPU and GPU overlapped" (`kernel/svc_memory.cpp:812`).
Heap pools are imported through a private view (another VA), so their protection changes never touch the imported PTEs;
a VAMM pool is imported at its own address (`import_pool`, `viewed == false`). Rule of this design: **no page under a
live host-pointer import ever changes protection.** Under `mirror_capture` most binds do not import (`need_import =
false`), but write-backs (`mirror_capture_end` -> `pool_chunk`), first-use copies (`mirror_src`) and LIVE escapes do,
chunk by chunk (32 MiB). How many armed pages lie under imports decides what the split can win on NVIDIA: that is the
first diagnostic, measured before the split itself is written. If (nearly) every armed page is under an import, stop and
report (the split cannot help without changing the import scheme).

**Page states** (per page of a VAMM region; new bitmaps `cold`, `faulted`, `pin`; new `last_wr[page]` = the region's poll
number when a write was last seen, and a per-region poll counter):
| State | bits | protection | in the poll's spans |
|---|---|---|---|
| U unarmed | prot 0 | RW (or the guest's own) | no |
| H watched (hot) | prot 1, cold 0 | RW, write-watched | yes |
| C cold | prot 1, cold 1 | PAGE_READONLY (ours) | no |
| pinned | pin 1 (with U or H, never C) | as U/H | as U/H |
Invariants: cold implies prot; cold and pin never together; ww makes no VAMM page read-only except a C page; a write
completed before a poll's query is reported by that poll.

**Transitions**
- arm (owner, exclusive lock): U -> H, ResetWriteWatch, `last_wr = now`. H, C stay (arm of a C page keeps it C).
- poll (`capture_poll`, owner, exclusive): GetWriteWatch(RESET) over the coalesced spans of H pages only (today: of every
  armed page); reported pages and `faulted` pages go to `out`, `faulted` cleared, `last_wr = now`.
- decay (inside the poll, key on, every 8th poll, at most 64 runs per poll): H pages with `now - last_wr >= ww_hot_polls`,
  not pinned, not under an OsWriteScope (`os_write_overlaps`, as `arm` does) -> VirtualProtect(READONLY) per run, **then**
  GetWriteWatch(RESET) over the run (a write between the last query and the protect is reported in this poll), set `cold`.
- write fault (VEH, any thread, shared lock): C -> H: clear `cold`, VirtualProtect(RW) (the previous protection must be
  READONLY, else it is given back and the fault passes on, as `release_page` does), set `faulted`, `last_wr = now`. The page
  stays armed and valid, as a write-watched write leaves it. Two threads faulting on one page: the existing `releasing`
  count protocol of `release_page` (count up before the bit goes, wait while a release is in progress).
- release (`before_os_write`, `forget`, `release_written`, the failed-query drop in `capture_poll` / `poll_write_watch`,
  `region_destroy`): H or C -> U (prot, valid cleared, written set, as today); a C page is made RW first under the same
  protocol, and a caller that finds another thread mid-unprotect waits for it (so a ReadFile never meets a read-only page).
- import pin (render thread, `import_range` before vkGetMemoryHostPointerPropertiesEXT, only for imports of the pool's own
  VA): every C page in the range -> H, `pin` set; a registry of pinned ranges (address, size) with one entry per import, so
  overlapping chunk and span imports are counted. Unpin in `destroy_chunk` after vkFreeMemory: the range leaves the
  registry and `pin` bits are recomputed from what is left. A region created later takes its pins from the registry.

**Host write paths into VAMM pages** (each must leave no C page in the way)
1. Guest code and host user-mode stores (HLE services' memcpy, testtools, driver user-mode code): fault -> VEH -> C -> H.
   The VEH is registered first (`AddVectoredExceptionHandler(1, ...)`), as for heap pages today.
2. Kernel-mode writes (they fail with ERROR_NOACCESS instead of faulting): `ReadFile` into guest buffers in
   `fs_romfs.cpp:1340` and `fs_volume.cpp:55` hold an OsWriteScope already. **Gap found:** `fs_romfs.cpp:1465` (`read_rec`,
   reached from the mods tail `read_tail` at :1590 and the ard record reads at :1487/:1498) ReadFiles into the guest's
   buffer with no scope (also a gap for armed heap pages today): gets an OsWriteScope. Other ReadFile/ReadProcessMemory
   calls (`amiibo.cpp`, `nvn_shaders.cpp`, `gfx_ns2.cpp:1171`, `tt_game.cpp:34`, `sampler.cpp`) write host buffers or only
   read guest memory (reading a read-only page is fine). No recv/WSARecv/WriteProcessMemory into guest memory (grep).
3. Mapping and protection changes: `memory.cpp` commit/decommit/protect hold OsWriteScope; `svc_memory.cpp` Map/Unmap-
   PhysicalMemory call `forget` first (:821, :877): release -> U before the change.
4. Writers that check the protection first: `core/cheats.cpp` `safe_write` (VirtualQuery, refuses a read-only page; the
   same gap for heap pages today): calls `before_os_write` on the target first.
5. GPU writes (write-back copies into the pool import, query results): DMA through the import, no fault; those pages are
   pinned, so never C and never re-protected under the import.

**mirror_capture ordering (0011, `gfx/nvn/nvn_capture_order.h`)** The rules assume (a) `capture_poll` at the submit returns
every armed page whose CPU write completed before the poll, (b) reported pages stay armed and valid, (c) `cap->done`
is read before the poll. The split keeps all three: H pages get the same GetWriteWatch(RESET); a C page cannot be written
without a fault, the faulting thread holds the shared lock (a running poll holds it exclusive) and sets `faulted` before
the write retries, so a write completed before the poll is in `faulted` and reported; decay protects before its last
query of the run. A page reported through `faulted` whose retried store lands just after the poll is copied with its old
bytes and reported again by the next poll (its watch bit is set by the store): the same as a write that races a poll
today. The fault does not invalidate or disarm, so `copied_at`/`cpu_wr_at` stamps, the in-flight exclusions and the
write-back list see exactly what they see now. The take/begin split (`mirror_capture_take` on the game thread,
`mirror_capture_begin` on the render thread) is unchanged.

**Steps**: (1) diagnostics on the `mirror_capture time` line, key off: GetWriteWatch calls and MiB scanned per poll,
armed pages, pages returned per poll, distinct pages written in the last `ww_hot_polls` polls (the would-be hot set),
armed pages under imports; with the key on also H/C counts, cold write faults/s, pages decayed/s, protect calls/s;
one perf_rotate run, decide. (2) the states above behind the key + unit tests (real write-watched reservation in the
alias window: decay protects after the window; a write faults, the page is H and reported; ReadFile into a C page with
OsWriteScope works; a pin unprotects and blocks decay; destroy unprotects; a write between the last poll and the decay is
reported). (3) perf_rotate key on vs off, then the rendering guards above.

### Second mechanism: `[memory] vamm_run_reserve` (2026-12-14 evening, default off)

MapPhysicalMemory reserves the new granules of one call as one host reservation, cut at every 2 MiB of address
(`svc_memory.cpp`, `g_phys_runs`), instead of one per granule; `capture_poll` cuts its spans at the reservations' ends
(`mem::ww::vamm_reservation`, announced by the kernel) and joins watched words across gaps of up to 4 words (1 MiB). No
protection changes, no faults: it has none of the split's risks (imports, kernel-mode writes). What it changes:
- A granule unmapped out of a reservation is decommitted (it faults like a released one, maps again with zero pages) and its
  host address stays reserved until the reservation's last granule is unmapped: `alias_alloc` (MapSharedMemory /
  MapTransferMemory windows) at such an address would fail. The game maps those elsewhere (not seen in the runs).
- Queries now really cross granules, so their RESET also clears the watch bits of unarmed pages between armed ones (the
  `[memory] ww_span` note of 2026-11-26; until now that path could not run past one granule). `arm` resets the record of the
  pages it arms, and the film check below covers the case that note names.
- `mem::is_mapped` answers from the vm map for MapPhysicalMemory pages (state `kMemAlias`, read-write) while such
  reservations exist; anything else still asks the host. The 2 MiB cut bounds what is left on VirtualQuery (arming).
- First try without the cut (one reservation per call, whole pools): poll 0.36 ms, but 54-70 fps with a ~90 ms stall every
  1-3 s (run `20261214-220444`, FAIL: script not finished in 200 s): VirtualQuery over 640 MiB blocks.

## Regression check
Unit tests for the page-set rules plus the poll time before/after and the rendering checks above, all with the key on.

**Done so far** (commit e32f084; the runs' build-info says 0b085a8 dirty: the DLL was built before the code commit, same code):
- Unit: `nxrt_tests write_watch`: 9/9 pass, new `vamm_hot_cold_pages` (decay protects after `ww_hot_polls` quiet polls, a
  written page stays watched; a write to a cold page faults once, stays armed and valid, the next poll reports it once; ReadFile
  into cold pages fails without an OsWriteScope and works with it; `release_written` and `forget` unprotect; `import_pin` makes
  cold pages writable and blocks decay, overlapping pins counted; unpin lets them go cold again) and
  `vamm_destroy_makes_cold_pages_writable`. Full suite `tools\ci\unit-tests.ps1`: 161/161. `check.ps1`: ok.
- Diagnostics run, key off (`runs\20261214-143557` in `F:\Games\XB\work\sandbox\write-watch-split`, settings: reference
  ini + `xc1de.fps=120 (-Set)`; PASS, 0 errors; other agents' games/builds may have overlapped, not recorded): measured turns
  poll **2.03-2.05 ms** per capture (13 VAMM regions; per region poll 114-115 GetWriteWatch over 10.2 MiB, so ~1,500 calls a
  capture: the cost is the number of calls over a fragmented armed set, not one big span as 0047 assumed); armed 17.5-18.1k
  pages, **1.55-1.63k under a GPU import** (9 %), **written in the last 120 polls 388-407** (2.3 %). Fps 116.0 / 116.0, 1% low
  98.0 / 97.9, guestWait 0.3 ms.
- Key on (`memory.ww_hot_cold=1 (-Set)`, otherwise the same): `runs\20261214-144028` and repeat `runs\20261214-144641`, both
  PASS, 0 errors: poll **0.39-0.44 ms** (per region poll 12.3-13.6 calls over 1.1-1.2 MiB; cold 15.2-17.1k pages; 30-63 cold
  writes and 37-86 pages made cold per 10 s while turning). The builder saves ~1.6 ms. **But the frame is worse**: 112.1-115.3
  fps, 1% low 66.3-78.4, guestWait 1.2-1.6 ms; standing before the turn also worse. Same signature as 0047's `hcfff` run (a
  faster builder alone); filed as **issue 0055**. Not judged as this feature's fault yet, but it is what a player would get.
- (Guards and soak: second round below.)

**Second round (2026-12-14 night to 12-15; DLL fd86c78, clean; sandbox `F:\Games\XB\work\sandbox\write-watch-split\runs\`).**
All runs: reference ini, `xc1de.fps=120`, `sched.render_place=3` (what 0055's auto picks on this PC; the log confirms
`render_place = 3`), fixture film-0027, PASS with 0 errors and 0 unclaimed write faults unless said. `summary.json` of
`215834` and `220933` names the commit of the moment the run was queued (8da478c / 8c421e6); the DLL copied when the run
started was the fd86c78 build in both (built before either started).
- Unit: new `write_watch.vamm_poll_spans_stop_at_reservations` (4 queries for 4 reservations where the per-granule pass
  needs 16; a wrong announcement falls back and loses no write; unarmed pages between armed ones are not reported) and
  `svc_memory.map_physical_memory_run_reserve` (2 MiB reservations, a hole is decommitted and maps again zeroed, a
  reservation is released with its last granule, `is_mapped` right across holes and reservation ends, key off = one
  reservation per granule). `tools\ci\unit-tests.ps1`: 162/162. `check.ps1`: ok.
- `perf_rotate.tt`, 200 s, measured turns (one 10 s window lies fully inside):

  | `ww_hot_cold` | `vamm_run_reserve` | run | poll ms | GetWriteWatch / region poll | fps mean / 1% low | guestWait ms |
  |---|---|---|---|---|---|---|
  | 0 | 0 | `215834` | 1.88-2.31 | 108.1 over 9.8 MiB | 115.9 / 92.3 | 0.5 |
  | 1 | 0 | `224016` | 0.379 | 12.6 over 1.1 MiB | 116.0 / 97.6 | 0.9 |
  | 0 | 1 | `221654` | 0.354 | 8.6 over 9.4 MiB | 115.8 / 99.2 (one 28 ms frame) | 0.5 |
  | 1 | 1 | `220933` | **0.160** | 1.9 over 1.1 MiB | 116.0 / 97.0 | 1.2 |

  With the render thread placed, the key on loses no frames (0055's finding holds: the earlier loss, 1% low 66-78, was the
  unplaced render thread). The frame rate is at the 116 cap in all four, so the gain is builder time (about -1.9 ms a frame with
  both keys), not fps on this PC. Goal "poll <= 0.15 ms": 0.160 in the turn, 0.144-0.145 later in the soak.
- Rendering guards, both keys on (`memory.vamm_run_reserve=1`, `memory.ww_hot_cold=1`), `-DebugMode`:
  - `save_pictures_0011.tt` (110 s), run `223221`: `save_pictures_0011_check.py` PASS (corr 0.959 / 0.906 / 0.844, the
    values of the fixed build in 0011).
  - `film_0027.tt` (440 s, `nvn.present_ahead=1`, `gfx.render_scale=3`, `nvn.film_slot_trace=1`), run `231153`:
    `film_slots.py` PASS (steps back 0, not matched inside 0; 2 films, 3411 presents); 1,977 cold writes and 2,270 pages
    made cold in the last 10 s of it, poll 0.148-0.159 ms.
  - `event_theater_0026.tt` (420 s): run `20261215-024313`, `xc1de.grass_distance=4`, `gfx.shadow_scale=4` (0026's command also
    names `xc1de.draw_distance` / `xc1de.lod_distance`: not in `config/keys.tsv` any more, agent-run refuses them): PASS,
    0 errors, testtools pass, the cutscene shots show the scene; poll 0.114 ms.
  - Soak `tests/tt/soak_rotate.tt` (new: load, then turns right/left with a 5 s stand every fourth): first try `233456`
    ended at 900 s by the testtools wall-clock limit (`test.wall_timeout_s` default; agent-run FAIL for that reason only):
    12.6 minutes of turning, 0 errors, 73 windows all at 116.0 mean, lowest 1% low 91.0, 2 hitch frames, poll 0.144 ms.
    Second try with `test.wall_timeout_s=1600`, run `20261215-025243`: **PASS, the script's full 20.9 minutes of turning**
    (SOAK_START 143 s to SOAK_END 1395 s), 0 errors, 0 unclaimed write faults, 0 failed queries, 123 windows all at 116.0
    mean, lowest 1% low 90.9, worst frame 15.4 ms, 2 hitch frames; poll mean 0.141 ms (max 0.151).

**Review round (2026-12-15, DLL 2d68db0).** Finding fixed: see History. Regression check
`svc_memory.map_physical_memory_run_reserve_arm_races_unmap` (a test hook arms a page of the emptied granule between the
unmap's forget and its decommit): without the fix FAIL (`d.armed == 0` left 1), with it PASS; `unit-tests.ps1` 162/162
(svc_memory 24/24), `check.ps1` ok. Game, both keys on, `sched.render_place=3`, `xc1de.fps=120`:
- `perf_rotate.tt`, run `20261215-034837`: PASS, 0 errors, 0 unclaimed faults; 116.0 fps, 1% low 101.3, poll 0.142 ms
  (1.9 GetWriteWatch a region poll), guestWait 1.2 ms.
- `save_pictures_0011.tt` (`-DebugMode`): run `20261215-035730`: PASS, 0 errors, 0 unclaimed faults;
  `save_pictures_0011_check.py` PASS (corr 0.959 / 0.906 / 0.844).

**Ready to default on?** Every guard of the brief passes with both keys on, on this PC (NVIDIA, 16 threads), with the
render thread placed. **Not switched on in this branch**, for two reasons the main session decides on:
1. Without render placement the split on cost frames (first round: 1% low 66-78 against 98). 0055's `render_place = auto`
   is not on dev yet; the keys should default on only after it is.
2. `vamm_run_reserve` changes MapPhysicalMemory for every title of the runtime and was only run with XC1DE NS2 at Colony 9,
   the title menus, two films and the opening cutscene: no area change, no long streaming walk (pools unmapped and mapped
   again is where a half-emptied reservation could get in the way of a MapSharedMemory / MapTransferMemory window).
   `ww_hot_cold` puts page protections on memory the GPU driver may import later (pinned at import, tested here on NVIDIA
   only; AMD and Intel not run).
Each key alone is also safe to try (0.35-0.38 ms); only both together reach the goal. Suggested: merge with the keys off,
the user plays a session with both on (Verify steps), then flip the defaults together with or after 0055.

## Diagnostics added
<!-- every probe, key or log added while working on this; each is removed or promoted (debug key + docs) before resolved -->
- Log line `nvn.pool: mirror_capture poll, last 10 s: ...` (beside the existing `mirror_capture time` line, same 10 s cadence,
  not behind a key): polls, GetWriteWatch queries and MiB spanned per poll, pages written per poll, armed pages, of them under a
  GPU import, armed pages written in the last `ww_hot_polls` polls (the watched-set size), and with the split on: cold pages,
  cold writes (faults), pages made cold, VirtualProtect calls. Promoted (it is the split's only health signal; cost: one
  bitmap pass over the VAMM regions every 10 s). API `mem::ww::capture_diag`.
- Keys `[memory] ww_hot_cold` (default 0) and `[memory] ww_hot_polls` (120): the feature itself, documented in
  `config/key-docs.tsv`; not debug keys (they change what the player gets).
- Key `[memory] vamm_run_reserve` (default 0): the second mechanism, same status. API `mem::ww::vamm_reservation`,
  `vamm_reservations_exist`.
- `tests/tt/soak_rotate.tt`: kept (a general soak script; needs `-Seconds 1500 -Set test.wall_timeout_s=1600`).
- No probe is left to remove.

## Verify steps
<!-- what the user does on the installed build; shown in the dev panel's verify queue. Short, concrete, observable. -->
Both keys are off by default: without step 1 the build plays as before.
1. In `nxrt.ini` set `[memory] ww_hot_cold = 1` and `vamm_run_reserve = 1` (and `[sched] render_place = 3` until 0055 is in).
2. Play 20+ minutes: load a save, walk Colony 9 and one other area, open the save/load list (slot pictures show), watch
   one pre-rendered film (Event Theater) and one real-time cutscene. Expected: no flicker, no black slot pictures, no
   crash or freeze, frame rate as before.
3. In the session log, the lines `mirror_capture time` show `poll` at about 0.15 ms (2 ms without the keys) and
   `mirror_capture poll` shows `hot/cold on`; there is no `unclaimed write fault` line.

## History
- 2026-12-15 (review, 1 important finding, fixed in 2d68db0): with `vamm_run_reserve`, UnmapPhysicalMemory forgot an
  emptied granule's tracked pages in its loop and decommitted the granule only at the end, keeping the reservation. A
  page `arm()` armed in between (VirtualQuery still saw it committed; no OsWriteScope over the range) stayed armed and
  valid over memory that was gone, and since the reservation lives on, the poll's GetWriteWatch no longer fails for it
  (the old safety net: a released granule's query fails and its pages are dropped). Fix (`svc_memory.cpp`, after each
  MEM_DECOMMIT): `mem::ww::forget` of the decommitted stretch again; from then on `arm` refuses the pages (not committed).
  Not changed: the per-page decommit of a granule that keeps other mapped pages has the same order (forget, then
  decommit) with and without the key; it is older than this issue.
- 2026-12-15 (xc1de-feature, second round): found why the poll could not get under 0.4 ms (GetWriteWatch cannot cross two
  reservations; MapPhysicalMemory made one per granule) and added `[memory] vamm_run_reserve` (8c421e6, fd86c78). Measured
  the four key combinations with `sched.render_place=3`: no frame loss with the split on; poll 2.0 -> 0.16 ms with both
  keys. Guards and soak with both keys on: see Regression check. Both keys stay default off.
- 2026-12-14 (xc1de-feature): design written and committed (0b085a8), then implemented behind `[memory] ww_hot_cold` (e32f084):
  unit tests and check green, 3 perf_rotate runs. The split works (poll 2.04 -> 0.40 ms, no errors, no unclaimed faults) but
  frames at the cap get worse with it (issue 0055); poll is above the 0.15 ms goal (pinned imported pages and the 1-word gap
  coalescing leave ~160 calls a capture). Left at in-progress; key stays default off. Next, for whoever continues: (1) 0055
  first (why a faster builder loses frames), then rerun key on/off; (2) for the remaining 0.4 ms: coalesce watched words across
  wider gaps (a call costs ~2 us, a span page far less), or skip regions with no watched page; (3) then the rendering guards and
  the soak with the key on.
- 2026-12-14 14:18: new
- 2026-12-14 (main session): filed from 0047 at the user's request (item 5); next: fix (xc1de-feature, Opus), design first.
- 2026-12-14 14:18: status new -> triaged
- 2026-12-14 14:19: status triaged -> in-progress; branch  -> feature/write-watch-split
- 2026-12-15 03:37: status in-progress -> fix-ready
- 2026-12-15 (main session): merged into dev with both keys default off. Next: the user plays one session with ww_hot_cold=1, vamm_run_reserve=1 (and render_place=3 until 0055 merges); then flip the defaults with or after 0055.
- 2026-12-17 15:07: status fix-ready -> verifying
- 2026-12-21 16:27: status verifying -> resolved
- 2026-12-21 (main session): verified by the user on the installed build 3a56b98 (re-lifted 2026-12-18 22:09), sessions play-1797660752 (1.6 h) and play-1797705721 (4.3 h): no error lines, no crash or freeze, 115 fps median at 120; the user saw nothing wrong in the visual steps. `ww_hot_cold = 1` and `vamm_run_reserve = 1` for both sessions; `mirror_capture` poll 0.13-0.16 ms (was ~2 ms). Resolved; the defaults stay off and are flipped in the batch of 0113.
