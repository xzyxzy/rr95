# Windows x64 port checkpoint

The Windows x64 game links in Debug and Release. Release has finished all five courses at level 1 with installed Road Rash 30th Anniversary Edition data and shut down cleanly. City finished with the normal field, and the solo Sierra and Pacific Coast Highway runs exercised native 120 Hz physics. The x64 build remains experimental; x86 is still the default.

## Build and test x64

Install the pinned project-local x64 compiler, CMake, Ninja and SDL3 package under `.tools`. No system MinGW/MSYS2 installation or environment overrides are needed:

```bash
python scripts/setup_tools.py --arch x64
```

```bash
python scripts/build.py --arch x64 --config Debug --target rr95_portability_checks
```

```bash
python scripts/build.py --arch x64 --config Release --target rr95_portability_checks
```

Use `setup_tools.py --arch all` to install both compilers. The default remains x86; adding one architecture preserves the other's paths. The shared SDL3 archive contains separate x86 and x64 development packages. `.tools/paths.json` records x64 as `mingw64_root` and `sdl3_x64_dir`, separate from the original x86 entries.

An external x86_64 MinGW-w64 installation can still be selected with `RR95_MINGW64_ROOT`, and its matching SDL3 development package with `SDL3_DIR`. Each variable overrides the corresponding local x64 entry. CMake and Ninja can come from PATH when no local entries exist; an x64-only build does not require x86 setup.

The dedicated target builds the foundation executables and runs the CTest `portability` label. Its checks cover the public C/C++ contracts, fixed-point arithmetic and faults, Win32 import interception, native fork geometry, object pools, entity callbacks and snapshots, hazard animation tables, the DCL codec, native archive, MAF and course loading, track traversal, rendering primitives, settings, audio/video, input, the SDL backend, and architecture selection in the build driver.

Outputs are kept under `build/x64/debug` and `build/x64/release`. The original defaults remain `--arch x86` and `build/debug` or `build/release`.

To build the game itself, select `rr95` explicitly:

```bash
python scripts/build.py --arch x64 --config Release --target rr95
```

Run `build/x64/release/bin/rr95.exe` with your own game data. Use the `Debug` configuration for debugging, and `--keep-going` on a build to collect all compiler failures. Use `rr95_portability_checks` for the supported x64 test subset and `rr95_player_package_check` for the standalone player audit. The complete x64 test suite and its separate `runtime_package` audit are not yet ported.

A successful build or portability run does not certify racing, save/network formats, or runtime packaging. Layout assertions remain in place; audited x64 records use native size and offset checks.

## Verified checkpoint

The standalone CEL checkpoint was verified on **2026-12-03** using the project-local MinGW-w64 GCC 16.2.0 compilers, CMake, Ninja, and architecture-specific SDL3 packages. The previous toolchain's build directories were preserved under `build/previous-toolchain/`; the current builds do not depend on `C:\msys64`.

| Configuration | Result |
| --- | --- |
| Windows x86 Debug, complete build and CTest suite | 122/122 checks passed, including the isolated runtime-package audit |
| Windows x86 Release, complete build and CTest suite | 122/122 checks passed, including the isolated runtime-package audit |
| Windows x86 Debug and Release, portability target | 44/44 checks passed in each configuration |
| Windows x64 Debug and Release, portability target | 44/44 checks passed in each configuration; `cel_runtime` and `maf_runtime` each passed 25 consecutive runs in both |
| Windows x64 Debug, complete game target | Still fails; `--keep-going` reports the same 142 failed outputs as the CLGP checkpoint |

The new CEL decoder, archive-entry cache, and affected CEL loading and draw modules compile in the full x64 build. At that checkpoint, errors included legacy layout assertions for menus, HUD, serial/network, audio, and JPEG records; Win32 callback signatures; and a missing `VERSION.RC` include. The CEL and MAF fixtures verify synthetic assets, not compatibility with shipped art or a playable x64 build.

The resource compiler now uses the original include directories for `VERSION.RC` and the other imported resources. `rr95_portability_checks` builds `rr95_resources` as a prerequisite, independently of the full game.

Logs for this checkpoint are `.tools/cel-{arch}-{config}-portability.log`, `.tools/cel-x86-{config}-full.log`, `.tools/cel-x64-{config}-repeat.log`, and `.tools/cel-x64-debug-inventory.log` (lowercase configuration names). The previous CLGP checkpoint passed 121/121 complete x86 tests and 43/43 portability tests in each configuration.

## Frontend runtime checkpoint

- The x64 `MenuControl` and `MenuScreenState` records use naturally aligned handles, callbacks, and control-table pointers. Race results update named members instead of using the x86 byte offset, and quick chat keeps its cursor in native storage outside the fixed-width session roster. The imported x86 layouts are unchanged.
- The menu's related roster, phonebook, chat, dial-token, key-command, and serial runtime records now have native layout checks. The roster packet, phonebook payload, and saved player bytes retain their original widths. The save dialog uses the SDK's version 4 prefix for each architecture and the x64 hook returns `UINT_PTR`.
- `tests/menu_runtime.c` exercises the imported dialog routines, checks the race-result flags and navigation bytes, and edits and cancels a quick-chat row above 4 GiB on x64 without changing roster bytes. The runtime test and four focused menu tests are now in the portability suite. These fixtures do not start the game or verify the serial or network transports.

On 2026-12-05, both x86 configurations passed the full 122-test suite, including the runtime package audit, and both x64 configurations passed all 49 portability tests. The complete x64 Debug target still stopped before linking, with 45 failed compiler outputs instead of 141 before the frontend changes. No `MenuControl` or `MenuScreenState` diagnostics remain; audio and media records are the largest remaining group. The full build log is `build/review-x64/frontend-x64-20261205-152042.log`.

## Audio and media checkpoint

- Native `SoundEffect` and `SoundStreamTable` keep the 69 sound slots and the separate MIDI flag. The DirectSound callers pass the SDK descriptor size and format pointer. Native teardown clears the released slots and frees the stored wave format. The music worker, its actual BSS owner, and the music fixture share `music_stream_native.h` instead of assuming a 72-byte allocation.
- `src/compat/mids_native.c` bounds the fixed-width MIDS chunks and expands events that omit their stream ID. It publishes a complete array of native MIDI headers only on success. The start, completion, stop, and free paths keep callback and owner pointers intact and agree on the aligned header stride. The unsupported AWE32 driver still falls back to General MIDI.
- The native video views use the SDK MCI structures and pass parameter addresses as `DWORD_PTR`. The low-word notification token remains the shim's window convention. Related WinMM timer and mixer dialog signatures now match their native SDK types. Streaming HQ audio stores the full pointer in the SDK's fixed-width `MMIOINFO.adwInfo` private storage.
- `tests/midi_runtime.c` and `tests/video_runtime.c` drive the game's selected bodies through controlled WinMM calls. They verify pointer delivery, unchanged event bytes and notification tokens, and cleanup, including addresses above 4 GiB on x64. The existing sound, music, and MCI fixtures also run under the portability target. They do not verify real game assets or playback inside a complete race.

At the audio/media checkpoint, both x86 configurations passed the full 124-test suite, including packaging. Both x64 configurations passed 56 portability tests, and the fixed HQ music test passed 10 consecutive x64 Debug runs. The complete x64 Debug build still stopped before linking, but failed compiler outputs dropped from 45 to 13. The log is `build/review-x64/media-x64-final-20261205-173856.log`.

## First linked executable

- The remaining 13 compiler blockers are cleared. Screen scratch, HUD standings, bike collision shapes, tile hazards, race finish entries, and socket connect arguments have native layout checks. Roster dialog and timer callbacks match the SDK, which now loads Winsock 2 before `windows.h`. The haze math is unchanged.
- `src/compat/screen_images_native.c` owns the nine RGB555 frames independently of the race arena. It reuses the IJG RGB555 converter, validates image placement, and reloads a missing Postcard or Street base before drawing a detail. A failed decode is not published. `tests/screen_runtime.c` checks actual cache storage, pixel parity, fallback and teardown against guarded frames on both architectures.
- The synthetic collision body is now a full native `Entity` rather than the original 424-byte backing array. Bike and rider collision responses retain full addresses, and position copies include the whole tile pointer. `tests/race_records.c` links the real owners and exercises fixed obstacles, nonphysical tile hazards, and both race-finish tables.
- The first real startup caught an underallocated locale pointer table: each slot used four bytes. The native loader now allocates `sizeof(char *)` per slot and keeps the resource string bytes unchanged. The language fixture runs in the x64 portability suite. A later City race attempt exposed 0x50-byte CCB chunks in `GLOBAL.RSC`; the CEL loader now reads the short render prefix without treating the following palette as working fields. The same short-header fixture runs on x86 and x64.

On 2026-12-05, the x64 Debug and Release game targets linked, and both builds rendered the Game Mode menu with installed Road Rash 30th Anniversary Edition data and exited with status 0. The local captures and logs are under `build/review-x64/`. The City race test reached course selection and played the start video. After the shorter CCB fix, it loaded the global CEL table, then stopped with an access violation in [`FixupDataPointers`](../src/game/MAF.C#L101), called by `LoadRacerAnimations` on `GLOBAL.RSC`'s serialized RRAN data. No race frame ran.

| Verification | Debug | Release |
| --- | --- | --- |
| x86 full suite, including `runtime_package` | 126/126 | 126/126 |
| x64 portability suite | 61/61 | 61/61 |

The retail CCB regression was also checked separately on both x86 configurations. The imported `src/game` snapshot is unchanged.

## Native animation and City race

- The x64 RRAN decoder resolves the shipped frame, anchor, collision box, palette and image references within their archive entry or family. It preserves the original 32-bit sheet references and shares images within traffic animation triplets. A separate CANS index gives frame selection bounded group, ID and flag-list access without widening any file fields.
- The global racer/cop and shadow sets and per-course traffic use typed animation pairs owned by their prepared archives. Traffic can still reuse the previous CANS. The native MAF binder uses the same readers; hazard actors invalidate cached animation when a bank generation changes, and the tile collision data is copied before that bank can be replaced.
- The retail course files use inner `RNOD`/`RSGS` tags and eight-byte start/end nodes. Native binding now accepts that layout and resolves links only to indexed record starts. Small MIPs may start their pixels inside unused words in the last level record, but not overwrite an offset.
- Racer stats and AI specs now use typed native arrays. Save attitude columns retain their original three DWORDs per rider. Bike movement copies the node pointer and position as named fields, and the pacing and throttle code use native branch and gear fields instead of x86 byte offsets.
- `tests/animation_runtime.c` compares the x86 animation paths with x64 binding and checks read-only high-address frames, image sharing, CANS reuse, malformed references, bank replacement and copied metadata. The course and race-record fixtures include compact terminals and a track cursor above 4 GiB.
- The native MAF reader bound all **269** families in the installed 30th Anniversary Edition `FAMILIES.RSC`, including the shorter CLGP templates and the compact MIPs previously rejected by the decoder. This is a decode check, not a visual comparison of every family.

The earlier City Debug run with 14 opponents reached simulation tick 20,742 and exited cleanly on a timed close, without crossing the finish line. After the gear-field fix, the x64 Release smoke run crossed City's finish line at tick 16,100, produced the win result, and exited with status 0. The finishing run used the 60 Hz physics preset, accelerated the test clock, and ran with zero opponents and cops disabled. Its log, settings and captures are in `build/native120/1796481421320576800-60-keys-city-right/`.

| Verification | Debug | Release |
| --- | --- | --- |
| x86 full suite, including `runtime_package` | 127/127 | 127/127 |
| x64 portability suite | 62/62 | 62/62 |

The full game links on both architectures. The imported `src/game` snapshot remains unchanged.

The smoke runner accepts `--arch x64` and uses isolated settings. For example:

```bash
python scripts/smoke_native_120hz.py --arch x64 --config Release --preset 60 --duration 40 --data-dir "path/to/Road Rash"
```

## Installed-data race matrix

The Windows x64 Release build crossed the finish line and shut down cleanly in each of these level 1 runs with installed Road Rash 30th Anniversary Edition data. These were accelerated smoke runs, not normal-speed playthroughs.

| Course | Physics / presentation cap | Field | Finish | Log folder under `build/native120/` |
| --- | --- | --- | --- | --- |
| City | 60 Hz / 60 FPS | 14 opponents, normal cops | 11th | `1796482029281211100-60-pad-city-right` |
| Sierra Nevada, right route | 60 Hz / 60 FPS | Solo, no cops | 1st | `1796482163853846700-60-keys-sierra-right` |
| Sierra Nevada, left route | 120 Hz / 60 FPS | Solo, no cops | 1st | `1796482251382901300-60-keys-sierra-left` |
| The Peninsula | 60 Hz / 60 FPS | Solo, no cops | 1st | `1796482320637841600-60-pad-peninsula-right` |
| Napa Valley | 60 Hz / 60 FPS | Solo, no cops | 1st | `1796482442398808600-60-keys-napa-right` |
| Pacific Coast Highway | 120 Hz / 60 FPS | Solo, no cops | 1st | `1796482582405118200-60-pad-pacific-right` |

A separate normal-clock City run with the full field and a 120 FPS cap averaged **120.0 simulation steps/s** and **117.5 presented frames/s** on the test machine, with zero overdue steps in the samples. It stopped on the timer, not at the finish. Its report is in `build/native120/1796483028794369200-120-pad-city-right/`.

- The WinMM shim now recognizes both encodings of the MIDI mapper: the 32-bit `MIDI_MAPPER` device ID and the pointer-sized `(HMIDIOUT)-1` used by the game. The background-audio regression checks volume updates and rejects a different handle with the same low 32 bits. Napa and Pacific reached the finish with PC MIDI volume applied and without the startup `MIDI Error` warning.
- The native timing fixture now uses typed animation records and the native hazard generation check. It covers timing independently of presentation, busy-bank invalidation, copied collision boxes and frame metadata, and preservation of the finish flag animation across a bank change. The archive and bank worker are controlled dependencies in this fixture; their actual readers have separate tests.

The full x64 game links in both configurations. The native timing and background-audio tests are both included in portability.

| Verification | Debug | Release |
| --- | --- | --- |
| x86 full suite, including `runtime_package` | 127/127 | 127/127 |
| x64 portability suite | 64/64 | 64/64 |

The smoke runner confirms the actual course from the race log and fails if `--require-finish` sees no finish. To test City with the normal field, omit `--opponents` and `--no-cops`:

```bash
python scripts/smoke_native_120hz.py --arch x64 --config Release --preset 60 --pad --race-speed 8 --duration 55 --require-finish --data-dir "path/to/Road Rash"
```

## Big Game save and reload

The x64 Release build won City in a new Big Game career, continued through the standings, and saved from the Restroom. The 160-byte `.RRS` retained Axle, level 1, the City qualification and the $1,200 balance after the prize. The original save and log are in `build/review-x64/career-x64-progress-7lo453w_/`. A fresh x64 process loaded the save, wrote a byte-identical copy with Save As, and then started the next Big Game race on Sierra Nevada. Both races were solo smoke runs on an accelerated clock; Sierra ended on the timer, not at the finish line.

| Writer → reader | Verified result | Local log folder under `build/review-x64/` |
| --- | --- | --- |
| x64 → x64 | City progress preserved, byte-identical re-save, Sierra race started | `career-x64-reload-lwowi5s7` |
| x64 → x86 | City progress preserved and byte-identical re-save | `career-x86-reload-u1_y0vfn` |
| x86 → x64 | Independently created level 1 career preserved and byte-identical re-save | `career-x64-reload-gwo_ci_d` |

All runs used installed 30th Anniversary Edition assets and isolated settings and save folders. To repeat the round trip, save a career through the Restroom, copy the `.RRS` into the `saves` directory beside a fresh `--settings` file, restart with those settings, then use Load Game and Save As before entering another race. Compare the re-save to the input before playing further. This checks interchange between the rr95 builds, not the original retail executable or optional livery sidecars.

The live loader now rejects a short `ReadFile` before validating the shared buffer: previously the missing bytes could remain from a prior valid image and pass the checksum. [The save runtime fixture](../tests/save_runtime.c) drives the actual save/load functions and spec owners to check the player record, the selected column's 30 attitude words, rejection without changing the live career, and compatibility with a valid image followed by trailing bytes. Valid save bytes are unchanged. Both this fixture and the save panel's file/format tests run in the x64 portability suite.

| Verification | Debug | Release |
| --- | --- | --- |
| x86 full suite, including `runtime_package` | 128/128 | 128/128 |
| x64 portability suite | 66/66 | 66/66 |

Both x64 game configurations link. The imported `src/game` snapshot remains unchanged.

## Local x64 player package

The [release packager](../scripts/package_release.py) builds `win64` ZIPs from `build/x64/release` with `--arch x64`. It reads version and license paths from the selected CMake cache, rejects a build configured for the wrong architecture or configuration, and checks the machine type and imports of the executable and SDL3 DLL. The default is still the x86 Release build and `win32` filenames. A Lite ZIP needs no optional data pack; passing one produces both ZIPs as before. See [the local package commands](BUILDING.md#package-a-local-windows-x64-build).

`rr95_player_package_check` validates the two player binaries and runs `rr95.exe --help` from a fresh directory with only Windows system directories on `PATH`. It passes on x86 Release and x64 Debug and Release. In a separate check, the packager rejected a real x86 SDL3 DLL staged beside the x64 executable before writing a ZIP. This target does not require the full set of test executables audited by `runtime_package`.

The extracted win64 Lite ZIP booted to the main menu and finished City using installed 30th Anniversary Edition data, isolated settings and a Windows-only `PATH`. The keyboard attempt ended in a wreck and exited cleanly; the analog run crossed the finish line at tick 16,330 and shut down with status 0. These were solo 60 Hz smoke runs with cops disabled and an accelerated clock. The ZIP and game logs are in `build/review-x64/player-package-yvg3a0ri/`. The Full ZIP was verified with synthetic optional content, not the official Full data pack. No release was published and the x86 release workflow is unchanged.

All ten packager tests passed. The full x86 suites passed 128/128 in both configurations, and the x64 portability suites passed 66/66, including `save_runtime`.

## Race engine audio

Both PC and PS1 engines were silent on x64 because positional audio still read lane flags and the segment pointer at x86 road-tile offsets. The native `RACESOUND.C` view and the PS1 generator now use the named `RoadTile` fields for branch gaps and tunnel selection. The PS1 engine fixture calls the game's shared positional functions to check the same-road and opposite-branch volume and pan, interpolated gap, and tunnel flag.

The rebuilt win64 Lite ZIP produced sustained PC and PS1 engine audio while riding on City with installed Anniversary Edition assets at both 60 and native 120 Hz. Before the fix the x64 driving captures measured zero PCM; afterward the median in-motion RMS was 0.0364 for PC and 0.0315 for PS1, matching the x86 reference captures. PS1 used the installed optional bank. All four runs shut down cleanly. Local captures and the ZIP are under `build/review-x64/engine-package-5m_3_ava/`, with the longer PC 120 Hz run in `build/review-x64/engine-package-_8obtet2/`.

The full x86 suites passed 128/128 and x64 portability passed 67/67 in both configurations.

## Implemented

- Separate CMake architecture selection and an x86_64 MinGW toolchain.
- A pinned project-local x64 compiler alongside the x86 toolchain. `setup_tools.py --arch x64` and `--arch all` preserve existing architecture paths; SHA-256 verification and installation markers apply to both compilers. Extraction supports 7-Zip or `bsdtar`.
- An x64 build-driver path that defaults to the local x64 entries, retains explicit compiler/SDL environment overrides, and can use installed CMake/Ninja without downloading the x86 compiler. Setup and build-driver regressions cover architecture isolation, overrides, preserved paths and checksum failures.
- Correct import-slot names: `__imp__Name@N` on x86 and `__imp_Name` on x64. A runtime test verifies interception and preservation of upper pointer bits.
- The existing 32-bit IDIV implementation also compiles on x64. It still performs 32-bit division, including the original exception behavior; this is not an ARM implementation.
- A standalone arithmetic oracle test shared by x86 and x64, including boundary values, 100,000 deterministic input pairs, and division-by-zero/quotient-overflow cases. The original x86 compiler-behavior suite uses the same instruction templates.
- Public API contract checks use the configured target pointer width while retaining fixed-width payload checks.
- `src/compat/fork_profiles.c` implements native pointer traversal for `ReconcileForkProfiles`. It preserves 32-bit wraparound, low-word multiplication, signed division and the forward-overlapping profile copies. The x64 game selects this implementation; x86 keeps its retained assembly and offset checker.
- `tests/fork_profiles.c` compares the native implementation byte for byte against the retained i686 assembly for 100,000 cases in Debug and Release. The cases include all signed-byte depths, split/merge events, arithmetic boundaries, external tiles, aliased tiles and interpolation success/failure. On x64 the fixture is allocated above 4 GiB, and the output must match the checksum verified on x86: `5a95a70245613a50`. Interpolation is a controlled test dependency; the existing x86 compiler-behavior suite continues to cover the game implementation.
- `src/compat/windows_sdk_layouts.h` validates native DirectDraw SDK structures and COM slots before the imported game headers are read in x64 game/shim compilation. The affected game call sites use SDK field access, `sizeof` and COM macros. The imported x86 header stays unchanged, and the DirectDraw shim runtime tests exercise the native ABI.
- The Media Foundation target explicitly selects the Windows 8 declarations required by its existing `CoIncrementMTAUsage`/`CoDecrementMTAUsage` calls. This fixes the x86 build with toolchains whose default Windows API level is older.
- Executables link compiler support statically, including the thread runtime used by POSIX-threaded MinGW. The complete x86 package audit now passes without compiler runtime DLLs.
- `scripts/prepare_native_sources.py` generates checked x64 source/header views, redirects local includes, preserves imported bytes, and rejects layout drift before changing output. Native source changes stay in `src/compat/x64_layouts.json`; the imported tree is unchanged.
- Native object-list headers and object-pool allocation sizes are validated with high-address list, stable-sort, recycling and allocation-failure tests. Pointer-bearing animation records and traffic-frame padding have individual x64 adaptations; this does not certify all animation loaders.
- `src/compat/codec_workspace.h` accounts for the three native pointers in each DCL codec workspace. The x64 Huffman reader indexes its input without truncating the base address. `tests/codec.c` checks 270 mode/dictionary/pattern/size combinations against the x86 packed-byte digest `d62afae994fbb3cd`, plus CRC, callbacks, guards, errors and unchanged 16-byte asset headers.
- `src/compat/archive_native.c` replaces `RSRC.C` only in the x64 game. It decodes the fixed 16-byte directory headers and 32-byte disk entries into separately allocated native objects, keeps offsets as fixed-width values, validates ranges and ordering, and discards serialized cache/link values. File, mapped and whole-file backing modes share the decoder. Prepared archives reference their owned image through native pointers.
- `src/compat/pool_native.c` replaces `POOL.C` only in the x64 game. Arena allocations align to `max_align_t`, check rounding and available space before advancing the cursor, and preserve the original exclusive limit. Heap allocations remain zero-filled. Rewind marks are validated, page touching stays inside initialized bytes, and teardown clears every arena mark even if the allocation-mode flag changed. Arena pointers never reach CRT free/realloc. Native pooled allocations use the pool fallback directly; the Win95 VxD interface is unavailable on Windows x64. `tests/pool.c` checks guarded high-address arenas, tiny/misaligned/overflowing requests, marks, repeated lifecycle, padding and handle leaks on both architectures and configurations.
- `tests/course_assets.c` compiles the imported `COURSE.C`, `COURSETABLES.C` and their intersection-shape global owner. Checked x64 adaptations give `AssetTableEntry` its 32-byte native layout and the intersection shape record five native pointer slots. The test verifies every shipped CEL destination, high-address pointer publication, palette/animation branches, roadside flags, reloads and course publication. Image parsing and archive access are controlled dependencies; this test does not validate serialized course nodes. Native cleanup now follows the destination sentinel so a missing first optional course entry cannot leave later cache pointers behind. The x86 test explicitly retains its reference cleanup behavior.
- Native entity templates now use `EntityTemplate` and `RR95TrafficTuning` from `src/compat/entity_template_native.h`. Racer, cop, traffic, light, tile-placement and hazard owners and their declarations agree on callback pointer widths. Traffic tuning copies assign their six named fields instead of using the x86 DWORD index; all tuning scalars retain 32-bit widths. Native light, tile and traffic pool allocations use the corresponding record extent.
- The native `RECORDS.H` view gives embedded animation channels four native pointers and the padding required by `AnimChannel`. Position and animation copies use their actual native spans. Hazard animation arrays retain all 29 `AnimFrame` records. `tests/entity_runtime.c` compiles the imported scheduler, object-pool code, hazard initializer, heading update and traffic collision handler. Guarded allocations above 4 GiB check callbacks, creation/exhaustion, sorting, small base-only entities, snapshots, all 128 combinations of unavailable hazard animation tables and 1,024 traffic collision combinations. Asset lookup, frame-table resolution, animation stepping, timing hooks and audio are controlled dependencies; this does not validate serialized MAF images or complete racing.
- The native heading and traffic collision handlers retain entity addresses in typed pointer variables. Their original DWORD temporaries truncated addresses even though compilation succeeded. Both handlers run against the unchanged x86 bodies and the checked x64 views in the same regression.
- Native source preparation supports checked macro-body edits and per-owner compatibility-header injection, including selected-function test views. Four additional generator tests verify masking of comments/literals, header redirection, invalid headers and test-view drift before any output changes.
- The full x86 Release build exposed an existing course-map fixture indexing a variable-length path through the imported two-byte trailing member. `tests/course_map.c` now initializes that payload through its full backing byte buffer at `offsetof(struct PathChunk, abTile)`, preserving the disk layout and test data while allowing GCC's optimized bounds checks to pass.
- Native archive caches, preload, lookups, slot growth, family headers and teardown use typed pointers. Bounded callbacks run the retained DCL decoder with output-length and CRC checks and return errors for malformed blocks. `tests/archive.c` uses synthetic archives, guarded allocations above 4 GiB, all three backing modes, stored/compressed payloads, allocation failures and handle-count checks. Real game archives still need validation; this loader currently rejects files and entries larger than `INT_MAX` because its public offset/size interfaces remain signed 32-bit.
- `src/compat/maf_tree_native.c` decodes MAF's little-endian count/offset arrays into separately owned native pointer sidecars. Child offsets are relative to their containing count table, matching the original relocation routine; addition overflow is rejected. The decoder bounds-checks arrays and chunk offsets, rejects cycles and over-deep trees, reuses shared arrays, and leaves source bytes unchanged. Bounds-checked helpers cover entry, leaf, group-leaf and group-leaf-item traversal. `tests/maf_tree.c` covers malformed and shared arrays, overflow, resolver failures, byte preservation and addresses above 4 GiB.
- `src/compat/maf_family_native.c` binds family sidecars over unchanged images for both ordinary x64 banks and the optional draw-distance preload. Generic arrays, OFST and PLUT lookups no longer interpret serialized DWORDs as pointers. CLGP, standalone CCB, RRAN and CANS lookups return owned native records, including through OFST aliases. The native binder still rejects OFSS. A failed preload falls back to the normal view; this does not make unsupported art available in normal banks.
- `src/compat/pglc_native.c` decodes grid and mip tables, the embedded CCB template, and palette/preamble references. It reuses shared offsets within each family. `texture_image_native.c` decodes the 32-bit MIP frame records into native level pointers without changing serialized bytes. The renderer uses separate palette, frame-index, and resource-owner fields; pool copies and queue termination no longer depend on x86 overlays. The biker sheet uses the same bounded MIP decoder.
- `src/compat/cel_native.c` shares the CLGP render-template reader and decodes standalone CCB/PLUT with PDAT, RPDT or RRPD terminators, and AACL with inline offsets. Native templates and writable, counted palettes are separate from the serialized bytes. Archive-scoped lookups bind global and course assets to their own prepared entry extents. Teardown clears the published slots before freeing the sidecars and their backing archives. The traffic-light renderer checks the palette count before clearing entry 29, and roadside flags modify only the native frame metadata.
- `tests/cel_runtime.c` loads synthetic global and course archives through the game entry points, compares the retained x86 parser and render binding, and covers read-only high-address data, malformed entries, short palettes, allocation failure, and archive shadowing and teardown. `tests/maf_runtime.c` verifies standalone CCB lookup and aliasing, failed bank replacement, and retry.
- Native `RenderGameScreen` holds ready MAF banks through world projection and the render-pool flush without waiting for a busy bank. Tile buckets refresh their cached art when the render-visible bank generation changes, even at the same tile number. `tests/pglc_runtime.c` compares retained x86 and native x64 selection, roadside rebinds, queued rectangles, and rasterizer mip source pointers. The fixture uses read-only guarded x64 images above 4 GiB and checks malformed input and partial allocation cleanup. The MAF fixture additionally loads synthetic CLGP families through real stored and compressed archive blocks and tests render borrowing while a worker read is paused.
- `src/compat/maf_runtime_native.c` owns the x64 root image, fixed-capacity bank buffers and loader thread. Archive-scoped FAM reads validate the encoded header and destination capacity and return the actual decoded extent. The course loader sizes banks for both forward and reverse triggers using the same family ID and size query. Bank replacement drops the old sidecar before writing and publishes only a successful read and bind. Atomic locks serialize requests and lookups, and shutdown joins the worker before releasing the buffers or archive. Lookup results remain borrowed until bank replacement or teardown; they are not pinned.
- `tests/maf_runtime.c` exercises the generated `MAF.C` entry points with synthetic stored and compressed families in all three archive modes. It compares all lookup depths with the retained x86 path, checks guarded x64 images above 4 GiB, and covers invalid or oversized families, queue saturation, failed startup, a paused read during shutdown, and root retention across races. This verifies the integrated stream lifecycle, not shipped art or the unported chunk fixups.
- `src/compat/course_tree_native.c` decodes bounded NOD/SGS images into native node and segment sidecars without mutating either serialized image. It validates header/tag/record extents, aligned node offsets, segment indices, all borrowed SGS chunk offsets and RPTH payload lengths; shared fork nodes and bidirectional graph edges resolve to the same native nodes. Runtime flags and snapshots start clear, segment IDs are assigned natively, and path lengths come from validated RPTH headers. `tests/course_tree.c` covers the decoder contract above 4 GiB, including all segment chunk slots, malformed inputs, bad links/indices and allocation failures.
- `src/compat/course_runtime_native.c` now backs `FinalizeCourseTree` in the generated x64 course loader. It bounds the input by cached entries in the active archive, converts the sidecars to owned `TileNode` and `CourseSegment` records, and calls the retained stream normalization and fork-lane helpers on a writable SGS copy. Binding uses an explicit stack; no serialized offsets are treated as live pointers. x64 nodes have separate rejoin-edge and snapshot slots, and segment cloning uses named native pointer fields. The loader publishes only a successful bind and clears owned records and stream sizes before releasing the course archive. The shipping x86 loader is unchanged.
- `tests/course_runtime.c` exercises x64 load/free through the generated game views and tests the bridge with retained x86 normalization helpers. Coverage includes shared links, high addresses, read-only archive bytes, malformed streams, allocation failures, rejoin/snapshot slot independence, reloads, and a 65,536-node loader traversal. Archive and MAF calls are controlled dependencies; shipped course assets have not been validated. The selected-function generator preserves CRLF when applying checked multiline edits, with a regression in `tests/test_prepare_native_sources.py`.
- The generated x64 `TILESTATE.C` copies full native strip channels when branches collapse or restore a fork snapshot. Node/position pairs move through named fields, and `src/compat/track_runtime_native.c` checks the strip, snapshot and ring layouts. Native cursors skip empty optional streams, bound endpoint path and sprite samples, and stop hazard traversal at the record count. Startup checks the 81-tile grade-copy spans and unwinds a partial setup on allocation failure. Shutdown releases simulation-owned snapshots and clears borrowed strip and rejoin state using the live course's node span before the archive is released.
- `tests/track_runtime.c` runs the retained strip and ring builders with the x86 assembly and x64 native fork-profile implementations. It covers forward/reverse movement, fractional positions, both branches of each snapshot restore, collapse, ring/rejoin links, guarded streams, all eight startup allocation failures, repeated teardown, and fresh setup. The x64 fixture uses graph and pool addresses above 4 GiB. It supplies synthetic bound nodes and controls the MAF, network, and actor dependencies; it does not validate streaming real assets or running a complete race.

## Remaining work

1. **Expand installed-data coverage.** Level 1 finishes are verified on all five courses, but only City has finished with the normal field. Check later levels, more fork routes, and additional timing and graphics settings. The synthetic 65,536-node test covers loader binding, not the renderer's recursive startup walks.
2. **Check other game-data editions.** The installed 30th Anniversary Edition family archive binds without OFSS. If another edition uses that format, add a bounded reader for its actual consumers before enabling it.
3. **Finish the pointer and format audit.** Exercise later-level saves and optional livery sidecars, and verify network callbacks, packet state, serial transport and additional audio modes in the complete game. Keep byte layouts of saves, network messages and assets unchanged.
4. **Port the rest of the x64 tests.** The x86-specific TEXSPAN/ABI tests still need a native-width strategy. The standalone player package passes its own audit; `runtime_package` still covers the complete test distribution and is only verified on x86.
