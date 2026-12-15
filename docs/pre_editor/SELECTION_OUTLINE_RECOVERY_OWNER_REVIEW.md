# Selection outline recovery and resource stability

**Private Release candidate · 14 December 2026 · Owner acceptance pending**

The rejected Editor lost both outlines when I maximized its window. The new Editor showed the lion and the decal in that same window, through free-camera turns, repeated picks and viewport maximize and restore. It composited **15,294 consecutive selection frames** with no headroom warning. Peak board use fell from **7,247 to 6,898 MiB**. Sponza kept its 64 MiB lighting ceiling, physical 1920 × 1080 target, four scene samples and five 4096 shadow layers.

**Five of eight strict Recovery timing windows passed.** Moving Frontage and both Terrace windows missed. Moving Terrace regressed further. All eight met the preferred absolute targets. Native HDR matched exactly. Five native decal display pixels and the scaled client presentation differ.

| What to inspect | Rejected Stability | Recovery candidate |
| --- | --- | --- |
| Lion carving | [Properties only](../../logs/pre_editor/selection-outline/baseline/snap2.png) | [Outline and Properties](../../logs/pre_editor/selection-outline/navigation/snap2.png) |
| First-floor decal | [Properties only](../../logs/pre_editor/selection-outline/baseline/snap4.png) | [Outline and Properties](../../logs/pre_editor/selection-outline/navigation/snap4.png) |
| Viewport maximized | [No outline](../../logs/pre_editor/selection-outline/baseline/snap6.png) | [Expanded](../../logs/pre_editor/selection-outline/navigation/snap13.png) · [After turning](../../logs/pre_editor/selection-outline/navigation/snap14.png) · [Restored](../../logs/pre_editor/selection-outline/navigation/snap15.png) |

## Open the candidate

From the worktree root, run `python -B docs/pre_editor/selection_outline/open_candidate.py --site replay`. Maximize the Windows client, click the lion in the recess and then the decal on the wall to its lower left. Turn the camera with the right mouse button, switch picks and expand and restore the viewport. Use `--site owner` for the last saved Owner camera or `--check` to verify the private package without launching.

The [launcher](selection_outline/open_candidate.py) uses the [verified supplement](selection_outline/candidate.json), the original scene and lighting assets, and a separate project and profile under `runtime/tmp/outline`. The [ordinary executable](../../logs/pre_editor/selection-outline/release.json) begins `e3afcc1d`. The installed Editor, the rejected Stability binary and the older launchers are unchanged. Opening one of those will not exercise this fix. The package passed the launcher's verification path. The measured visits ran the same executable directly through the visit harness.

## Where the memory went

The [Owner log](../../logs/pre_editor/selection-outline/owner/GEngine.log) places the warning 60 seconds after the 401 static draws bound. It has no input trace. I kept the saved layout and settings, used the archived replay camera and reproduced the warning in the original ordinary executable `58a48a3e`. This reproduces the failure mode without assuming the Owner's exact mouse path.

* The [failed replay](../../logs/pre_editor/selection-outline/baseline/GEngine.log) opened at 1280 × 810. I maximized to 2560 × 1360 **before the first pick**. Picking and Properties worked. Both outlines were missing through a turn and panel expansion. Restoring the Windows window brought the [same pick back](../../logs/pre_editor/selection-outline/baseline/snap7.png) without another click. All 2,836 composite frames in that visit came after restoration. A clean exit or a nonzero visit total alone would have missed the failure.
* At first maximize, both runs had **6,379,988,388 managed bytes**. The [unchanged budget code](stability/source/GEngine/src/Core/GpuMemoryBudget.cpp) reserves one eighth of 8 GiB when static lighting exceeds 32 MiB. Logical room was 1,083.57 MiB. The selection planner also takes the smaller of this and current driver availability after the same reserve, clamped to zero. The old window left only **828.24 MiB free before subtracting 1,024 MiB**. Even a one-row request could not pass. The planner stopped before a charge, so zero ledger refusals did not mean success. There was no warm selection storage to reclaim.
* The old native window requested 16× multisampling and depth/stencil for the whole client. The standalone Editor draws the scene into its own multisampled attachments and hands an already resolved texture to ImGui. Resizing the client changed presentation memory while the scene attachments stayed fixed. The old request does not establish the exact driver allocation. The before/after readings below were taken before either run allocated selection storage.

| Same replay, same physical scene | [Stability trace](../../logs/pre_editor/selection-outline/baseline/opening.csv) | [Recovery trace](../../logs/pre_editor/selection-outline/navigation/opening.csv) |
| --- | ---: | ---: |
| NVX free at first maximize | 848,116 KiB | 1,286,612 KiB |
| NVX free with expanded viewport | 810,548 KiB | 1,201,860 KiB |
| Color, depth and picking storage identifiers throughout | 37, 38, 39, 36 | 37, 38, 39, 36 |
| Peak managed memory | 6,161.36 MiB | 6,127.15 MiB |
| Peak board use including desktop | 7,247 MiB | 6,898 MiB |
| Managed bytes at exit | 0 | 0 |

The [new log](../../logs/pre_editor/selection-outline/navigation/GEngine.log) confirms zero sample buffers on the composition window. The scene remains 4×. The first maximize had 428.22 MiB more reported driver availability. At actual admission the common workspace saw 183.36 MiB of room and the projection saw 158.44 MiB. Neither lighting nor the global reserve gave up space. The map uses 65,915,596 bytes including 7,340,032 for exterior visibility. The bind message counts the remaining 58,575,564. Board, WDDM, NVX and renderer counts overlap and should be read separately.

## What changed

The [Release build](../../logs/pre_editor/selection-outline/release-build.json) used the private Stability source mirror. The [four-file patch](../../logs/pre_editor/selection-outline/source.patch) has two parts.

1. [Window properties](selection_outline/source/GEngine/include/GEngine/Core/Window.h), [SDL setup](selection_outline/source/GEngine/src/Windows/SDLWindow.cpp) and [Editor startup](selection_outline/source/GEngineEditor/src/main.cpp) request a single-sample, color-only presentation window for this Editor. Other clients keep the normal depth, stencil and multisample requests. The explicit settings prevent SDL attributes from carrying across window types.
2. [Frame submission](selection_outline/source/GEngine/src/Renderer/FrameSubmission.cpp) keeps the eight shader variants but replaces their eight independent image caches with one workspace per view. It acquires full physical width on the first visible selection. Solids use existing scene stencil coverage. A stencil texture view aliases the copied depth/stencil store. Only non-depth-writing paths need the additional projected mask. A full-width band handles small and large projected bounds without growing for each new object. Empty views allocate nothing. A small first pick can therefore cost more than the former tightly cropped lion alone.

At 1080p and four samples, the 344-row common band costs 21,145,680 bytes. That includes a depth copy, full-precision RGBA coverage and one occupancy byte per 8 × 8 tile. The optional two-channel multisample projection adds 21,135,360 bytes. Together they use **40.32 MiB**, down **46.0%** from the previous successful lion plus decal pair at 74.68 MiB. The prior unsplit projection alone needed 126.59 MiB. A 48 MiB sizing preference leaves space in the estimate for separate owner boundaries and ID images. Those images are acquired only when needed. It is neither a reserved pool nor extra admission credit. The minimum valid filter neighborhood and the real charge still govern. The separate owner lookup retains its existing submission accounting.

The displayed overlay shares scene depth. Sampling that same attached renderbuffer directly would be unsafe. A band copies depth and, for solid visibility, stencil. Projection uses a color-only mask with MAX blending. The original depth comparisons, alpha coverage, picking IDs, sample pattern, outline width and precision remain. Neighbor bands overlap for the filter radius, including three steps when testing nearer selected layers. Each output row is written once. Only compatible, unsplit solid coverage can reuse its pixels.

New attachments are built with prior owners charged and published together after success. Failure releases temporary owners. A compatible warm request skips growth checks. Deselecting retains the bounded images. A wider target, different sample count or depth format retires incompatible storage on use. Closing the view releases its owners. The former all-slot eviction and blocking GPU finish on refusal are gone. No credits are taken for pending driver retirement. Real driver and framebuffer errors still propagate. Exceptional lack of space defers the affected outline with a 250 ms retry while preserving picking and compatible stores.

## What was visible

The [ordinary actions](../../logs/pre_editor/selection-outline/navigation/actions.csv) span 100.19 seconds, with four right-button turns captured in motion, two further turns, 17 ordinary click actions including panel controls, two Windows maximize/restore cycles and an additional modified click. First presentation to exit was **111.48 seconds**. Properties identified `lionhead` and `decals_1st_floor`. The lion silhouette stopped at the floor and left the foreground lamp clear. The decal followed the arch and cutout wall detail, leaving the lion clear. The modified click showed a single owner, so it does not verify the distinct-owner path.

[Lion turning left](../../logs/pre_editor/selection-outline/navigation/pan1-0.png) · [Right](../../logs/pre_editor/selection-outline/navigation/pan1-2.png) · [Decal in motion](../../logs/pre_editor/selection-outline/navigation/pan2-0.png) · [Opposite direction](../../logs/pre_editor/selection-outline/navigation/pan2-2.png) · [Expanded in motion](../../logs/pre_editor/selection-outline/navigation/pan3-2.png) · [Late pick](../../logs/pre_editor/selection-outline/navigation/snap24.png) · [Last restore](../../logs/pre_editor/selection-outline/navigation/snap25.png)

The [capture measurements](../../logs/pre_editor/selection-outline/evidence.json) count a conservative gold core inside the scene, excluding toolbars and the focus border. The two failed picks and empty control had zero. The large-window lion had **2,394 pixels across all 551 rows** of its measured height. The decal had **12,288 pixels**. Each of the eight in-motion captures retained visible gold. The first lion, reselected lion and lion after re-maximizing matched across the entire client. These checks complement visual inspection. They do not infer correct occlusion from a color count.

### Scene quality and presentation

One [matched observer pair](selection_outline/native.py) read the native textures before ImGui scaling at the smaller window size, where Stability could actually draw an outline. Both observers were separate from the scored Release. [Native hashes and counts](../../logs/pre_editor/selection-outline/native.json) show identical RGBA16F HDR for all three selection states and identical 1920 × 1080 display bytes for empty and lion. The lion changed 15,367 display pixels against empty in both builds.

The decal changed 56,042 pixels before and 56,044 after. Five pixels differed between builds. Their bottom-origin rows were 711, 884, 885, 954 and 999. None falls on a write split for the 344-row full-height replay with either the 9- or 27-row reach. Two become bright gold, with a maximum channel delta of 207. No continuous seam appeared. The precise cause of the five edge differences is unresolved. The [scaled client before](../../logs/pre_editor/selection-outline/nativebefore/snap1.png) and [after](../../logs/pre_editor/selection-outline/nativeafter/snap1.png) also differ because the final window no longer multisamples the UI and scaled texture. Text and thin edges look sharper. Pixel identity applies only to the native comparisons reported above.

## Sustained use and selection cost

The [board trace](../../logs/pre_editor/selection-outline/navigation/board.csv) has 257 samples. During the second maximized interval, 151 settled samples ranged from 6,855 to 6,883 MiB. The last 30 seconds before restore had a median of 6,855 MiB. The peak left 270 MiB below the 7,168 MiB working limit. [Managed storage](../../logs/pre_editor/selection-outline/navigation/gpu-memory.csv) grew twice for selection and then stayed reusable. The small later increase is consistent with thumbnail activity. One lighting bind, stable viewport identifiers, no refusals and zero live bytes at shutdown give no indication of accumulating selection generations in this visit.

The [pass records](../../logs/pre_editor/selection-outline/navigation/passes-1.csv) cover 8,587 three-band frames and 6,707 four-band frames. Costs below include `selection-total` plus the external solid stencil stamp when present. Projected masks are already inside that timer. CPU and GPU durations overlap. They exclude admission, scene draws, picking and presentation. Two closing GPU queries were abandoned and omitted. Values are median / P95 / P99 in ms.

| Path | CPU samples | CPU ms | GPU samples | GPU ms |
| --- | ---: | --- | ---: | --- |
| Shared visibility | 12,477 | 0.225 / 0.333 / 0.440 | 12,475 | 0.543 / 1.574 / 1.653 |
| Projected mask | 2,817 | 0.294 / 0.390 / 0.473 | 2,817 | 2.442 / 2.945 / 5.539 |
| All selection frames | 15,294 | 0.238 / 0.353 / 0.455 | 15,292 | 1.386 / 2.602 / 2.883 |

Peak selection GPU time was 6.089 ms. The [previous successful small-window visit](../../logs/pre_editor/stability/navigation/passes-1.csv) used up to 14 bands and had a 6.629 ms selection GPU P95 with the same reduction. Different poses, display scales and selection mixes preclude a controlled speedup claim. A cold small solid now takes more band passes. Projection remains the more expensive path.

### Exceptional pressure

A [separate test link](selection_outline/pressure.py) denied exactly the 21,135,360-byte projection charge after its successful estimate and reported zero new space for 6.5 seconds. [Properties during denial](../../logs/pre_editor/selection-outline/exceptional/snap2.png) still identified the decal. The [lion during the hold](../../logs/pre_editor/selection-outline/exceptional/snap3.png) matched the ordinary lion screenshot byte for byte. Returning to the [denied decal](../../logs/pre_editor/selection-outline/exceptional/snap4.png) and waiting produced the [ordinary decal image](../../logs/pre_editor/selection-outline/exceptional/snap5.png) without a further click. The [log](../../logs/pre_editor/selection-outline/exceptional/GEngine.log) and [ledger](../../logs/pre_editor/selection-outline/exceptional/gpu-memory.csv) show one refusal, two successful stores and zero live bytes on exit.

While this test link was loading, the timing reducer temporarily selected the frozen Sponza measurement scene in the private copy. The test had already deserialized the review scene. The reducer restored its bytes before first presentation and before any test input. The [test run](../../logs/pre_editor/selection-outline/exceptional/run.json) has matching initial and final hashes. The ordinary visits and the paired native readbacks ran separately. No test injection or observer is in the candidate.

## Submission tails

One ordinary Release visit per scene used the [inherited collector and reducer](selection_outline/cost.py), matched scene, project, shader, seed, preferences, display and draw configuration against Stability, and retained both 2,000-interval windows. The frozen timing protocol uses automatic lighting admission, which chose a 256 MiB ceiling on this GPU. Sponza still bound exactly the same 65,915,596-byte map. The failure, navigation, native and refusal visits explicitly requested **64 MiB**. The two sets answer different questions.

The [original Recovery limits](bistro_performance/cost.json) allow 5% FPS loss, P95 growth of the greater of 0.2 ms or 5%, and P99 growth of the greater of 0.5 ms or 5%. Values are submission FPS / P95 ms / P99 ms. Decisions use unrounded values. The separate preferred limits are 60 FPS, 16.67 ms P95 and 20 ms P99. ETW presentation mapping remains unqualified, so these numbers establish neither scanout nor displayed FPS.

| Scene and window | Recovery | Rejected Stability | This candidate | Strict |
| --- | ---: | ---: | ---: | --- |
| [Atrium](../../logs/pre_editor/selection-outline/cost/sponza.json) parked | 123.07 / 9.1203 / 9.4539 | 125.22 / 9.0414 / 9.3438 | 129.69 / 8.5860 / 8.9136 | PASS |
| Atrium moving | 116.22 / 9.6524 / 10.1180 | 123.61 / 9.1477 / 9.4734 | 122.08 / 9.2809 / 9.6630 | PASS |
| [Frontage](../../logs/pre_editor/selection-outline/cost/frontage.json) parked | 117.61 / 9.6714 / 10.5174 | 124.03 / 8.9018 / 9.6678 | 123.10 / 8.9923 / 9.6501 | PASS |
| Frontage moving | 115.16 / 9.6187 / 10.5666 | 113.77 / 10.5798 / 13.8175 | 117.35 / 10.0801 / 11.6146 | FAIL P99 |
| [Terrace](../../logs/pre_editor/selection-outline/cost/terrace.json) parked | 114.64 / 10.0370 / 10.7681 | 109.54 / 10.8603 / 11.7208 | 112.92 / 10.4787 / 11.3085 | FAIL P99 |
| Terrace moving | 106.92 / 11.3642 / 12.2568 | 104.02 / 11.8948 / 13.1556 | 102.40 / 12.0268 / 14.7256 | FAIL P95, P99 |
| [Warehouse](../../logs/pre_editor/selection-outline/cost/warehouse.json) parked | 294.21 / 3.9903 / 4.2584 | 293.61 / 4.0224 / 4.3177 | 317.34 / 4.1228 / 4.3825 | PASS |
| Warehouse moving | 290.44 / 4.1978 / 4.8936 | 290.05 / 4.5046 / 5.0083 | 312.40 / 4.1356 / 4.4700 | PASS |

The [trace reduction](selection_outline/tails.py) counts intervals above the same historical ceiling. Counts below run from Recovery through Stability to the new candidate. No visit was repeated to replace a miss.

* [Moving Frontage](../../logs/pre_editor/selection-outline/tails/frontage.json) exceeded 11.09493 ms 9 → 64 → 31 times. The longest run shortened from six to four. For the candidate, the median time from one submission stop to the first same-thread event 178 rose from 7.372 ms in ordinary intervals to 10.500 ms in slow intervals. The remaining part rose from 0.833 to 1.237 ms.
* [Terrace](../../logs/pre_editor/selection-outline/tails/terrace.json) parked had 10 → 43 → 21 intervals above 11.306505 ms. P99 missed by 0.001995 ms. Moving had 7 → 29 → 47 above 12.86964 ms. The longest burst grew from two to seven. Median time before event 178 rose from 8.268 to 12.298 ms and the remainder from 1.000 to 2.016 ms. The single worst interval was **45.1405 ms**, with 42.8544 ms before event 178. It was separate from the seven-interval burst.
* [Moving Warehouse](../../logs/pre_editor/selection-outline/tails/warehouse.json) had 79 → 112 → 28 intervals above its 4.40769 ms P95 ceiling. All were isolated. This visit passed. The earlier failure remains recorded.

The [clock and memory comparison](../../logs/pre_editor/selection-outline/cluster.json) found 41 Frontage and 48 Terrace motion samples at a constant 4,878.09 MiB local usage, with 2,370.91 MiB of WDDM margin. The closest board sample to the seven-interval Terrace burst showed 1,350 MHz and 100% utilization, 0.66 s before it. The sample nearest the worst interval showed 1,455 MHz and 90%, 0.43 s after it. These coarse readings cannot assign a stall to a particular clock, CPU task, GPU wait or scheduler event. Desktop activity included log and source inspection during collection. The slow intervals predominantly extend the part before event 178. The traces provide no evidence of coincident growth in selection storage.

The [Atrium timing visit](../../logs/pre_editor/selection-outline/tails/sponza.json) peaked at 6,772 MiB board use with at least 893.14 MiB of measured local budget margin. Across the four settled client images the mean absolute RGB difference below the tools was 1.82–2.17 levels out of 255 compared with Stability. These are presentation comparisons. The direct HDR comparison above covers the Sponza replay only.

## Preservation and scope

[Candidate archive](../../logs/pre_editor/selection-outline/candidate.zip) · [Verification record](../../logs/pre_editor/selection-outline/closeout.json) · [Previous review](RENDERING_STABILITY_AND_VISIBILITY_OWNER_REVIEW.md) · [Recovery instructions](scalable_lighting/RECOVERY.md)

The new supplement inherits the unchanged Stability map `0def9b17…`, shader `0c8ffdb6…`, scene `00d4f684…` and earlier visual corrections. Recovery keeps its 5,304 inputs. Index, Local, Resident, Confirmed and Stability keep their own manifests, archives and launchers. No static GI work, rebake or reflection qualification was performed. The trim and ledge residuals, missing upper Entry reflection and separate Kloppenheim preview-card error remain. The latter appeared again in both ordinary opening traces.

The prior review's historical Reflection, Published, Stage 3A, Integrated, Stage 3E, daylight, GI-2 and pilot results and exceptions stand. The four frozen 32-light workloads, six independent shadow owners, 3.5 / 5.0 ms dirty-shadow limits, D0, PERF65-04, OD-11 and Milestone D exit remain unqualified here. Phase 43 stays rejected and unpublished. This is a bounded Release check on one RTX 3070 Laptop GPU. It does not establish behavior for device loss, all multi-owner paths or other hardware.

**Stopped for Owner review.** No production integration, staging, commit, tag, push or publication. The selection candidate remains unaccepted.
