# Phase 33A targeted performance optimization

The Gallery → BattleArena switch’s longest Editor update fell from **784.39 to 13.13 ms** in the matched Release runs. The longest whole frame through the first visible Arena frame and the following half-second fell from **785.9 to 45.2 ms**. The first visible Arena took **1.352 s**, up from **0.871 s**. The manual 165 limit delivered **165.01 FPS**, up from **141.11**. Empty Sandbox saved **768 MiB of logical directional and point shadow storage**. [Paired measurements](../../../logs/pre_editor/phase-33/performance-optimization/comparison.json)

## Delivery and recovery

**Integrated Release x64 Editor** · `C:/dev/GEngine-pre-editor/bin/Release/PerformanceOpt-x64/application/GEngineEditor.exe`

**SHA-256** · `5ccf11a3b81c5b94c17bde9141162b95c2643e45c7bbd5c41f25103074d36e14`. The shipping link used the four archives produced by the fresh graph. The candidate transfers its existing authoring worker into the live Content Browser, so the same queue serves loading and thumbnails for the life of a document. In the initial installation three Warehouse texture paths reached 260–262 characters. The shorter final folder keeps all 1,861 files readable through ordinary Windows paths. [Launch Editor](../../../bin/Release/PerformanceOpt-x64/application/GEngineEditor.exe) · [Owner package manifest and linked archive identities](../../../logs/pre_editor/phase-33/performance-optimization/owner-delivery.json)

The functional reference is the Owner-accepted FinalAssetImport Release x64 Editor, SHA-256 `b908d57a9fba2ce89a9a8eb5000e45335861eefd352e660f1eb0b043c6ffeb44`. The matched control includes the completed warning corrections and a buffered timing observer. The final timings use the same observer, workload, preferences, installed resources, process isolation and Windows clock. The distributed executable uses the ordinary production build. [Accepted delivery](PHASE_33A_FINAL_ASSET_IMPORT_REVIEW.md) · [Control build](../../../logs/pre_editor/phase-33/performance-optimization/baseline-build-02.json) · [Observer](../../../logs/pre_editor/phase-33/performance-optimization/observe.py)

Before runtime changes, a local recovery archive captured 508 files over the Phase 32 parent `212a37f452fb254134c426b31fbd39952cf80217`. Every extracted entry was compared by SHA-256 with the live pre-change bytes. For recovery, extract the archive into a separate checkout of that parent and consult the manifest’s deletion list, which is empty. The original worktree, index and historical delivery remain available. The archive SHA-256 is `b8180ddf57ca287c07d2ca345e964b1d7532d95472956943b79841214b3c66f6`. [Recovery manifest](../../../logs/pre_editor/phase-33/performance-optimization/baseline-recovery.json) · [Local recovery archive](../../../logs/pre_editor/phase-33/performance-optimization/baseline-recovery.zip)

## Scene opening

| Workload and metric | Control | Final |
| --- | ---: | ---: |
| Gallery → Arena, request stages through publication | 823 ms | 1,306 ms |
| Gallery → Arena, first visible scene | 871 ms | 1,352 ms |
| Gallery → Arena, longest update | 784.39 ms | 13.13 ms |
| Gallery → Arena, longest frame through first scene + 0.5 s | 785.9 ms | 45.2 ms |
| Fresh Gallery process, launch through first scene at manual 165 | 3.682 s | 4.055 s |
| Fresh Gallery, longest opening update at manual 165 | 1,686.84 ms | 155.97 ms |
| Fresh Gallery, longest opening update uncapped | 1,595.4 ms | 147.0 ms |
| Empty Sandbox, longest opening update with VSync | 163.2 ms | 137.6 ms |

The historic 798.15 ms switch stall reproduced. Four model opens occupied 382.5 ms of the control switch. Material resolution occupied 346.5 ms, including work nested inside model instantiation. Scene validation and physics initialization took under 1 ms each. In the first candidate, reading the installed library took 40.55 ms of the remaining interruption. In the final switch, the worker spent 417.9 ms opening models and 36.3 ms reading the installed catalogue. The graphics owner spent 155.3 ms across all document updates, with a 12.62 ms maximum. Final viewport admission took 13.13 ms. The timing scopes overlap. [Control trace](../../../logs/pre_editor/phase-33/performance-optimization/before-gallery/optimization-timing.csv) · [Catalogue attribution](../../../logs/pre_editor/phase-33/performance-optimization/recovery-02/optimization-timing.csv) · [Final trace](../../../logs/pre_editor/phase-33/performance-optimization/handoff-gallery/optimization-timing.csv)

The unpublished document owns the new scene, resources and worker. Model reads, exact source-image checks, decoding and catalogue validation run on the existing authoring queue. Model images retain their original byte-equality check before reuse. The graphics owner admits up to one new image or mesh per update. Large RGBA images use the existing staged uploader in row-aligned chunks of at most 4 MiB for supported dimensions. Cheap steps share a 2 ms scheduling budget. Individual driver calls, physics initialization and final viewport preflight can exceed it. The previous session remains available until sky, sample, shadow and selection admission succeeds. [Opening coordinator](../../../GEngineEditor/src/SceneOpening.inl) · [Image preparation](../../../GEngine/src/Project/ProjectMaterialTexture.cpp#L312) · [Model identity and sharing](../../../GEngine/src/Project/ProjectModelInstance.cpp#L72) · [Document admission](../../../GEngine/src/Project/SceneDocumentResources.cpp#L449) · [Session publication](../../../GEngineEditor/src/ProjectEditorHost.cpp)

The recovery run cancelled a switch with Escape, removed a required GLB from the temporary project, observed the typed missing-dependency error, restored the file and successfully reopened Arena. The retry’s longest update was 21.54 ms. Gallery published 10 entities, 47 texture bindings and four models. Arena published 9, 37 and four. The settled Gallery, material preview, Arena and three-light scene each matched all **652,700** pixels in their central viewport crop. These checks cover the observed camera and workspace settings. [Recovery log](../../../logs/pre_editor/phase-33/performance-optimization/handoff-recovery/stdout.log) · [Gallery and preview pixel comparisons](../../../logs/pre_editor/phase-33/performance-optimization/pixels-handoff-gallery.json) · [Light comparison](../../../logs/pre_editor/phase-33/performance-optimization/pixels-handoff-lights.json)

## Frame pacing

Each row covers seven settled seconds. FPS uses elapsed time between engine frame starts. Percentiles, maxima and threshold counts use consecutive intervals in milliseconds.

| Scene / mode | Build | Frames | FPS | P50 | P95 | P99 | Max | >16.67 / >33.33 ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Gallery, manual 165 | Control | 986 | 141.11 | 7.00 | 8.00 | 8.00 | 8.02 | 0 / 0 |
| Gallery, manual 165 | Final | 1,155 | 165.01 | 6.00 | 7.00 | 7.02 | 9.47 | 0 / 0 |
| Gallery, uncapped | Control | 1,793 | 256.28 | 3.48 | 6.85 | 7.25 | 7.76 | 0 / 0 |
| Gallery, uncapped | Final | 1,679 | 240.08 | 4.43 | 6.75 | 7.28 | 7.85 | 0 / 0 |
| Empty, VSync | Control | 419 | 60.00 | 16.64 | 18.00 | 18.40 | 18.60 | 197 / 0 |
| Empty, VSync | Final | 419 | 60.00 | 16.67 | 17.89 | 18.31 | 18.75 | 210 / 0 |
| Three shadow types, uncapped | Control | 2,133 | 304.89 | 3.04 | 5.22 | 5.92 | 8.14 | 0 / 0 |
| Three shadow types, uncapped | Final | 2,069 | 295.70 | 3.06 | 5.52 | 6.09 | 14.76 | 0 / 0 |

The old limiter anchored every deadline to the previous actual wake. Overshoot accumulated. The new limiter carries an absolute steady-clock deadline, rebases after a missed period or mode change, and blocks on a per-loop Windows high-resolution waitable timer. The portable sleep fallback retains the same deadline. VSync owns pacing when the actual swap interval is nonzero. At 165 the requested period was 6.0606 ms. Median/P95 wake lateness fell from **0.940/1.939** to **0.496/1.011 ms**. Median timer wait fell from 5.164 to 4.173 ms. Median paced swap elapsed time rose from 0.022 to 0.440 ms. Uncapped swap P95 was 6.04/5.85 ms. These are wait-inclusive durations. [Pacer](../../../GEngine/src/Core/BaseApp.cpp#L42) · [Control deadline and wake records](../../../logs/pre_editor/phase-33/performance-optimization/before-gallery/optimization-timing.csv) · [Final distributions](../../../logs/pre_editor/phase-33/performance-optimization/comparison.json)

Windows reported a 2560×1440 primary display and a 3840×2160 external display, both configured at 60 Hz. Gallery used a 2560×1360 client, a 1580×802 viewport dock, High quality and 16× scene MSAA. The earlier audit measured the underlying Gallery scene buffer at 1544×674 and the internal panel at 165 Hz. The current 165 FPS result measures application cadence. GPU board samples during the complete paced Gallery runs ranged from 210–1785 MHz in both runs and from 16.19–67.22 W / 17.38–72.64 W. Settled process CPU time rose from 0.27 to 0.34 core equivalents as the delivered rate rose. The telemetry includes changing GPU power states. Limiter-only board power and physical scanout were unavailable. [Display and preferences](../../../logs/pre_editor/phase-33/performance-optimization/handoff-gallery/session.json) · [Viewport dock](../../../logs/pre_editor/phase-33/performance-optimization/handoff-gallery/layout.ini) · [Baseline hardware and scene buffer](PHASE_33A_PERFORMANCE_BASELINE.md) · [Control GPU telemetry](../../../logs/pre_editor/phase-33/performance-optimization/before-gallery/gpu.csv) · [Candidate GPU telemetry](../../../logs/pre_editor/phase-33/performance-optimization/handoff-gallery/gpu.csv)

The uninstrumented executable at the final Owner path delivered **164.97 FPS** in Gallery. All 1,154 settled export intervals were observed. Their P50/P95/P99/max were 5.99/7.35/8.03/8.11 ms. Gallery first appeared 3.890 s after launch. The same executable at the initial installation delivered 164.99 FPS. On the external display, the accepted and optimized executables both used a 3840×2080 client at VSync 60. Each produced 419 consecutive observed intervals. Rates were 59.99 and 60.00 FPS, with P99/max of 18.07/21.98 and 18.08/18.93 ms respectively. Neither run exceeded 33.33 ms. These times use QPC observation of native profiler output after presentation. An initial external run settled at 1258×810 during the monitor transition and is retained separately. [Shipping and external measurements](../../../logs/pre_editor/phase-33/performance-optimization/shipping-frames.json) · [Verified external placement](../../../logs/pre_editor/phase-33/performance-optimization/shipped-external-matched/external-window.json) · [Owner-path viewport comparison](../../../logs/pre_editor/phase-33/performance-optimization/pixels-owner-gallery.json)

## Shadow storage and first use

| High 4096 workload | Previously allocated | Final directional / point | Logical saving |
| --- | ---: | ---: | ---: |
| Empty Sandbox | 768 MiB | 0 / 0 MiB | 768 MiB |
| Gallery or Arena | 768 MiB | 384 / 0 MiB | 384 MiB |
| Directional, Point and Spot fixture | 768 MiB | 384 / 384 MiB | 0 MiB |

Each directional array and point cubemap has six 32-bit depth images. A fresh Empty session retains lightweight owners. The allocator preserves the pair’s quality/budget policy and allocates each needed image on the graphics owner. Resident storage can be reused until view release. An admitted resolution change replaces applicable storage transactionally. The spot target follows its existing independent lifetime. Empty settled process-private memory fell from 1,800 to 1,025 MiB. Driver residency and per-texture physical VRAM remain unavailable. [Allocation and readback](../../../GEngine/src/Renderer/ShadowQuality.cpp#L81) · [First-use transaction](../../../GEngine/src/Core/BaseApp.cpp#L232) · [Allocation witnesses](../../../logs/pre_editor/phase-33/performance-optimization/handoff-empty/stdout.log)

In the three-light fixture, first directional and point allocations took 23.43 and 33.06 ms on the owner. Gallery’s first directional allocation took 30.39 ms. The first dirty three-light passes recorded CPU/GPU elapsed times of **18.91/0.21 ms** directional, **27.21/0.78 ms** point and **4.19/0.04 ms** spot. The controls were **19.71/0.21**, **26.78/0.78** and **4.20/0.03 ms**. Each first pass issued five draws in both runs. Resource creation and pass submission have separate timing scopes. [Allocation trace](../../../logs/pre_editor/phase-33/performance-optimization/handoff-lights/optimization-timing.csv) · [Final pass timestamps](../../../logs/pre_editor/phase-33/performance-optimization/handoff-lights/passes-1.csv) · [Control pass timestamps](../../../logs/pre_editor/phase-33/performance-optimization/before-lights/passes-1.csv)

## Physics benchmark

The maintained executable now registers owned shapes with `PhysicsWorld::CreateBody`, checks the actual backend, verifies registered body count and completed steps, and reads the returned public handles. Overlapping-box samples additionally require provider contact evidence. The Jolt step timer stops inside Jolt. External step time includes the production wrapper and excludes construction and inspection. Native-specific regression and resistance modes select Native. Ordinary paired boxes default to Jolt. [Maintained fixture](../../../PhysicsBenchmark/src/main.cpp#L273) · [Registration and provider checks](../../../PhysicsBenchmark/src/main.cpp#L653)

| Bodies | Earlier registered Jolt | Maintained Jolt | Earlier registered Native | Maintained Native | Jolt callbacks / Native contact pairs |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 32 | 0.163 ms | 0.132 ms | 0.691 ms | 0.652 ms | 12 / 12 |
| 128 | 0.232 ms | 0.213 ms | 2.751 ms | 2.648 ms | 48 / 48 |
| 512 | 0.707 ms | 0.684 ms | 11.182 ms | 10.522 ms | 192 / 192 |

Each paired result is the median of 15 fresh registered worlds after two warmups, one 1/120 s step each. Both providers also passed the separated 32-body fixture with three warmup and three measured steps. Native’s 512-body range was 10.43–10.68 ms, over the 8.33 ms tick budget throughout. Jolt’s range was 0.63–1.05 ms. The old wrapper-only 0.020 ms result is invalid. The ordinary benchmark exercises the existing production solvers. [Jolt samples](../../../logs/pre_editor/phase-33/performance-optimization/ordinary-jolt-pairs.log) · [Native samples](../../../logs/pre_editor/phase-33/performance-optimization/ordinary-native-pairs.log) · [Ordinary benchmark identity and arguments](../../../logs/pre_editor/phase-33/performance-optimization/ordinary-physics.json) · [Earlier registered comparison](PHASE_33A_PERFORMANCE_FINDINGS.md)

## Shared asset verification

The four application projects now depend on the same `RuntimeAssets` solution target. A full solution build compares the common 273 files (507,494,361 bytes) once. A direct project build verifies them independently. Two independent invocations targeting the same directory serialize the byte checks and atomic replacements. Each application retains its own runtime DLL and startup checks. All 1,860 packaged inputs accompanying the executable are byte-identical to the accepted installation. [Solution target](../../../premake5.lua#L86) · [Byte verification and destination lock](../../../tools/postbuild.py#L254) · [Repair and concurrency probe](../../../logs/pre_editor/phase-33/performance-optimization/build_checks.py)

MSVC Debug compilation exposed error C1128 in the standalone Editor host. Its template instantiations exceeded the standard COFF object section limit. The generated Windows project now applies `/bigobj` to that Debug translation unit. Release flags, warnings and Debug iterator checks retain their existing settings. [Retained failed build](../../../logs/pre_editor/phase-33/performance-optimization/ordinary-Debug.json) · [Scoped project setting](../../../premake5.lua#L292)

| MSBuild x64 wall time | Prior audit | Current | Current first-party warnings / errors |
| --- | ---: | ---: | ---: |
| No-change solution, Release | 6.74 s | 4.88 s | 0 / 0 |
| No-change solution, Debug | 6.77 s | 4.71 s | 0 / 0 |
| Final affected solution, Release / Debug | — | 67.21 / 54.07 s | 0 / 0 |
| Fresh Release Editor and dependencies | — | 478.10 s | 0 / 0 |
| Final Release Editor relink with its unchanged fresh libraries | — | 67.54 s | 0 / 0 |

Each of the two no-change configurations performed one complete byte verification. The earlier graph performed four. Same-size, same-timestamp corruption was repaired in a direct Editor build (5.53 s), a single solution target (5.15 s) and by two simultaneous verifiers (0.64 / 1.64 s). One concurrent process replaced the file, the second found the correct bytes. The untouched startup-list timestamp survived all three checks. These timings are individual runs with the normal filesystem cache. [No-change Release](../../../logs/pre_editor/phase-33/performance-optimization/final-incremental-Release.json) · [No-change Debug](../../../logs/pre_editor/phase-33/performance-optimization/final-incremental-Debug.json) · [Byte checks](../../../logs/pre_editor/phase-33/performance-optimization/byte-verification.json)

The final affected Debug build emitted **290 external C4996/STL4043 warnings** from the pinned spdlog/fmt checked iterators. Its Release counterpart, the fresh Release graph, both no-change solutions, project generation and staging emitted zero warnings. This package reused the same pinned public decoder DLL as the accepted installation. The earlier source build of Assimp and its bundled dependencies emitted 103 external diagnostics. [Warning and error counts by attempt](../../../logs/pre_editor/phase-33/performance-optimization/warning-counts.json) · [Prior decoder and warning inventory](PHASE_33A_BUILD_QUALITY_AUDIT.md) · [Fresh build command](../../../logs/pre_editor/phase-33/performance-optimization/delivery-clean.json) · [Final shipping link](../../../logs/pre_editor/phase-33/performance-optimization/delivery-final-link.json)

## Remaining performance work

1. Reduce elapsed load time while retaining input responsiveness. The paced switch’s time to first scene increased by 481 ms. Measure queue occupancy and gaps between completed CPU preparation and graphics-owner admission before increasing concurrency. Keep one project-scoped candidate and the existing image and upload limits.
2. Profile first-visible rendering and cold viewport admission. Arena’s first-render window still contained a 45 ms frame. Cold Gallery’s longest update was 156 ms and its longest frame through the first image was 308 ms. Attachment probes, selection programs and first submissions merit separate measurements before changing their scheduling.
3. Keep Native’s 512-body budget overrun on the Physics backlog. The ordinary run lacks detailed Native phase timers. Uncapped Gallery throughput fell 6.3% in these short runs while P99 moved from 7.25 to 7.28 ms. This batch established no cause for the rate difference. The one-off Warehouse hitch remains unattributed.

Prior qualification remains suspended. These short runs sample fresh processes with the operating system’s normal file cache. The first-visible metric uses the first observed opaque-pass export after publication and includes export observation granularity. No cache flush, physical scanout timing or long-duration thermal experiment was performed. [Original audit and limitations](PHASE_33A_SYSTEM_PERFORMANCE_AUDIT.md) · [Current measurements](../../../logs/pre_editor/phase-33/performance-optimization/comparison.json)

The verification covered 21 changed source and build files, 491 unaffected checkpoint files and all 199 private project input hashes. The public installation contains the accepted resource inventory. Jolt remains the default provider. Point and Spot attenuation, workspace visibility, preview revision checks and the accepted shader bytes retain their previous implementations. The package exercised Gallery, material previews and Arena, and the three-light comparison exercised all shadow kinds. Other authoring workflows retain the Owner’s prior acceptance. [Exact changed-file identities](../../../logs/pre_editor/phase-33/performance-optimization/source-changes.json) · [Verification record](../../../logs/pre_editor/phase-33/performance-optimization/verification.json)

## Owner manual review

1. Launch the Release executable above from its installed folder. Open the local PokemonBattleSandbox project, then open BattleArena from the Gallery Content Browser. Press Escape during loading, confirm Gallery remains usable, and reopen Arena to completion. Open a material preview and return to the scene.
2. With Gallery settled, turn VSync off, select **165** under **Frame Rate Limit**, and observe the profiler for several seconds. Try **Unlimited**, then restore your normal VSync and cap preferences. Check the actual swap interval on the display you use.
3. Open Empty Sandbox and the existing directional, point and spot fixture. Inspect the first appearance of each shadow and a settled frame at the normal quality setting. Close the review sessions with local project sources intact.

**READY_FOR_OWNER_PERFORMANCE_OPTIMIZATION_REVIEW**
