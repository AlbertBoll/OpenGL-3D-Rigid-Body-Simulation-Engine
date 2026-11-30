# Phase 33A performance baseline

The reference is the Owner-accepted FinalAssetImport Release x64 Editor, SHA-256 `b908d57a9fba2ce89a9a8eb5000e45335861eefd352e660f1eb0b043c6ffeb44`. Measurements used the accepted bytes before the warning corrections. The recovery point was `pre-editor/refactor` at `212a37f452fb254134c426b31fbd39952cf80217` with substantial uncommitted Phase 33A work. The commit alone cannot reproduce this executable. [Accepted delivery](PHASE_33A_FINAL_ASSET_IMPORT_REVIEW.md) · [Input identities](../../../logs/pre_editor/phase-33/performance-audit/baseline-identity.json) · [Initial Git state](../../../logs/pre_editor/phase-33/performance-audit/initial-status.txt)

## Conditions and measurement

The main Editor captures ran on 29 November 2026, before the clean build campaign. The dGPU reported 8,192 MiB and did not expose a power-limit value through NVML. Per-run power and clock observations appear below. [Adapter inventory](../../../logs/pre_editor/phase-33/performance-audit/adapter.txt)

Windows 10 Home 19045, Ryzen 9 5900HX (8 cores, 16 logical processors), 15.4 GiB OS-visible memory, GeForce RTX 3070 Laptop, driver 610.88, on AC. SDL and the active monitor inventory showed one internal TMX1400 at 2560 × 1440 and 165 Hz. The maximized client measured 2560 × 1360 with 100% Editor scale. The Gallery engine observer read a 1544 × 674 scene buffer at effective 16× MSAA. Empty, dense and motion fixtures request 16× High shadows. The Gallery and collection examples inherit scene defaults where fields are absent. The directional stress fixture requests 4× and Custom 512. The eight-entity comparison requests 4× High, 4096. Its private copy enabled the three existing lights with their original parameters. A current external 60 Hz output was unavailable. [Display and preferences](../../../logs/pre_editor/phase-33/performance-audit/gallery-sync/session.json) · [Shadow configuration](../../../logs/pre_editor/phase-33/performance-audit/lights-all/session.json)

Each process opened a fresh project copy with copied display preferences. Cold means first use in that process with the normal Windows file cache. Settled captures ran for seven seconds after the opening window. Interactive stages are posted input or time windows with recorded boundaries. The shipping exporter records an issuing frame ID, delayed GPU result, pass name, CPU elapsed time, items and draws. A QPC watcher observed the file size at roughly 1–2 ms intervals. Adjacent frame IDs give continuous wall intervals. Coalesced flushes reduce coverage and were excluded from individual percentiles. No interpolation was applied. Raw intervals also retain spans between marks. The observer calls timeBeginPeriod in its own process. File IO, observation and clock quantization affect these measurements. A 6 ms bin does not prove scanout at exactly 6 ms. [Collector](../../../logs/pre_editor/phase-33/performance-audit/collect.py) · [Reducer](../../../logs/pre_editor/phase-33/performance-audit/reduce.py)

The diagnostic rows use an existing separately linked Release ImportObserve host before the final original-image admission adjustment. Its in-engine clock supplies update, extraction, submission, UI, swap, manual wait, viewport and counters. Its SHA and the shipping SHA are recorded separately. CPU pass measurements are elapsed owner-thread scopes and may contain driver waits. GPU values sum available disjoint scene-pass timestamp pairs on their issuing frame. Such pairs can include GPU idle time. UI, swap, whole-frame GPU time, queue residency and physical scanout lack comparable GPU measurements. The profiler does not measure pure CPU instruction time. [Diagnostic run](../../../logs/pre_editor/phase-33/performance-audit/gallery-cap-clock/session.json) · [Frame records](../../../logs/pre_editor/phase-33/performance-audit/gallery-cap-clock/frames.csv)

## Settled frame intervals

Times are milliseconds. Long-frame columns count intervals exceeding 12.12, 25, 33.33 and 50 ms respectively. Percentiles use nearest rank. Short per-stage series do not support a useful P99.9.

| Workload and pacing | Intervals | Coverage | P50 | P95 | P99 | Maximum | Long counts |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Empty Sandbox · VSync | 1131 | 99.30% | 6.00 | 8.02 | 9.10 | 10.86 | 0 / 0 / 0 / 0 |
| Pokémon Gallery · VSync | 1129 | 100.00% | 6.00 | 8.02 | 8.98 | 13.49 | 1 / 0 / 0 / 0 |
| Gallery · unlimited | 1779 | 97.69% | 3.99 | 6.07 | 7.98 | 8.12 | 0 / 0 / 0 / 0 |
| Gallery · manual 165 | 993 | 100.00% | 7.90 | 8.07 | 8.20 | 10.54 | 0 / 0 / 0 / 0 |
| Gallery · manual 165, engine clock | 993 | engine | 7.00 | 7.13 | 8.01 | 9.08 | 0 / 0 / 0 / 0 |
| Gallery · unlimited, engine clock | 1693 | engine | 4.32 | 6.30 | 6.84 | 8.81 | 0 / 0 / 0 / 0 |
| Medieval Village · unlimited | 1410 | 98.60% | 5.88 | 8.05 | 8.42 | 13.45 | 1 / 0 / 0 / 0 |
| Industrial Warehouse · unlimited | 1375 | 97.24% | 4.63 | 8.04 | 9.06 | 108.37 | 4 / 1 / 1 / 1 |
| 501 records · VSync | 1154 | 100.00% | 6.00 | 6.10 | 8.01 | 8.07 | 0 / 0 / 0 / 0 |
| All three lights · VSync | 1153 | 100.00% | 6.00 | 7.97 | 8.03 | 10.02 | 0 / 0 / 0 / 0 |
| Directional fixture · VSync | 1147 | 99.83% | 6.00 | 8.00 | 8.09 | 11.06 | 0 / 0 / 0 / 0 |

An earlier run on the **same shipping hash** at 60 Hz recorded 240 foreground Gallery intervals, P50 16.02, P95 18.02, P99 18.06 and maximum 19.05 ms, with complete coverage and zero over 25 ms. Different clock, power and process conditions preclude a controlled two-display comparison. [60 Hz shipping evidence](../../../logs/pre_editor/phase-33/final-asset-import-01/shipping191/durations.json)

## CPU, GPU and resource budget

Pairs show P50 / P95 in ms. CPU core equivalents are process CPU seconds divided by wall seconds for the sampled part of settled idle. Opaque draws exclude other passes. A zero-item Empty pass still sets up the viewport and resolves the multisampled attachment.

| Workload | Editor UI CPU | Present CPU | Timed scene GPU | Opaque draws P50 | CPU cores |
| --- | ---: | ---: | ---: | ---: | ---: |
| Empty Sandbox · VSync | 0.81 / 2.31 | 3.74 / 5.44 | 0.79 / 3.68 | 0 | 0.734 |
| Pokémon Gallery · VSync | 0.50 / 2.57 | 4.41 / 5.08 | 0.79 / 3.16 | 23 | 0.556 |
| Gallery · unlimited | 0.44 / 0.77 | 2.33 / 5.43 | 0.78 / 1.02 | 23 | 0.463 |
| Gallery · manual 165 | 0.46 / 1.30 | 0.44 / 1.30 | 0.78 / 1.41 | 23 | 0.291 |
| Medieval Village · unlimited | 0.48 / 1.84 | 2.06 / 6.31 | 1.24 / 2.40 | 49 | 0.532 |
| Industrial Warehouse · unlimited | 0.58 / 2.32 | 2.42 / 6.17 | 1.35 / 3.06 | 37 | 0.623 |
| 501 records · VSync | 0.34 / 0.42 | 4.27 / 4.54 | 0.33 / 0.42 | 1 | 0.349 |
| All three lights · VSync | 0.56 / 0.81 | 0.04 / 4.99 | 0.52 / 0.88 | 5 | 0.942 |
| Directional fixture · VSync | 0.56 / 1.21 | 0.04 / 4.74 | 0.52 / 1.57 | 5 | 1.03 |

The uncapped diagnostic Gallery gave extraction 0.19 / 0.55 ms and submission 0.40 / 1.07 ms. Its render scope included Present at 2.45 / 5.29 ms, with zero manual wait. At manual 165, the observer read actual swap 0 and active cap 165, a 5.47 / 5.75 ms manual wait and 0.42 / 1.42 ms Present. Percentiles of separate scopes cannot be added to reconstruct an individual frame. [All CPU and GPU distributions](../../../logs/pre_editor/phase-33/performance-audit/summary.json)

Working set and private committed bytes are settled medians in MiB. Handle count shows first and last settled sample. IO is the process read/write byte delta in KiB and includes the pass log. Adapter clocks, power draw and memory are process-lifetime **device-wide** sampled min–max at 1 Hz. Windows counters sampled every 250 ms. Peaks between samples, process-exclusive VRAM and per-allocation lifetimes remain unobserved.

| Workload | WS / private MiB | Handles | Read / write KiB | Graphics MHz | Watts | Adapter MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Empty Sandbox · VSync | 296 / 1798 | 654 → 661 | 0 / 426 | 210–1785 | 14.21–49.79 | 251–1769 |
| Pokémon Gallery · VSync | 315 / 2081 | 651 → 661 | 0 / 422 | 210–1785 | 14.31–65.19 | 251–2025 |
| Gallery · unlimited | 317 / 2087 | 654 → 661 | 0 / 689 | 1290–1785 | 29.26–82.87 | 251–2359 |
| Gallery · manual 165 | 335 / 2100 | 651 → 659 | 0 / 368 | 210–1785 | 14.1–60.73 | 251–2359 |
| Medieval Village · unlimited | 328 / 1980 | 651 → 659 | 0 / 540 | 1290–1785 | 29.68–82.89 | 251–2253 |
| Industrial Warehouse · unlimited | 324 / 2012 | 654 → 659 | 0 / 533 | 1290–1785 | 29.41–87.05 | 251–1943 |
| 501 records · VSync | 302 / 1807 | 654 → 661 | 0 / 428 | 1290–1785 | 32.34–61.61 | 251–1780 |
| All three lights · VSync | 300 / 1728 | 654 → 661 | 0 / 428 | 495–1785 | 20.57–60.04 | 251–1701 |
| Directional fixture · VSync | 299 / 941 | 654 → 659 | 0 / 426 | 1290–1785 | 41.81–54.17 | 251–936 |

## Process opening and interactions

| Operation | Evidence and result |
| --- | --- |
| Cold process → first exported opaque scene | Empty 1.55 s, Gallery 3.84 s, Warehouse 2.87 s, Village 4.03 s. Longest consecutive exporter gaps were 0.22, 2.04, 1.37 and 2.44 s respectively. Loading progress can draw through a different path. |
| Gallery → BattleArena | Diagnostic frame 799.36 ms with 798.15 ms in update and 1.18 ms in render. Arena then settled at P99 8.00 ms. Opaque/scene draw inventory changed and the arena view was observed. |
| Gallery → published Environment | First open 187 intervals, P99 12.05, maximum 26.00, one over 25 ms. Reopen 189 intervals, maximum 8.03. The 328 idle and 416 orbit intervals had zero submitted scene frames. |
| Model, Collision and Material | Pikachu idle 329 frames, max 8.05. Collision tab 206, max 8.04. Model orbit 415, max 8.08. Diagnostic Denim material idle 283, max 8.04, orbit 352, max 8.07. Idle/orbit preview CPU P95 0.005 / 0.320 ms. Asset-level Collision inspection leaves instance fitting unmeasured. |
| Recursive import | Mixed Folder review 322 and prepare 437 intervals, max 8.01 / 8.04 ms, zero scene submissions. Review showed two groups ready, a missing dependency, one skipped item, one pending and zero published. Native dialog span across the boundary was 875.12 ms, including 869.99 ms UI. |
| Browsing | Industrial Warehouse model subfolder scrolling 329 intervals, P99 8.10 and max 8.22 ms. This visit exercised three folder tiles. Cold generation and warm restores have separate historical evidence. |
| Multi-selection and history | 501 records including the camera, 500 selected. Select-all max 18.01 ms. Translate, Undo, Redo maxima 8.00 / 8.00 / 8.00 ms. Save max 10.04. The copied group moved +1 m on X and the camera retained its transform. |
| Jolt playback | Mixed Editor scene with three bodies, 659 running intervals, P99 8.03, max 8.82 ms. Companion RBS Jolt and Native box-stack each completed 120 ticks with 21 bodies and zero joints. Whole-process times 4.53 / 4.30 s, of which loading reported 3.37 / 3.15 s. |

The original three-body playback capture recorded the running interval successfully. Its close request left pending working poses and the driver terminated the process after its deadline. A separate closure check used Reset Working Pose, returned to Edit and exited normally with the source scene unchanged. Its intervals were excluded from the timing comparison because it overlapped a build. [Original termination record](../../../logs/pre_editor/phase-33/performance-audit/motion-live/session.json) · [Normal reset and close](../../../logs/pre_editor/phase-33/performance-audit/motion-close/session.json)

## Companion physics scaling

The original paired-box benchmark's private body constructor bypasses Jolt registration. Its 32/128/512 values are invalid for contact performance. A private copy of that fixture used public typed registration for the same positions, orientations, shape, mass, masks and material, explicitly selected each provider and checked failures. The window encloses only one `PhysicsSystem::Update` at dt = 1/120 s. Each point used two warmups and 15 independently created measured worlds. Jolt diagnostics recorded actual contact callbacks. Internal Native counters were disabled and their zero-filled columns are unavailable. This diagnostic uses the separately linked Release warning-batch engine. [Fixture adaptation](../../../logs/pre_editor/phase-33/performance-audit/build-quality/registered_boxes.py) · [Binary and run identities](../../../logs/pre_editor/phase-33/performance-audit/registered-boxes/results.json)

| Bodies | Native step median / max ms | Jolt step median / max ms | Jolt inner update median ms | Jolt callbacks per step |
| ---: | ---: | ---: | ---: | ---: |
| 32 | 0.691 / 0.700 | 0.163 / 0.313 | 0.131 | 12 |
| 128 | 2.751 / 2.889 | 0.232 / 0.263 | 0.195 | 48 |
| 512 | 11.182 / 11.484 | 0.707 / 0.754 | 0.617 | 192 |

The exact per-stage P50, P95, P99, maximum, long-frame counts, coverage, GPU samples, pass activity, memory and IO are available for every completed Editor timing window. Failed foreground acquisition and the incomplete fixture runs retain their own logs. [Per-stage data](../../../logs/pre_editor/phase-33/performance-audit/summary.json) · [Long-frame joins](../../../logs/pre_editor/phase-33/performance-audit/attribution.json) · [Observed workspaces and import review](../../../logs/pre_editor/phase-33/performance-audit/interactive-views.jpg) · [RBS Jolt](../../../logs/pre_editor/phase-33/performance-audit/box-jolt/result.json) · [RBS Native](../../../logs/pre_editor/phase-33/performance-audit/box-native/result.json)

