# GPU memory architecture and texture residency

**Owner review pending.** On the RTX 3070 Laptop the ordinary Release candidate frees **917.33 MiB in Sponza** and **21.33 MiB in Bistro** from resident material storage. The result falls short of the exploratory 1–2 GiB range. The candidate retains the 1,024 MiB protection and every mip. Smaller reserves increased admission room and sometimes raised transition peaks. They contributed zero texture savings.

[Manual launcher](gpu_residency/Open-Review.cmd) · [Research and rejected alternatives](gpu_residency/RESEARCH.md) · [Reserve trials](gpu_residency/BUDGET.md) · [Bistro observation and open fidelity requirements](gpu_residency/BISTRO_QUALIFICATION.md) · [Paired measurements](../../logs/pre_editor/gpu-residency/controlStudy.json)

## Release x64 solution correction · 18 December 2026

**Full solution build passed.** Visual Studio 2022 MSBuild built [GEngine.sln](../../GEngine.sln) with the normal Release x64 Build target, including all 12 projects, with zero warnings and zero errors. [Final log](../../logs/pre_editor/gpu-residency/solution/build2.log) · [Build and runtime identities](../../logs/pre_editor/gpu-residency/solution/result.json) · [Corrected RigidBodySimulation](../../bin/Development/Release/RigidBodySimulation/RigidBodySimulation.exe)

The only stale preview caller was the [RBS environment check](../../RigidBodySimulation/tests/EnvironmentProcessingChecks.h). The [Editor inspector](../../GEngineEditor/src/EnvironmentStudio.inl) already passes the caller-owned panorama handle required by [the current interface](../../GEngine/src/Renderer/EnvironmentProcessing.h). RBS now passes its own handle and checks that BRDF inspection leaves it empty. The 128 × 128 readback, zero exposure, mip zero and default framing remain intact.

The [first focused run](../../logs/pre_editor/gpu-residency/solution/reference1/processing.tsv) exposed a second test issue. The receiver probe stopped at the first nested shader guard and produced an unmatched conditional. It now preserves nested feature guards when compiling the installed production receiver. The [final GPU checks](../../logs/pre_editor/gpu-residency/solution/reference2/processing.tsv) matched the archived BRDF bytes, all 14 receiver readings and seven submitted-frame samples for the constant and signed-axis fixtures. Shared LUT binding, cache round-trip and identity rejection, refusal, cancellation and sky retirement passed. The [native smoke](../../logs/pre_editor/gpu-residency/solution/reference2/smoke.json) reached normal scene loading and exited cleanly.

Only test code changed in the C++ tree for this correction. The 12 GPU implementation files retained their candidate hashes. No rendering or memory policy changed. Performance, memory and broader visual results below remain the original measurements. The full campaign was not repeated.

## Manual review on this workstation

1. Close other Editors. From `docs\pre_editor\gpu_residency` run `Open-Review.cmd check`, then double-click [Open-Review.cmd](gpu_residency/Open-Review.cmd) for Sponza. At the fountain inspect stonework, grazing surfaces, shadows and contacts. Pick an object, try Move and cancel. Navigate rapidly, cut to a close surface and return.
2. In Project Assets → Scenes open **Study Bistro**, cancel during loading and check that Sponza is still editable. Retry and return to **Lighting SeriesOwner**. Inspect thin edges, windows, paving, signage and material previews. Close without saving.
3. Use `Open-Review.cmd ground` and `Open-Review.cmd upper` for the bright façade and upper masonry. Append `accepted` to run the verified Owner-accepted pre-integration Editor at the same pose. The `baseline` option refuses to launch unless the exact former installed control is present. Other arguments are `bistro`, `left`, `across`, `sponzastandard`, `sponzabalanced`, `bistrostandard` and `bistrobalanced`. Keep the same exposure and settings on both sides.

The launcher verifies the requested runtime, project and lighting identities, uses an isolated local profile and starts the ordinary Editor with `--project`. It selects no diagnostic, compression or reserve option. Allow time for cold caches. Nothing needs to be installed for review.

## What changed

The loader proves that both alpha planes of a fresh, exclusively owned image pair are unused at **every** level. It stores the two exact scalar channels there using integer operations. RGB color, normal components including Z, sRGB interpretation and independent logical identities are preserved. Matching opaque draws can read the scalars from their existing samples. Other consumers get logical views or a separately charged exact expansion. No material or scene name selects the path. The original representation remains available whenever sharing is ineligible.

Storage is charged once and retained through its last owner. Opening keeps the incumbent until publication. Matching groups transfer together. Cancellation restores the original logical contents in dependency order, with no permanent allowance withheld for restoration. The changes also correct a Windows diagnostic lifetime issue that could suppress the final ledger CSV. No cache format, serialized asset, lighting model or quality preset changed.

## Measured results

The control used for the following measurements was the [integrated Visual Studio Release](RENDERER_PERFORMANCE_SCALABILITY_RELEASE_INTEGRATION.md). The principal runs used High Fidelity at physical 1920 × 1080, 4× MSAA, 16× AF, High shadows and Full texture and geometry detail. The two tables show historical installed control → private candidate. Memory values are MiB. Windows process counters were sampled at roughly 0.32 s intervals and board usage at roughly 0.1 s. Samples can miss short peaks.

| Ordinary Release measurement | Sponza | Bistro |
| --- | ---: | ---: |
| Material storage | 5,034.67 → 4,117.33 | 3,680.17 → 3,658.84 |
| Cold ledger high-water through input | 6,169.59 → 5,252.25 | 5,060.75 → 5,039.42 |
| Cold board peak | 6,772 → 5,850 | 5,724 → 5,703 |
| Process dedicated peak in metered comparison | 6,308.30 → 5,396.59 | 5,308.15 → 5,282.34 |
| Process local peak in that comparison | 6,334.52 → 5,422.80 | 5,334.37 → 5,308.56 |
| Cold private commit peak | 7,817.79 → 6,932.23 | 7,029.33 → 7,033.97 |
| Cold peak working set | 1,296.93 → 1,221.43 | 1,611.91 → 1,570.04 |

Sponza shared 23 groups, Bistro two. This recovers about 0.896 GiB and 0.021 GiB respectively without a matching restoration reservation. Windows dedicated samples decreased by 911.71 and 25.81 MiB respectively. Board and process values include effects beyond the texture payload. The [metered Bistro runs](../../logs/pre_editor/gpu-residency/candidateXMB/summary.json) had different cache warmth and serve as an occupancy comparison only.

| Ordinary Release measurement | Sponza | Bistro |
| --- | ---: | ---: |
| Cold input enabled, s | 65.47 → 67.65 | 85.07 → 65.34 |
| Warm input enabled, s | 20.19 → 18.67 | 25.86 → 21.19 |
| Cold image worker total, s | 63.70 → 65.16 | 46.59 → 42.69 |
| Cold host image admission, s | 2.71 → 1.21 | 1.68 → 0.64 |
| Cold loaded FPS, 600 intervals | 92.53 → 95.61 | 69.24 → 68.71 |
| Cold P95 / P99, ms | 12.27 / 12.51 → 11.45 / 12.23 | 15.65 / 16.40 → 15.84 / 16.65 |
| Warm loaded FPS, 600 intervals | 92.44 → 94.95 | 69.12 → 68.35 |
| Warm P95 / P99, ms | 12.37 / 12.80 → 11.49 / 11.87 | 15.50 / 15.97 → 15.85 / 16.61 |

Cold runs used independent fresh profiles and identical projects. Worker totals overlap. The warm comparisons use [72 base and 72 mip hits](../../logs/pre_editor/gpu-residency/candidateXMS/opening.csv) on both Sponza runs and [174 base and 67 mip hits](../../logs/pre_editor/gpu-residency/candidateXWarmB/opening.csv) on both Bistro runs. Other Bistro samples include 41.89 s on a candidate with 155 base writes and 52.43 s on a control with 27.77 s between scene resources and environment readiness. No general loading speedup is inferred.

Frame-start rates use a settled window ending 30 intervals before close. They do not qualify scanout or presentation. In separate 950-frame High Fidelity observers, opaque GPU / CPU means changed from 10.221 / 0.329 to 9.873 / 0.309 ms in Sponza and from 10.782 / 1.639 to 11.122 / 1.687 ms in Bistro. The latter observation ran at different clocks. A [candidate Bistro outlier](../../logs/pre_editor/gpu-residency/candidateXMB2/summary.json) reached 109.82 ms, including 96.93 ms in Present on frame 7,736. That 600-frame window averaged 61.89 FPS. Its clock fell to a median of 1,290 MHz in the last board samples. Keep the outlier and the [previous pacing obligations](RENDERER_PERFORMANCE_SCALABILITY_OWNER_REVIEW.md) open.

A [four-run Bistro repeat](../../logs/pre_editor/gpu-residency/finalChecks.json) reversed order between pairs. At median 1,380 MHz the candidate versus control ran at 68.71 vs 69.06 FPS, P95 15.61 vs 15.67 and P99 16.65 vs 16.84 ms. At 1,365 MHz it ran at 68.30 vs 69.01, P95 15.69 vs 15.71 and P99 16.37 vs 16.74. No interval exceeded 18.45 ms across those four windows. Treat the roughly 0.5–1.0% lower Bistro rate as a possible small cost. The outlier did not recur in this sample. The differing mip hit counts preclude a matched load-time claim.

### Standard submissions under camera motion

The [ordinary comparison](../../logs/pre_editor/gpu-residency/workspaceChecks.json) reuses the [historical Standard scenes and limits](RENDERER_PERFORMANCE_SCALABILITY_OWNER_REVIEW.md#ordinary-standard-submissions-and-timing-tails). These scenes differ from the showcase. Each cell is submissions/s · P95 / P99 ms. Keep the earlier **UNQUALIFIED_MAPPING** disposition for display timing.

| Window | Installed | Candidate | Recovery minimum rate and maximum tails |
| --- | ---: | ---: | ---: |
| Sponza parked | 146.34 · 7.94 / 8.32 | 151.74 · 7.24 / 7.94 | 116.91 · 9.58 / 9.95 |
| Sponza orbit | 146.43 · 8.07 / 8.38 | 151.67 · 7.38 / 8.00 | 110.41 · 10.14 / 10.62 |
| Bistro parked | 131.84 · 8.71 / 9.68 | 125.80 · 9.50 / 10.33 | 111.73 · 10.15 / 11.04 |
| Bistro orbit | 127.19 · 9.28 / 10.37 | 123.56 · 9.91 / **12.58** | 109.41 · 10.10 / **11.09** |

The initial candidate Bistro orbit missed P99. Both Bistro runs started at 68°C and reached 87°C. The [earlier campaign](../../logs/pre_editor/renderer-perf/rowsNativeB.json) started at 58°C and reached 82°C. Temperature alone does not explain the miss.

The [cooler repeat](../../logs/pre_editor/gpu-residency/cooled.py) started at 60°C for the installed Editor and 59°C for the candidate. Both reached 83°C. Parked submissions were 134.81 → 133.23, P95 8.58 → 8.68 ms and P99 9.28 → 9.26 ms. During motion they were 133.96 → 131.95, P95 8.85 → 9.17 ms and P99 9.57 → 9.73 ms. Both cleared all published numerical limits in these windows.

The [runner](../../logs/pre_editor/gpu-residency/windows_bound.py) uses the earlier preferences, display, 1600 × 960 client, 1080p render size, 4× samples, 16× AF and High shadows, with 120 warm submissions followed by 2,000 intervals per window. The first listener refused the private Editor path before collection. The [private listener copies](../../logs/pre_editor/gpu-residency/watcher.py) differ in source from the original only in the exact target executable path. The [reducer](../../logs/pre_editor/gpu-residency/workspaces.py) checks those sources and the scene, collector, display, event and exit records. The four initial candidate windows and four controls lost no events and recorded no interval over 20 ms.

A final pair reversed the original order at 68°C. Parked submissions were [131.87](../../logs/pre_editor/gpu-residency/nativebasefrontageD.json) → [129.34](../../logs/pre_editor/gpu-residency/nativecandidatefrontageD.json), P95 8.67 → 9.14 ms, P99 9.49 → 9.68 ms. In motion they were 131.95 → 129.62, P95 9.05 → 9.08 ms and P99 9.83 → 9.83 ms. Both pairs of repeats had zero lost events and no interval over 20 ms. All repeated windows met the inherited limits. The first miss remains a miss. A small Bistro submission cost is plausible even in the passing runs.

## What the recovered capacity allowed

With [two different views running live](gpu_residency/RESEARCH.md#targets-ownership-and-multiple-views), the [installed Sponza Editor](../../logs/pre_editor/gpu-residency/baseX2ViewsS/opening.csv) refused the second 320 MiB shadow store. Device room after the reserve was 170.60 MiB. The first viewport drew but opening stopped before input. The Editor released the incoming resources, ended the transaction with zero live ledger bytes and exited cleanly. The measurement harness marked that attempt unsuccessful. There is no control frame rate for this case.

The [candidate](../../logs/pre_editor/gpu-residency/candidateX2ViewsS/opening.csv) had 1,088.48 MiB available at that request with the same reserve. Both panes drew at physical 1080p with 4× MSAA and five High cascades each. It achieved 45.50 FPS. Bistro opened both panes on each build at 45.02 → 44.07 FPS. The extra viewport and shadows cost about **486 MiB** in each scene. Texture, mesh and environment charges stayed constant. The single-view 60 FPS result does not extend to two live cameras.

## Rendering and recovery

The [three-tier comparisons](../../logs/pre_editor/gpu-residency/controlStudy.json) used paired private Release observers and in-memory resolved HDR frames. All 42 Bistro frames were byte-exact. At four representative off-axis viewpoints the candidate also equaled the integrated control. The earlier renderer differed from both by one pixel in one view with the same rounded display value. The Owner's observation of washed-out lighting, flat architecture and insufficient surface depth away from the convincing showcase remains open in [all four existing qualification areas](gpu_residency/BISTRO_QUALIFICATION.md).

In Sponza 5/9 Standard, 4/9 Balanced and 5/9 High Fidelity frames were exact. Maximum absolute HDR difference was 0.0009765625. The largest mapped difference was 0.06813 of an 8-bit step before rounding. Across the respective sequences 20, 289 and 8 pixels crossed a rounding boundary. No difference exceeded one step. [Repeating the unchanged control](../../logs/pre_editor/gpu-residency/obsBaseRepeat02.json) also changed 4,426 pixels, up to 0.06271 steps. Both Standard returns and the candidate High Fidelity return were exact. Both Balanced returns and the control High Fidelity return differed. Texture checks independently matched all **969 packed mip levels**. The observed variability precludes a bit-exact Sponza frame or temporal equivalence claim. Screen presentation and Owner visual acceptance remain open.

| Ordinary Sponza → cancel Bistro → retry Bistro → Sponza | [Installed](../../logs/pre_editor/gpu-residency/runs/baseXFlow4/opening.csv) | [Candidate](../../logs/pre_editor/gpu-residency/runs/candidateXFlow5/opening.csv) |
| --- | ---: | ---: |
| Initial / retry / return, s | 19.09 / 20.60 / 23.73 | 20.11 / 22.94 / 23.36 |
| Retired and restored, MiB | 3,925.33 | 2,986.67 |
| Restore start to previous images restored, s | 10.96 | 11.37 |
| Ledger high-water through final input, MiB | 6,231.19 | 6,218.18 |
| Windows local peak, MiB | 6,592.12 | 6,146.21 |
| Board peak, MiB | 6,721 | 6,920 |
| Private commit peak, MiB | 8,955.48 | 9,072.09 |

The ordinary UI runs both recovered all retired bytes. The 588 × 307 viewport crops matched the opening image after cancellation and again after return. Each sequence finished without a memory rejection or leftover transition scratch. Candidate ledger at exit was zero. The installed run lacked the final ledger CSV. Both traces report a pre-existing environment preview read error. This remains an Editor limitation. Separate reserve runs include small non-exact crop results, detailed in the [reserve report](gpu_residency/BUDGET.md).

The board peak **rose by 199 MiB** and private commit rose by 116.61 MiB in this transition pair. Reduced steady storage allows the planner to retain more before retiring previous resources. It cannot be subtracted directly from the old transition peak. The [earlier stripes-only implementation](../../logs/pre_editor/gpu-residency/runs/stripesXFlow1/opening.csv) took 30.32 s to restore and was superseded. Recovery can still take seconds, especially if only the bounded fallback fits.

## Reserve decision

Keep **1,024 MiB**. The fixed policy checks device and ledger capacity once against the same floor. Windows reported a 7,249 MiB local budget, zero explicit process reservation and time-varying usage that could lag the ledger. The fixed margin overlaps some of the Windows headroom. It also guards against different risks, including delayed retirement and untracked allocations.

At 1,024 / 768 / 512 / 256 / 0 MiB the [guarded trials](gpu_residency/BUDGET.md) allowed an estimated 1,228 / 1,484 / 1,740 / 1,864 / 1,864 MiB of additional Sponza growth. All used the same resident material bytes. Peak board occupancy reached 7,432 MiB in the lowest three settings, leaving as little as 619 MiB by the NVX reading. The five sequences recorded no allocation refusal or process eviction delta. One separate control pilot did record 128 KiB of process eviction. The evidence does not exclude paging or qualify a lower floor under changing system pressure. The adaptive estimator and reserve controls stay in the private experiments.

## Candidate and control protection

The [ordinary Release x64 Editor](../../logs/pre_editor/gpu-residency/candidate/Release/GEngineEditor/GEngineEditor.exe) is in the private study tree. Launch it with the [review shortcut](gpu_residency/Open-Review.cmd) so the matching shader, assets and profile are used. The [manual-path check](../../logs/pre_editor/gpu-residency/manual-upper/result.json) opened the [upper view](../../logs/pre_editor/gpu-residency/manual-upper/client.png) with the candidate, High Fidelity and zero refusals and exited cleanly.

| Identity | SHA-256 |
| --- | --- |
| Candidate Editor | `759e8ffb39b485ba28ec72e41fa4601096e332a7673fc282782d257943eb531e` |
| Candidate receiver shader | `13c034e3a9c670fbb406b39a04489244d58344fa00bab1d5dcf54d3b30d37fd3` |
| Historical installed control | `562978680cd2de8195423c1d335628c650f6bd5e9f9f27c69a8bbe38e2394e20` |
| Owner-accepted pre-integration Editor | `b061d5df7220bd91d0d83ebdcb7a3390eb328c546e6f9198306ef10798e54925` |
| Historical control shader | `9299c07cfceff3b6b7538e36acab4fb3e7de7aee824ba6116119f07734c8ea9e` |
| Owner build on entry to correction | `3c47621e41764e6a9390586f468501edc7360fa4adb926be223ab7ffdb86d415` |
| Installed Editor after full solution build | `e9945a35a225053f97d6ae2327f8c251360d25b45fa163325ca651c48361eef2` |
| Corrected RBS | `30be1dd6fd8792ff6b6930a93eaf1e1297197ec00e8f9e0312d61d1827e9b70e` |

The [Owner build on entry](../../logs/pre_editor/gpu-residency/solution/before.json) had already replaced the [historical installed control](RENDERER_PERFORMANCE_SCALABILITY_RELEASE_INTEGRATION.md) and staged the candidate receiver. Only that shader differed among the 66 runtime shader files. I preserved the incoming executable and receiver in the private solution evidence folder before building. The exact historical installed executable was unavailable. Its original identity, the [accepted pre-integration build](../../logs/pre_editor/renderer-perf/remedy/Release/GEngineEditor/GEngineEditor.exe) and the [private GPU candidate](../../logs/pre_editor/gpu-residency/candidate/build.json) remain distinct.

The normal solution build relinked the [installed Editor](../../bin/Development/Release/GEngineEditor/GEngineEditor.exe). Its only six byte differences from the private candidate are in the PE header and debug-directory timestamps. The [comparison](../../logs/pre_editor/gpu-residency/solution/confirm.py) verified all 304 staged assets, unchanged shader hashes through the correction, and the candidate's combined DLL and asset digest. The build confers no Owner approval or publication.

**Earlier private build incident.** The [first private build](../../logs/pre_editor/gpu-residency/candidate/msbuild1.log) redirected C++ outputs but the separate RuntimeAssets action wrote the new fragment shader to the installed asset tree. That private build left the installed executable untouched. I restored the original shader, checked its exact hash and isolated that action in the [private build settings](../../logs/pre_editor/gpu-residency/candidate/paths.targets). Both the initial build and the [isolated incremental check](../../logs/pre_editor/gpu-residency/candidate/msbuild2.log) reported zero warnings and errors for the Release x64 Editor target. The [historical integrity check](../../logs/pre_editor/gpu-residency/verify.py) covers 793 control hashes using original copies for edited source, all 304 installed assets, the runtime dependency identity and both calibrated control projects.

The [Release recovery guide](../../logs/pre_editor/release-integration-20261217/RECOVERY.md) still applies. The previous installation archive matched the recorded hash. No campaign files were written to the external SanDisk. I retired 1,119 regenerable texture, mesh and IBL cache files totaling 6.76 GiB from this campaign's private measurement profile only. Free space on C was 61.22 GiB immediately afterward. The isolated Owner review profile retains one cache, including 5.37 GiB of GDT entries within its 6 GiB limit. Large project media use existing local storage. The comparisons retained hashes and small previews without creating a raw frame archive.

The [original review files](../../logs/pre_editor/gpu-residency/solution/original-review/) were preserved against the [original verification record](../../logs/pre_editor/gpu-residency/verification.json) before updating this review and launcher. The original measurements and their identities remain unchanged.

**Stop for Owner review.** The smaller reserve options, lossy formats and demand-based eviction are excluded from this candidate. Remaining limitations include the recorded timing miss, frame and recovery differences, interactive live edits beyond the observed cases, the preview error, sustained external pressure and multi-view switching. No existing display, visual fidelity, phase or Owner acceptance requirement is waived.
