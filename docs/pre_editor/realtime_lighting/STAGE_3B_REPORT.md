# Stage 3B · Bistro Night scene switching and frame time

**20 December 2026 · Owner-accepted Stage 3B development checkpoint**

The [acceptance record](../active/STAGE_3B_INTEGRATED_OWNER_ACCEPTANCE_01.json) separates the original review and ordinary delivery from the [editable Sandbox](SHOWCASE_EDITABLE_SANDBOX_REPORT.md) and [final Shadow Filter correction](GLOBAL_SHADOW_FILTER_REMEDIATION_REPORT.md). The final ordinary Release SHA-256 is `cc014c3996b44496ac64c930f816f1d423ae4728ceaebdf38a2dc7113ca4937e`. Earlier qualification figures below retain their original build identities.

The [comprehensive cleanup and handoff](../../../STAGE_3B_COMPREHENSIVE_DISK_CLEANUP_REPORT.md) preserved both Release executables and their inputs. The post-cleanup solution build passed with zero warnings and zero errors. The [ordinary Editor sequence](../../../logs/pre_editor/unified-showcase/stage3b/delivery/night2.log) and [matched viewports](../../../logs/pre_editor/unified-showcase/stage3b/delivery/compared.json) passed in one process. The performance results below remain those of the original qualification.

[Ordinary Release Editor](../../../bin/Development/Release/GEngineEditor/GEngineEditor.exe) · [Showcase launcher](../../../Open-GEngine-Showcase.cmd) · [Final switching evidence](SCENE_SWITCHING_REMEDIATION.md#ordinary-release-delivery) · [Release identity](STAGE_3B_RELEASE_02.json) · [Earlier review video](<../../../ShowcaseVideos/Final 60 Hz/Bistro_Night_Stage_3B.mp4>)

The rebuilt ordinary Editor completed **Day → Night → Day → Night**. Direct Night opening was also verified on the preserved review build. The most demanding stationary view improved from **26.07 to 31.12 FPS**. Matched free flight improved from **31.27 to 35.35 FPS**. All measured representative workload rates exceeded 30 FPS independently. A 33.33 ms deadline on every frame remains out of reach. In the demanding view, 17 of 240 intervals still exceeded it.

**The 8.5 ms lighting target remains open.** The demanding view fell from 30.40 to 23.49 ms (−22.75%). The separate end-to-end GPU measurement fell from 38.55 to 32.06 ms. Lighter views sometimes reached 40–60 FPS. No quality concession, resolution reduction, lighting history or change to the reflection budget was used.

## Ordinary Release delivery

On 20 December 2026 all [five prior test and review processes](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/before.json) had exited before the rebuild. There was no open Owner session to close. Visual Studio 2022 MSBuild [rebuilt the ordinary target](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/rebuild.log) through `GEngine.sln /t:GEngineEditor:Rebuild /p:Configuration=Release /p:Platform=x64` with zero warnings and zero errors. The output is `bin/Development/Release/GEngineEditor/GEngineEditor.exe`, SHA-256 `6451331a46031c23c54b9962999fea0888ebedc73d802647ce9bf9b52967f5fe`.

The [complete binary comparison](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/pe-comparison.json) found six differing bytes, all in the COFF and debug directory timestamps. The executable code and every byte outside those two timestamp fields match the preserved review binary. The [production input record](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/build.json) includes all 13 Stage 3B files, 1,336 workspace compiler and linker inputs from the build logs, and the build and launch definitions. The [project and runtime check](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/checked.json) matches the initial Stage 3B review across the descriptor, profile, 79 scenes, 20 lighting and visibility files, 74 shaders, 12 libraries and AgX texture.

- The local [startup settings](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/startup.json) and the evaluated [VS 2022](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/v17-evaluated.json) and [VS 18](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/v18-evaluated.json) debugger properties select GEngineEditor in Release x64 with `$(TargetPath)` and `$(TargetDir)`. VS 2022 already used this project. The older v18 settings still selected RigidBodySimulation. Only the v18 startup property changed, with the original retained in `.vs/GEngine/v18/.suo.before-stage3b-startup-20261220`. F5 and Ctrl+F5 were checked through these settings. The IDE hotkeys were not pressed.
- [Open-GEngine-Showcase.cmd](../../../Open-GEngine-Showcase.cmd) [launched that executable](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/start.json) with the existing project descriptor as its only option. [Day → Night → Day → Night](SCENE_SWITCHING_REMEDIATION.md#ordinary-release-delivery) passed with the saved 30 FPS cap. The ordinary Editor was left open in [Bistro Night](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/night2.png). All performance results and the recording below are from the prior qualification with its original settings. This delivery did not rerun the performance campaign.

## Review build and entry gate

The starting point was [Stage 3A](STAGE_3A_PUBLICATION_REPORT.md), commit `001c7a0380805bbc09252a4e901cfaed816f366c` on `pre-editor/refactor`, annotated tag `pre-editor-stage-3a-integrated-checkpoint`. The [entry check](../../../logs/pre_editor/unified-showcase/stage3b/entry/checked.json) matched the accepted source and deployed shader inputs. The mutable executable on disk differed from the archived binary. Testing began with a fresh solution build. The [final check](../../../logs/pre_editor/unified-showcase/stage3b/final/checked.json) covers the same project, profile, 79 scenes, 20 lighting and visibility assets, runtime dependencies and deployed shaders. Only the two intended shader files changed among the runtime shaders.

The Editor opened `C:/dev/GEngine-LocalProjects/GEngineShowcase/GEngine Showcase.geproject` through Recent Projects. The [remediation record](SCENE_SWITCHING_REMEDIATION.md) distinguishes a missed open gesture, a retained outgoing frame during dirty loading and a cancelled switch that silently restored Day. It also records the pressure case in which Night opened without the full hybrid path. No trace establishes which case occurred during the original Owner inspection. The corrected direct open and four-scene sequence passed in a single Release process **before** Night lighting measurement began. No additional field was generated.

The first [solution build](../../../logs/pre_editor/unified-showcase/stage3b/review-build.log) used a [filename override](../../../logs/pre_editor/unified-showcase/stage3b/review.targets) while the original executable was locked. The preserved `GEngineEditor-Review.exe` has SHA-256 `dce11acb4904d008dd3ef3a5cfe9b8d901a49e54634279ab3fdd88cf88c43d00`. Its [identity record](STAGE_3B_RELEASE_01.json), video and measurements belong to that earlier handoff.

The [first review process](../../../logs/pre_editor/unified-showcase/stage3b/review/start.json) used no observer or diagnostic options. Its [log](../../../logs/pre_editor/unified-showcase/stage3b/review/night2.log) and [returned pixels](../../../logs/pre_editor/unified-showcase/stage3b/review/compared.json) confirm actual Night document `b157d18e00002026`, 1,319 entities, 1,591 draws, High Fidelity, compact visibility, VDC3 and hybrid reflections. The [earlier screenshot](../../../logs/pre_editor/unified-showcase/stage3b/review/owner.png) shows the live café with the Content Browser restored. All raw links in this report refer to local evidence in this worktree.

## Release performance on the preserved review build

GeForce RTX 3070 Laptop GPU, 8 GiB, driver 610.88, OpenGL 4.6. The render target stayed at 1,920 × 1,080 with 4× MSAA, 16× AF, Full detail, High shadows and the existing Contact Hardening setting. Swap interval 0, 60 FPS limit. The initial window and maximized client display the same native render target at different UI scales. Times are milliseconds. FPS is the number of intervals divided by their total duration. Slow counts use >33.33 ms. Loading is timed separately.

| Workload | Intervals | Editor FPS | Editor mean | P95 | P99 | Worst | >33.33 | GPU mean | GPU P95 / P99 / worst |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Maximized opening | 3,026 | 33.32 | 30.01 | 31.69 | 32.92 | 37.61 | 23 | 30.01 | 31.39 / 32.05 / 32.88 |
| Initial hold | 272 | 33.97 | 29.44 | 30.75 | 31.70 | 32.54 | 0 | 29.44 | 30.69 / 31.07 / 31.91 |
| Rotate 5 s | 179 | 36.03 | 27.75 | 31.35 | 32.27 | 32.57 | 0 | 27.77 | 31.11 / 31.94 / 32.70 |
| Fly 5 s | 190 | 38.26 | 26.14 | 29.58 | 30.71 | 32.11 | 0 | 26.12 | 29.39 / 30.07 / 30.15 |
| Rotate 9 s | 375 | 41.71 | 23.98 | 28.23 | 28.87 | 29.89 | 0 | 23.97 | 28.05 / 28.44 / 29.51 |
| Fly 10 s | 550 | 55.18 | 18.12 | 23.47 | 24.36 | 25.01 | 0 | 12.95 | 23.28 / 23.96 / 24.29 |
| Recording hold | 66 | 33.32 | 30.01 | 34.19 | 35.34 | 36.10 | 5 | 30.08 | 31.23 / 31.94 / 32.04 |
| Recorded flight | 180 | 36.11 | 27.69 | 32.94 | 37.35 | 41.88 | 7 | 27.68 | 31.05 / 32.89 / 33.24 |
| Final hot view | 3,539 | 32.22 | 31.04 | 32.56 | 33.66 | 37.60 | 51 | 31.04 | 32.32 / 32.98 / 34.27 |

[Opening hold](../../../logs/pre_editor/unified-showcase/stage3b/review/sustained.json) ran 90.82 seconds. [First navigation](../../../logs/pre_editor/unified-showcase/stage3b/review/flight-whole.json) and [longer navigation](../../../logs/pre_editor/unified-showcase/stage3b/review/plus-whole.json) used actual mouse and keyboard input. The long flight includes lighter views with time spent at the limiter. [Recorded flight](../../../logs/pre_editor/unified-showcase/stage3b/review/take-whole.json) includes capture overhead. The [final hot view](../../../logs/pre_editor/unified-showcase/stage3b/review/thermalNight-whole.json) ran 109.83 seconds after the switch and navigation. The opening and final holds have different camera positions.

### Recording

The [75.45 second video](<../../../ShowcaseVideos/Final 60 Hz/Bistro_Night_Stage_3B.mp4>) includes the whole Editor, the Day view, the Content Browser action, the entire loading and preview interval, the fully lit Night scene and five seconds of live navigation. The [input and pixel record](../../../logs/pre_editor/unified-showcase/stage3b/review/take.json) measured 63.18 seconds from the opening action to verification against the previous Night view. Right-drag and movement lasted 5.0009 seconds. The Editor produced **36.11 FPS** during navigation, measured over 180 intervals. The [encoder](../../../logs/pre_editor/unified-showcase/stage3b/review/take/encoder.log) wrote **60 FPS constant rate**, so frames can repeat. All 4,527 frames decoded. The file is 27,784,686 bytes, 1,920 × 1,080 H.264. Its digest is in the release record.

## Matched measurements

The [Stage 2B](STAGE_2B_REPORT.md) lighting work, [Stage 2C](STAGE_2C_REPORT.md) reflection path, [stability correction](STAGE_2C_STABILITY_REMEDIATION.md) and [Stage 3A](STAGE_3A_REPORT.md) provided the camera and quality controls. The comparison used the Release Editor with the same project, input poses, EV 8 and already packed, admitted field on both sides. This measures lighting execution after entry remediation. It assigns no frame-time credit for changing the upload layout. The first [cooler control](../../../logs/pre_editor/unified-showcase/stage3b/study/series1/editor.json) gave 27.75 FPS at the café and 26.85 in the demanding view.

The [observer identities](../../../logs/pre_editor/unified-showcase/stage3b/instrument/lens.json) separate the private timing build from the delivered executable. The same application and renderer ran the existing pose replay and timing tools. [Control](../../../logs/pre_editor/unified-showcase/stage3b/study/series24/info.json) and [selected shader](../../../logs/pre_editor/unified-showcase/stage3b/study/series26/info.json) used identical pose, tour, matched-point, material, reflection and field reader hashes. Each schedule comprised 3,173 ticks with separate settling, timing and counter windows. The primary Editor rows below use complete uninstrumented intervals within that observer build, including scheduling, UI and pacing, with per-pass queries and counter reads disabled. P95, P99 and worst are per window. Arrows show control → selected.

### Stationary Editor intervals

| View | N each | FPS | Mean | P95 | P99 | Worst | >33.33 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Café | 240 | 27.00 → 32.14 | 37.04 → 31.12 | 37.77 → 32.13 | 38.43 → 32.40 | 38.79 → 32.54 | 240 → 0 |
| Demanding | 240 | 26.07 → 31.12 | 38.35 → 32.13 | 39.40 → 33.46 | 39.75 → 33.63 | 40.20 → 33.86 | 240 → 17 |
| Street | 240 | 27.93 → 32.20 | 35.81 → 31.06 | 36.69 → 31.81 | 37.43 → 32.49 | 37.59 → 33.00 | 240 → 0 |
| Descent | 240 | 28.60 → 33.75 | 34.96 → 29.63 | 35.81 → 30.54 | 36.33 → 30.85 | 36.66 → 31.48 | 240 → 0 |
| Terrace | 240 | 42.64 → 46.39 | 23.45 → 21.56 | 24.17 → 22.29 | 24.63 → 22.57 | 24.95 → 23.20 | 0 → 0 |

The [before](../../../logs/pre_editor/unified-showcase/stage3b/study/series24/editor.json) and [after](../../../logs/pre_editor/unified-showcase/stage3b/study/series26/editor.json) results give a 16.2% reduction in demanding-view mean interval. The selected shader's final source spelling changed comments and equivalent integer constants. A [short repeat with the shipping shader](../../../logs/pre_editor/unified-showcase/stage3b/study/series31/detailed.json) gave 31.27 FPS and 23.70 ms lighting in the demanding view, 32.29 FPS and 22.94 ms at the café. The later empty-frustum correction is covered separately in the preserved review build.

### Moving Editor intervals

Each 20-pose route ran forward and back four times. The separate 125-pose set spans a wider range of views.

| View | N each | FPS | Mean | P95 | P99 | Worst | >33.33 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Descent | 160 | 28.06 → 32.37 | 35.64 → 30.89 | 37.71 → 32.40 | 38.29 → 32.77 | 38.75 → 33.20 | 153 → 0 |
| Street | 160 | 29.14 → 32.26 | 34.31 → 31.00 | 36.45 → 33.40 | 37.24 → 34.12 | 37.49 → 34.49 | 107 → 10 |
| Turn | 160 | 49.83 → 51.16 | 20.07 → 19.55 | 22.87 → 21.98 | 23.96 → 23.14 | 24.28 → 23.34 | 0 → 0 |
| Scooter | 160 | 32.11 → 36.31 | 31.15 → 27.54 | 33.21 → 29.22 | 33.71 → 30.02 | 34.81 → 30.15 | 5 → 0 |
| 125 poses | 125 | 29.62 → 34.00 | 33.76 → 29.41 | 38.31 → 33.19 | 39.47 → 34.20 | 40.31 → 34.34 | 64 → 6 |

A second pair used [1,121 recorded poses before](../../../logs/pre_editor/unified-showcase/stage3b/study/series25/editor.json) and [the same poses after](../../../logs/pre_editor/unified-showcase/stage3b/study/series27/editor.json), including free movement beyond the route. Picking remains active in replay. Ordinary mouse navigation can suppress picking during motion.

| View | N each | FPS | Mean | P95 | P99 | Worst | >33.33 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Rotation | 149 | 29.43 → 32.57 | 33.98 → 30.71 | 38.52 → 34.35 | 39.45 → 35.69 | 40.18 → 35.79 | 83 → 27 |
| Free flight | 158 | 31.27 → 35.35 | 31.98 → 28.29 | 35.97 → 31.89 | 37.68 → 32.37 | 38.59 → 32.40 | 56 → 0 |
| Wider rotation | 308 | 33.67 → 38.11 | 29.70 → 26.24 | 35.02 → 30.36 | 35.59 → 31.41 | 36.97 → 32.23 | 59 → 0 |
| Longer flight | 506 | 50.29 → 53.47 | 19.89 → 18.70 | 28.35 → 24.89 | 30.01 → 25.78 | 229.21 → 162.93 | 1 → 1 |

[Live control](../../../logs/pre_editor/unified-showcase/stage3b/study/nav0-stats.json) and [live candidate](../../../logs/pre_editor/unified-showcase/stage3b/study/liveNew-stats.json) covered approximately 179–180° of rotation and 10.7–10.9 units of travel. Rotation changed from 29.81 to 34.07 FPS and flight from 31.64 to 36.05 FPS. These input runs are corroboration. The table above uses identical camera poses.

### Independent GPU intervals

A separate [control](../../../logs/pre_editor/unified-showcase/stage3b/study/series28/whole.json) and [selected run](../../../logs/pre_editor/unified-showcase/stage3b/study/series29/whole.json) used the signed portable [PresentMon 2.6.1 release](https://github.com/GameTechDev/PresentMon/releases/tag/v2.6.1) scoped to the Editor PID. Each [QPC match](../../../logs/pre_editor/unified-showcase/stage3b/present.py) associated 1,904 consecutive scheduled frames with one swap chain, then omitted the predeclared settling frames. The independent Editor column uses the application interval for the same schedule. The earlier bundled monitoring tool exited with code 1 and supplied no measurements.

| View | N each | Mean GPU | P95 | P99 | Worst | >33.33 | Editor mean |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Café | 115 | 37.95 → 31.14 | 39.38 → 32.88 | 39.60 → 34.09 | 40.58 → 35.00 | 115 → 4 | 37.94 → 31.12 |
| Demanding | 115 | 38.55 → 32.06 | 40.21 → 33.63 | 40.81 → 34.51 | 40.91 → 34.65 | 115 → 13 | 38.58 → 32.03 |
| Street | 115 | 35.60 → 30.77 | 36.96 → 32.35 | 37.34 → 32.85 | 37.68 → 33.62 | 115 → 1 | 35.60 → 30.74 |
| Descent | 115 | 34.70 → 29.32 | 36.08 → 30.62 | 36.26 → 31.15 | 36.59 → 31.25 | 111 → 0 | 34.77 → 29.36 |
| Terrace | 115 | 23.45 → 21.40 | 25.04 → 22.33 | 25.46 → 23.59 | 38.34 → 34.95 | 1 → 1 | 23.33 → 21.30 |
| Moving · Descent | 120 | 35.44 → 30.57 | 38.07 → 32.27 | 38.94 → 32.60 | 39.04 → 32.92 | 110 → 0 | 35.44 → 30.56 |
| Moving · Street | 120 | 33.97 → 30.68 | 36.48 → 33.62 | 37.43 → 34.11 | 37.63 → 34.96 | 79 → 11 | 34.09 → 30.76 |
| Moving · Turn | 120 | 20.04 → 19.33 | 23.05 → 21.92 | 24.12 → 22.35 | 32.51 → 30.02 | 0 → 0 | 19.89 → 19.17 |
| Moving · Scooter | 120 | 30.20 → 27.35 | 32.09 → 29.05 | 32.51 → 29.50 | 39.86 → 34.19 | 1 → 1 | 30.12 → 27.27 |
| Moving · 125 poses | 125 | 33.26 → 30.11 | 38.17 → 33.93 | 39.41 → 34.55 | 39.80 → 35.22 | 63 → 13 | 33.25 → 30.08 |

On this driver the [presentation stream](../../../logs/pre_editor/unified-showcase/stage3b/cadence-sample.log) was reported as DXGI, Composed Flip, while the renderer remained OpenGL. In the preserved review build the interval is `MsBetweenPresents`. GPU time is the scheduled span `MsGPUTime` reported for the frame. These [system observations](https://github.com/GameTechDev/PresentMon/blob/main/README.md) measure submission cadence and scheduled work. They do not establish scanout rate or an isolated hardware execution time for a shader. CPU, GPU and presentation overlap.

### Lighting breakdown and synchronization

The [timing control](../../../logs/pre_editor/unified-showcase/stage3b/study/series24/detailed.json) and [selected timing run](../../../logs/pre_editor/unified-showcase/stage3b/study/series26/detailed.json) used asynchronous GL timestamps every fifth frame. The [reduction](../../../logs/pre_editor/unified-showcase/stage3b/metrics.py) sums five contiguous regions per sample. Preparation includes the dependency after material evaluation and clearing. Classification includes claims, key lookups and queue construction. Fills evaluate missing incident terms. Cached shading includes reconstruction. Precise evaluation handles the selected finite-light and sample-specific work. Stripe dispatch costs and inter-pass barriers remain in the intervals. Columns are means except where marked. A row's lighting P95 comes from whole lighting samples.

| View | Prepare | Classify + lookup | Fill | Cached shade | Precise | Lighting | P95 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Café | 0.62 → 0.61 | 6.32 → 5.38 | 10.42 → 6.21 | 6.96 → 5.33 | 5.09 → 4.90 | 29.40 → 22.43 | 29.57 → 22.62 |
| Demanding | 0.61 → 0.62 | 6.39 → 5.46 | 11.28 → 7.00 | 7.26 → 5.57 | 4.86 → 4.83 | 30.40 → 23.49 | 30.68 → 24.10 |
| Street | 0.61 → 0.64 | 5.77 → 5.17 | 8.68 → 5.81 | 6.22 → 4.93 | 6.45 → 6.58 | 27.74 → 23.12 | 27.95 → 23.63 |
| Descent | 0.61 → 0.64 | 6.08 → 5.44 | 9.17 → 5.75 | 6.37 → 4.96 | 4.76 → 4.92 | 26.99 → 21.70 | 27.10 → 21.91 |
| Terrace | 0.62 → 0.63 | 3.93 → 3.64 | 4.10 → 3.07 | 4.20 → 3.38 | 3.08 → 3.04 | 15.92 → 13.76 | 16.03 → 13.98 |
| 125 poses | 0.62 → 0.62 | 5.36 → 4.73 | 8.13 → 6.20 | 5.82 → 4.48 | 5.61 → 5.51 | 25.54 → 21.56 | 29.48 → 24.39 |

The last lighting write also has a consumer dependency before the reflection composite. Timers cannot isolate its portion of that pass. To expose sensitivity, the final column below assigns **all** of the reflection composite and final barrier/fence tail to lighting. This intentionally includes non-lighting work. The observed heavy range under these two accounting conventions is 23.49–24.34 ms. Neither convention reaches 8.5 ms. Any host-side stalls remain in full frame intervals. Tail percentiles from 17 or 25 samples are descriptive.

| View | Samples each | Lighting P99 | Worst | >33.33 | Including reflection and tail, mean |
| --- | ---: | ---: | ---: | ---: | ---: |
| Café | 17 | 29.68 → 22.64 | 29.71 → 22.65 | 0 → 0 | 30.25 → 23.27 |
| Demanding | 17 | 30.85 → 24.15 | 30.89 → 24.17 | 0 → 0 | 31.26 → 24.34 |
| Street | 17 | 28.23 → 23.69 | 28.31 → 23.71 | 0 → 0 | 28.74 → 24.15 |
| Descent | 17 | 27.11 → 21.93 | 27.11 → 21.94 | 0 → 0 | 27.86 → 22.60 |
| Terrace | 17 | 16.11 → 13.98 | 16.13 → 13.98 | 0 → 0 | 17.19 → 15.03 |
| 125 poses | 25 | 29.58 → 25.01 | 29.59 → 25.20 | 0 → 0 | 26.48 → 22.50 |

### Visibility, materials and reflections

| View | Masked visibility | Material | Planar projection | Reflection + composite | Final tail |
| --- | ---: | ---: | ---: | ---: | ---: |
| Café | 0.225 → 0.246 | 5.615 → 5.607 | 0.315 → 0.314 | 0.831 → 0.829 | 0.015 → 0.015 |
| Demanding | 0.613 → 0.606 | 5.679 → 5.710 | 0.317 → 0.326 | 0.841 → 0.836 | 0.016 → 0.015 |
| Street | 0.530 → 0.502 | 5.642 → 5.879 | 0.368 → 0.390 | 0.990 → 1.008 | 0.016 → 0.015 |
| Descent | 0.269 → 0.323 | 5.627 → 5.788 | 0.480 → 0.507 | 0.851 → 0.883 | 0.015 → 0.015 |
| Terrace | 0.633 → 0.606 | 4.749 → 4.806 | 0.310 → 0.314 | 1.249 → 1.261 | 0.016 → 0.015 |
| 125 poses | 0.411 → 0.419 | 5.236 → 5.256 | 0.295 → 0.314 | 0.924 → 0.927 | 0.015 → 0.015 |

These regions and lighting run **inside Masked**. Masked visibility here measures only the masked geometry portion. The separate opaque pass precedes it. The built-in [review build GPU profiler](../../../logs/pre_editor/unified-showcase/stage3b/review/meterPasses.png) showed 1.542 ms Opaque, 30.337 ms Masked and 0.315 ms Resolve on final stationary frame 208 with 32.21 ms of individually timed GPU passes. The profiler was stopped and the Content Browser restored. This one frame gives the scale of the opaque pass. The running measurement process retained exclusive access to its general pass exports, so no paired opaque series is claimed. Never add Masked to these nested costs, or add the GPU totals to the Editor interval.

### Cache traffic

Counter collection used a separate run within the schedule (11 samples per fixed view, 25 on the grid). Entries are rounded per-frame counts. Requests count first claims per stripe. Retained hits are requests minus refills. Groups represent compact material work. Extra and single identify the two precision queues. Seam work retains the extra contact stencil.

| View | Requests | Refills | Retained hits | Groups | Extra / single | Seams |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Café | 1,631,503 | 1,400,316 → 1,140,320 | 231,187 → 491,183 | 3,623,646 | 33,645 / 43,005 | 10,511 |
| Demanding | 1,719,371 | 1,503,957 → 1,233,278 | 215,414 → 486,093 | 3,670,754 | 35,399 / 48,370 | 11,344 |
| Street | 1,402,057 | 1,137,840 → 931,809 | 264,217 → 470,248 | 3,526,761 | 109,648 / 169,325 | 8,995 |
| Descent | 1,464,632 | 1,209,791 → 977,952 | 254,841 → 486,680 | 3,632,517 | 40,547 / 54,530 | 10,566 |
| Terrace | 695,235 | 360,295 → 259,000 | 334,940 → 436,235 | 2,990,060 | 17,596 / 10,809 | 4,298 |
| 125 poses | 1,241,779 | 989,743 → 1,035,747 | 252,036 → 206,032 | 3,332,382 | 79,809 / 105,187 | 11,350 |

The demanding view gained 270,679 retained hits per frame. The moving grid **lost** 46,004 hits, yet became faster because each fill and gather cost less. First claims, material groups and precision coverage remained intact. No sampled stripe reported missing requests. Peak selected grid refills were 165,754 against 196,608 slots in the refill queue. This evidence supports the measured schedules only.

### Slow frames and empty views

The longer replay contained a genuine stall. [Motion records](../../../logs/pre_editor/unified-showcase/stage3b/study/motion.csv) show empty frames at 11,427–11,433, retirement of 181,671,072 bytes and 2,148 handles, then re-admission at 11,435. The following interval was 163.59 ms in the live trace. The paired replay still contained 229.21 and 162.93 ms outliers. Both figures above predate the lifetime correction.

[Frame submission](../../../GEngine/src/Renderer/FrameSubmission.cpp) now retains an already admitted generation across a fully empty frustum only when both geometry lists are empty, replay inputs, resource identity, size and samples match and headroom still fits. The frame skips compact work. New visibility starts with a fresh clear. Actual scene retirement and loss of eligibility still release the resources. In the preserved review build a drag and vertical move from an [empty view](../../../logs/pre_editor/unified-showcase/stage3b/review/emptyView.png) back into [geometry](../../../logs/pre_editor/unified-showcase/stage3b/review/liftMotion.png) produced [241 intervals](../../../logs/pre_editor/unified-showcase/stage3b/review/liftMotion-whole.json), worst 23.44 ms, with [no retirement during the crossing](../../../logs/pre_editor/unified-showcase/stage3b/review/liftMotion.log). This was a focused input check on a different path. It does not replace the earlier worst-frame history.

A 160.73 ms Editor interval also occurred in a café timestamp window. It is retained in the timing record and excluded from the separately scheduled unprofiled rows. The recorded flight had seven slow intervals. Occasional stalls and 30 FPS tail misses remain possible.

## Selected implementation

### Verified field and memory

The [list packer](../../../GEngine/src/Renderer/IncidentLists.inl) runs in the existing preparation worker after VDC3 validation, for eligible data in a project preferring compact rendering. It preserves the disk format, project pins, site order and file identity. Exact byte comparison shares duplicate lists. For an eligible list, two bytes can refer to a complete span of 4–11 literal bytes within the preceding 1,023 bytes. References cannot nest. Reserved input tokens keep their literal representation. The free byte alongside the signed moment stores the exact encoded length. A terminal prefix per patch avoids reading through gaps between patches. Unsupported layouts retain the ordinary reader.

[Preparation and upload](../../../GEngine/src/Renderer/HighFidelityLighting.inl) and [rollback](../../../GEngine/src/Project/SceneDocumentResources.cpp) account for actual device bytes, including reuse. The [field shader](../../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag) handles both representations. The [independent comparison](../../../logs/pre_editor/unified-showcase/stage3b/lossless.log) decoded 27,514,010 sites and 8,036,061 columns, checking ordered contributions, indirect RGB, moments, visibility and tints. It found 19,839,874 shared site lists. The field went from 2,073,651,532 bytes through 1,848,865,128 at the entry gate to **1,502,263,840 bytes**, saving 544.92 MiB. The standalone encode took 8.17 seconds. It is CPU work on the opening path. Its incremental effect on a complete open was not isolated.

### Eight incident sectors and current shading

[Compact lighting](../../../GEngine/include/GEngine/Assets/Shaders/compact_lighting.comp) keeps six azimuthal and two high sectors. It accumulates RGB power and energy-weighted directional moments including partial caps. Integer sector selection produces the existing one-hot assignment. The fill reads a bounded two-word window of the packed list, preserving tint and emission order. Adjacent sectors share a gather. Decoding uses the exact power-of-two RGB9E5 scale. The original logarithmic encoder, order of taps and four-tap base plus optional contact stencil remain intact.

- **Lookup.** The original 786,432 entries must serve 1.72 million first claims in a demanding frame. At stripe width 96, 20 stripes receive 26,214 independent first choices each. Eight positions remain unused. A shared 262,144-slot spill pool handles collisions with an odd stride and at most 39 probes. Hashes locate candidates. The full site key and live resource generation govern validity. Claims clear each stripe. Only completed camera-independent terms persist.
- **Work distribution.** Subgroup ballot, election and prefix counts reserve a contiguous job range. Stripe ownership and the key test avoid redoing valid fills. The winning slots stay with the contact stencil. The existing finite path remains available for missing work or overflow. No extra synchronization phase, subgroup size assumption or measured occupancy claim is needed.
- **Material response.** View, position, normal, roughness, Fresnel and GGX are evaluated with current inputs. The existing risk blend, 16-edge finite aperture, horizon clipping, contact handling, colored visibility and sample-specific highlights remain. There is no previous-frame shaded-color reuse. The material shader, probe blending, four-view planar budget, 32 local probes at edge 80 with five levels, masked replay and shadow filters remain in place. The budget does not imply four active planes in every view.

### Alternatives assessed

Short trials used complete Editor intervals in milliseconds. They span different temperatures and several changes build on earlier ones. They guide selection. The matched schedules above quantify the combined effect.

| Test | Café | Demanding | 125 poses | Heavy clock MHz |
| --- | ---: | ---: | ---: | ---: |
| [Bounded VDC3 reads](../../../logs/pre_editor/unified-showcase/stage3b/study/series6/editor.json) | 31.31 | 32.32 | 30.04 | 1453 |
| [Paired gathers](../../../logs/pre_editor/unified-showcase/stage3b/study/series8/editor.json) | 31.80 | 32.96 | 31.02 | 1353 |
| [List length bins](../../../logs/pre_editor/unified-showcase/stage3b/study/series9/editor.json) | 32.59 | 33.79 | 31.68 | 1365 |
| [Four lanes per fill](../../../logs/pre_editor/unified-showcase/stage3b/study/series10/editor.json) | 33.56 | 34.83 | 32.41 | 1377 |
| [Global retention](../../../logs/pre_editor/unified-showcase/stage3b/study/series11/editor.json) | 34.08 | 35.14 | 31.36 | 1410 |
| [Separate one-tap work](../../../logs/pre_editor/unified-showcase/stage3b/study/series14/editor.json) | 31.80 | 32.86 | 30.60 | 1406 |
| [Visible cap shortcut](../../../logs/pre_editor/unified-showcase/stage3b/study/series19/editor.json) | 32.03 | 33.12 | 30.96 | 1365 |
| [Alternate power encoder](../../../logs/pre_editor/unified-showcase/stage3b/study/series20/editor.json) | 31.35 | 32.39 | 30.29 | 1324 |
| [Integer direction, original power encoder](../../../logs/pre_editor/unified-showcase/stage3b/study/series22/editor.json) | 30.58 | 31.65 | 29.64 | 1384 |

List binning, parallelizing a single fill across four lanes, global retention and extra subdivision did not yield a consistent full-frame advantage. Skipping horizon clipping for an entirely visible cap also failed to improve the demanding view. The alternate encoder changed [ten pixels by one level](../../../logs/pre_editor/unified-showcase/stage3b/study/series21/visual0-diff.json) across the comparison set and was rejected. Failed shader reloads remain in the [trial logs](../../../logs/pre_editor/unified-showcase/stage3b/reloaded/). Timing a previous program after a failed reload cannot establish a candidate result. Only the selected path ships.

Precise work still costs 6.58 ms on Street and 4.92 ms on Descent, slightly higher than the controls. The main savings are in filling and gathering the existing representation. No global change to refinement thresholds was justified.

### Rendering references and scope

- [PBRT 4e on light sampling](https://www.pbr-book.org/4ed/Light_Sources/Light_Sampling) and the [Lightcuts paper](https://www.cs.cornell.edu/~kb/publications/SIG05lightcuts.pdf) informed the hierarchy assessment. This field already stores sparse visibility for 132 emitters. A tree would need useful conservative bounds on material response and colored angular contributions, including grazing highlights. No such bound was demonstrated for this representation. No tree was added.
- [Heitz and colleagues on LTCs](https://eheitzresearch.wordpress.com/415-2/) and their [reference implementation](https://github.com/selfshadow/ltc_code) describe transformed integration over polygonal lights. A fit to the emitter alone does not encode this field's partially visible apertures, signed moments and directional tint. The finite shortcut trial above tested clipping cost. It did not benchmark an LTC approximation.
- [PBRT microfacet theory](https://www.pbr-book.org/4ed/Reflection_Models/Roughness_Using_Microfacet_Theory), [Filament shading](https://google.github.io/filament/main/filament.html) and its [BRDF implementation](https://raw.githubusercontent.com/google/filament/main/shaders/src/surface_brdf.fs) informed the separation of incident data from view-dependent shading.
- [GPU Gems 2, chapter 35](https://developer.nvidia.com/gpugems/gpugems2/part-iv-general-purpose-computation-gpus-primer/chapter-35-gpu-program-optimization) and the [Ampere tuning guide](https://docs.nvidia.com/cuda/ampere-tuning-guide/index.html) motivated reducing repeated work and testing lane organization. The [OpenGL subgroup specification](https://raw.githubusercontent.com/KhronosGroup/OpenGL-Registry/main/extensions/KHR/KHR_shader_subgroup.txt) and [memory barrier reference](https://raw.githubusercontent.com/KhronosGroup/OpenGL-Refpages/main/gl4/glMemoryBarrier.xml) govern synchronization. The [Cookbook GPU culling example](https://github.com/PacktPublishing/3D-Graphics-Rendering-Cookbook/blob/515a3c0191329f709562af8c5f36a713c9567ab0/Chapter10/GL02_CullingGPU/src/main.cpp#L187-L195) illustrates dispatch and the dependency before consumption. The [Real-Time Rendering 4e public contents](https://www.realtimerendering.com/Real-Time_Rendering_4th-TOC_Preface_Intro_Bib_Index.pdf) supplied chapter context on pipeline optimization and efficient shading. The commercial book references are limited to public material and examples.

## Visual fidelity and returns

The [shipping shader comparison](../../../logs/pre_editor/unified-showcase/stage3b/study/series30/visual0-diff.json) matched camera, depth and every RGBA byte at all 24 Night poses against the post-entry control. The [nine overlapping archived Stage 3A views](../../../logs/pre_editor/unified-showcase/stage3b/study/series30/published-diff.json) also matched exactly. Returning to the opening pose reproduced its pixels. The immutable six-pass reference was preserved. These are comparisons to the accepted real-time path, with no new six-pass qualification.

[Opening café](../../../logs/pre_editor/unified-showcase/stage3b/study/series30/view-0.png) · [Demanding](../../../logs/pre_editor/unified-showcase/stage3b/study/series30/view-40.png) · [Street](../../../logs/pre_editor/unified-showcase/stage3b/study/series30/view-21.png) · [Descent](../../../logs/pre_editor/unified-showcase/stage3b/study/series30/view-41.png) · [Terrace](../../../logs/pre_editor/unified-showcase/stage3b/study/series30/view-22.png) · [Metal](../../../logs/pre_editor/unified-showcase/stage3b/study/series30/view-23.png) · [Scooter](../../../logs/pre_editor/unified-showcase/stage3b/study/series30/view-24.png) · [Glazing](../../../logs/pre_editor/unified-showcase/stage3b/study/series30/view-25.png) · [Pan left](../../../logs/pre_editor/unified-showcase/stage3b/study/series30/view-28.png) · [Pan right](../../../logs/pre_editor/unified-showcase/stage3b/study/series30/view-29.png) · [Flowers](../../../logs/pre_editor/unified-showcase/stage3b/study/series30/view-30.png)

At fixed exposure, [51 observations](../../../logs/pre_editor/unified-showcase/stage3b/study/series30/world-samples.json) tracked six world points by reprojection. Samples used an 11 × 11 display neighborhood and relative depth error at most 0.006. The following values are display luma codes. Material, visibility, specular and reflected contributions are combined.

| Surface | Samples | Range | Return |
| --- | ---: | ---: | ---: |
| Pavers | 8 | 68.28–70.24 | 69.44 |
| Wall | 8 | 44.29–47.95 | 47.95 |
| Door | 9 | 31.33–31.59 | 31.59 |
| Awning | 9 | 29.44–30.20 | 29.48 |
| Scooter | 9 | 51.19–52.45 | 51.50 |
| Glazing | 8 | 18.91–22.49 | 19.33 |

Glazing varied with direction and returned to the original 19.33. Matching complete shaded frames at each pose preserves the control's response, including its normal view dependence. The samples and motion showed no new bright streak, contact loss, flicker, disappearing reflection or frozen shading. They do not isolate diffuse and indirect terms or cover every possible view.

### Other Showcase scenes

These are fixed-exposure observations over the moving grid in the Release measurement build. No measured interval in these final windows exceeded 33.33 ms. All four also opened through the preserved review Editor. The [switching record](SCENE_SWITCHING_REMEDIATION.md) links their actual windows.

| Scene | EV | N | FPS | P95 | P99 | Worst | Used / free MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Bistro Day](../../../logs/pre_editor/unified-showcase/stage3b/study/series32/editor.json) | 0.5 | 250 | 60.00 | 17.23 | 18.27 | 19.88 | 6,043 / 1,975 |
| [Sponza](../../../logs/pre_editor/unified-showcase/stage3b/study/series33/editor.json) | 1.75 | 125 | 60.00 | 17.41 | 17.62 | 17.88 | 6,163 / 1,855 |
| [Sun Temple](../../../logs/pre_editor/unified-showcase/stage3b/study/series34/editor.json) | 0 | 125 | 60.02 | 17.44 | 17.57 | 17.61 | 4,409 / 3,609 |
| [Warehouse](../../../logs/pre_editor/unified-showcase/stage3b/study/series36/editor.json) | 0 | 125 | 60.03 | 17.32 | 17.51 | 17.64 | 2,057 / 5,961 |

- Five world anchors across three views per scene reproduced the archived mean RGB values at the recorded 0.01 precision. See [Day](../../../logs/pre_editor/unified-showcase/stage3b/study/series32/world-samples.json), [Sponza](../../../logs/pre_editor/unified-showcase/stage3b/study/series33/world-samples.json), [Temple](../../../logs/pre_editor/unified-showcase/stage3b/study/series34/world-samples.json) and [Warehouse](../../../logs/pre_editor/unified-showcase/stage3b/study/series36/world-samples.json). Returns use the matching opening pose. Day's archived slot 8 uses a different pose, so the comparison maps the returned view to slot 0.
- [Day](../../../logs/pre_editor/unified-showcase/stage3b/study/series32/pose-matched.json) matched exactly. [Sponza](../../../logs/pre_editor/unified-showcase/stage3b/study/series33/pose-matched.json) peaked at one code. [Warehouse](../../../logs/pre_editor/unified-showcase/stage3b/study/series36/pose-matched.json) peaked at 12. Each matched camera and depth. The opening and return images agreed within each scene. An [earlier Day run](../../../logs/pre_editor/unified-showcase/stage3b/study/series3/day.json) had an isolated 543.93 ms grid interval of undetermined cause. The 250-interval repeat did not reproduce it.
- [Sun Temple](../../../logs/pre_editor/unified-showcase/stage3b/study/series34/pose-matched.json) showed two isolated differences above four levels in the second pose. The follow-up below examines these separately.

### Sun Temple follow-up

**The evidence favors existing edge variability.** No regression in the Stage 3B lighting path was found. The [focused comparison](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/temple.json) uses the existing native EV 0 captures. View-projection matrices and single-sample picking depth matched. The second-pose controls differed from the first Stage 3B capture at 12 of 2,073,600 pixels. Ten differed by a single level. At (1836, 96) and (1880, 39) the peak RGB changes were 11 and 195 levels. Both are isolated in their 5 × 5 neighborhoods. The larger change lies next to a foreground and clear-depth boundary. Coordinates start at the upper left.

The pre-3B control and final opening-to-return pairs already varied at (399, 1052) and (353, 1079). A same-binary Stage 3B repeat reproduced both earlier RGB changes at those exact locations. At the second pose, both flagged pixels retained their respective values in the two older captures and the two newer captures. The two newer runs also varied at three other pixels by up to 26 levels. This demonstrates pre-existing variability elsewhere. It does not identify the cause of either flagged sample.

Sun Temple binds the unchanged version 2 `Delivery.gehf` with 1,040 static draws. The new upload packer requires version 4. The [shader selection](../../../GEngine/src/Renderer/SceneRenderResources.cpp) enables `GENGINE_MESH_LIGHTS` only for the emissive surface layouts. Excluding that inactive block, the fragment shader source matches the accepted shader exactly after line-ending normalization. [Frame submission](../../../GEngine/src/Renderer/FrameSubmission.cpp) also excludes Sun Temple from the compact cache and its new empty-view behavior. No renderer change or lighting regeneration was made for this check.

These focused checks leave the existing AA options, shadow filters, masked replay and [Contact Hardening qualification](CONTACT_HARDENING_PERFORMANCE_REMEDIATION.md) in force. No full shadow or AA matrix was repeated.

## Thermal behavior, residency and margins

- **Matched windows.** Both sets ran at 100% reported GPU utilization and 86–87 °C. Clock ranges were 1,335–1,425 and 1,320–1,440 MHz. Per-window mean power ranged from 79.37–84.21 W and 81.24–84.65 W respectively. The demanding view averaged 1,413 → 1,349 MHz. The faster candidate did not benefit from higher clocks there. Managed bytes stayed at 5,988,658,382 with 6,650 MiB peak board usage and 1,368 MiB minimum free in the pair.
- **Preserved review build.** The opening hold averaged 1,469 MHz and 89.83 W at 79–87 °C. The final hot view averaged 1,372 MHz and 83.32 W at 86–87 °C. The recorded flight averaged 1,474 MHz and 87.2 W at 80–81 °C. These are local conditions on a thermally loaded laptop. No frequency or power overrides were applied.
- **Admission.** Night reported 5,805,217,838 managed bytes at presentation, before the 181,671,072-byte compact allocation. Its 76,185,632 bytes of lighting and 31,961,328 bytes of hybrid reflections are subsets. Including both 64 MiB margins requires 315,888,800 bytes above the 1,024 MiB reserve. The [admission log](../../../logs/pre_editor/unified-showcase/stage3b/review/night2.log) recorded 416,567,296 bytes on direct opening and 342,953,984 on each subsequent Night. The last two admissions had only 25.81 MiB extra. Higher external GPU pressure can still prevent admission.
- **Observed memory.** [Board samples](../../../logs/pre_editor/unified-showcase/stage3b/review/sensors/memory.csv) at approximately 100 ms intervals reached 6,864 MiB used and 1,154 MiB free in the final sequence. Across the full monitored review the extremes were 6,875 and 1,143 MiB. The two margins are tested at admission. Available memory can subsequently move below 1,152 MiB. The monitored floor stayed above the 1,024 MiB reserve. Board memory includes the desktop and other processes.
- **Host pressure.** [Host samples](../../../logs/pre_editor/unified-showcase/stage3b/review/sensors/room.csv) recorded a 5,088 MiB peak working set and just 270 MiB of available system RAM at the low point. Opening cost and memory pressure remain material. Free space on C stayed above 23 GiB during review, above the 20 GiB floor. No project assets were duplicated, rebaked or moved to external storage.

## Remaining work and boundary

The selected architecture recovered the 30 FPS workload rates. In the demanding view even a hypothetical zero-cost refill leaves **16.48 ms** for preparation, classification, reconstruction and precise evaluation. The 8.5 ms budget requires a further change spanning these costs. Potential directions are reducing first claims through provably equivalent surface groups, reducing incident reconstruction bandwidth and deriving a conservative finite-light error bound for difficult materials. The grid's reduced retention and the small admission margin argue against simply increasing cache size. These are unmeasured alternatives.

The Owner accepted Stage 3B for continued development and authorized an integrated checkpoint after focused remediation. The [decisions](ARCHITECTURE_DECISIONS.md), [plan](ARCHITECTURE_PLAN.md), [progress](PROGRESS_REPORT.md) and [objectives](OBJECTIVES.md) retain the outstanding requirements. The accepted Stage 3A checkpoint, original reference and prior evidence remain intact. Stage 3C is unstarted. Phase 43 remains **REJECTED & UNPUBLISHED**.
