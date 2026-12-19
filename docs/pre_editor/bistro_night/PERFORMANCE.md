# Bistro Night rendering cost

[Owner review](../BISTRO_NIGHT_OWNER_REVIEW.md) · [Objective and stopping rules](OBJECTIVES.md) · [Lighting model](RESEARCH.md) · [Reproduction tools](frame_study.py)

## Final result on the six-pass field

**INCOMPLETE under termination condition 3.** Both measured groups miss 30 FPS. A separate lighting and reflection architecture is required. The strongest stable field, forward reference and optimized evaluation remain available. The result does not approve a phase, performance qualification or visual acceptance.

[Final rate calculation](../../../logs/pre_editor/bistro-night/assessResident/result.json) · [Complete intervals and GPU queries](../../../logs/pre_editor/bistro-night/costResident/report.json) · [Matched submissions](../../../logs/pre_editor/bistro-night/costResident/submissions.json) · [Ordinary Editor control](../../../logs/pre_editor/bistro-night/measureResident/report.json)

| Workload | Frames | Forward FPS | Final FPS | Mean ms | Median ms | P95 ms | P99 ms | Max ms | GPU opaque ms | GPU masked ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| **Stationary** | 40 | 1.497 | 3.799 | 263.26 | 272.27 | 336.00 | 336.26 | 336.42 | 231.85 | 32.16 |
| **Moving** | 80 | 1.422 | 3.602 | 277.62 | 297.22 | 384.43 | 406.68 | 419.49 | 243.77 | 32.89 |
| Café hold | 20 | 1.180 | 2.995 | 333.86 | 333.50 | 336.03 | 336.35 | 336.42 | 310.78 | 25.01 |
| Descent | 20 | 1.176 | 2.930 | 341.31 | 336.73 | 384.43 | 387.02 | 387.67 | 309.73 | 28.21 |
| Street | 20 | 1.256 | 3.351 | 298.42 | 302.74 | 368.29 | 409.25 | 419.49 | 260.58 | 33.07 |
| Terrace hold | 20 | 2.045 | 5.191 | 192.65 | 191.66 | 195.12 | 209.61 | 213.23 | 152.93 | 39.31 |
| Window turn | 20 | 2.415 | 5.738 | 174.29 | 180.51 | 193.52 | 200.92 | 202.77 | 134.41 | 41.34 |
| Scooter | 20 | 1.331 | 3.373 | 296.48 | 287.33 | 400.99 | 402.82 | 403.28 | 270.35 | 28.93 |

Statistics from mean through maximum and the two GPU columns describe the corrected candidate. The distribution tails summarize these short samples only. All 162 submitted poses including transitions matched the forward control, with 120 timed intervals. The stationary group took **10.530 s**, the moving group **22.210 s**. No bake, recording or readback ran during either timing window. The ordinary uncapped café control ran at **2.981 FPS** over 84 frames. Its frame clock recorded mean 335.36, median 332.12, P95 363.53 and P99 378.36 ms. Opaque, masked and resolve averaged 310.11, 24.95 and 0.33 GPU ms. The ordinary control checks the installed binary independently. The 54 image comparisons, editing checks and recording have their own timing overhead and are excluded.

### Why another incremental change is insufficient

* The retained architecture took stationary frames from 668.00 to 263.26 ms and moving frames from 703.03 to 277.62 ms. The gain is **2.54× and 2.53×** respectively. A further **7.90× and 8.33×** is needed. The deficits are **26.20 and 26.40 FPS**, or **229.92 and 244.29 ms** per frame. Even the fastest measured moving interval took 144.81 ms.
* The two largest GPU passes alone averaged 264.01 and 276.65 ms combined. Resolve averaged 0.33 ms in each group. CPU submission of the two passes averaged 5.18 and 5.55 ms. Long present calls of 251.66 and 263.89 ms overlap GPU work. Adding the present time to the GPU duration would double count it. The whole frame is already dominated by surface shading.
* [The dispatch measurements](#separating-rasterization-and-transport) isolate independent sources of cost. On the smaller field, the café's direct and indirect lighting dispatch took 75.47 ms, including 5.99 ms in the indirect-only control. Reflections took 78.74 ms for the café and 910.47 ms for close metal. The full-frame final measurements above include these operations inside the opaque and masked passes. They do not isolate each dispatch. Constant query returns and omitted terms are diagnostic only.
* Each 4× frame contains 8,294,400 sample positions before considering coverage and cutouts. Exact ownership, source sharing, skipping helpers, ray hints and separating material work have already been investigated. The surviving spatially varying finite-light response and off-screen glossy visibility both need a different way to represent or evaluate the work. The measurements support ending this campaign. Other algorithms may have different costs.

### GPU safety and path admission

[Ordinary loading](../../../logs/pre_editor/bistro-night/residentRelease/opening.csv) and the [runtime log](../../../logs/pre_editor/bistro-night/residentRelease/console.log) confirm 1,591 static draws, 89,509,000 base bytes and 2,073,651,532 companion bytes in three stores, for **2,062.95 MiB** of active lighting. The companion transfer peak was 2,075,748,684 bytes. The checked reserve was 1,073,741,824 bytes. A first forward presentation used 6,376,605,530 managed bytes. The later 480-pixel-band path ran in both uncapped tests and every measured route pose used the expected geometry submissions.

| Run | Managed peak MiB | Board peak MiB | Free minimum MiB | Above reserve MiB |
| --- | ---: | ---: | ---: | ---: |
| Full forward reference | 6084.02 | 6,674 | 1,344 | 320 |
| Final route | 6,334.90 | 6,925 | 1,093 | 69 |
| Final ordinary café | 6,334.90 | 6,927 | 1,091 | 67 |

Board samples come from NVIDIA telemetry about every 150 ms. The final route had 498 observations and reached 83 °C. WDDM reported dedicated and shared process peaks of 6,518.00 and 2,058.18 MiB. The memory manager, WDDM commitments and device-wide memory counters measure different things. Their peaks need not coincide and must not be added together. The engine refused no allocations and reported zero managed bytes at exit. The [readback and edit tests](../../../logs/pre_editor/bistro-night/measureResident/report.json) held at least 1,091 MiB free. The high-water mark leaves little space for unrelated GPU loads.

### Why the buffer decision changed

The first [ordinary launch](../../../logs/pre_editor/bistro-night/ordinaryRelease/opening.csv) had a misleadingly large device reading. At the last 31.64 MiB viewport admission, NVX reported 3,557,429,248 available bytes. The engine already charged 6,343,407,622 bytes. [Board telemetry](../../../logs/pre_editor/bistro-night/ordinaryRelease/board.csv) also showed a large change on first use. The three companion buffers occupy 1,977.59 MiB and optional shading storage another 253.125 MiB. An early sample and the prototype's 512 MiB cushion could not cover that transition. In the [edit trace](../../../logs/pre_editor/bistro-night/reviewEdits/after-use.csv) stable readings were within about 10 MiB of the board. After undo the old cushion kept the optional path out even with roughly 1,346 MiB free.

The [correction](../../../GEngine/src/Renderer/FrameSubmission.cpp) requires a completed full-quality draw with the same lighting object and target size. A nonblocking GPU fence establishes first use. A timeout keeps the full forward evaluator. The renderer checks both logical capacity and sampled device room before constructing the optional resources, checks again after program preparation and checks their continued admissibility on use. It protects the larger of the existing reserve and 1,024 MiB, plus the existing sample-owner margin of 64 MiB after residency. A different field or dimensions, loss of eligibility, cache retirement or viewport reclamation invalidates the decision. No previous shading result is read. There is no such fence, scratch store, dispatch or extra memory query on ineligible paths.

The [preserved first candidate](../../../logs/pre_editor/bistro-night/preResidency/identity.json) ran at 3.756 / 3.573 FPS in the full-field groups and 2.924 FPS in the ordinary café view. Only the submission unit changed for this correction. The shader and baked data are unchanged. Board minima are discrete observations. Other applications can allocate between samples. Review on a quiet GPU, especially when maximizing the window.

[The corrected image comparison](../../../logs/pre_editor/bistro-night/checkedResident/result.json) covered **54 of 54 views**. All 54 resolved FP16 buffers and all 54 display buffers were byte-identical to the previous optimized build. This permits reuse of the matched Cycles and NVIDIA measurements. The [edit sequence](../../../logs/pre_editor/bistro-night/checkedDelivery/result.json) correctly lost lighting on a moved fixture, rebound 1,591 draws at undo, went stale on redo and regained the optional path after restoration. The edit sequence had identical displayed images across the two builds. [Eight HDR pixels](../../../logs/pre_editor/bistro-night/displayCheck/audit.json) differed by at most 2.385 × 10⁻⁷ in the separate glazing pilot. Replayed camera transforms have small floating-point differences from exported bookmark transforms. The final camera return matched exactly.

Against the preserved pre-optimization forward implementation, [the strict image check](../../../logs/pre_editor/bistro-night/checkedMatch/result.json) failed byte identity. [Inspection of every mismatch](../../../logs/pre_editor/bistro-night/pairedVisual/result.json) found 188 changed HDR pixel locations across 111,974,400, with a maximum linear channel difference of 0.00001526, and four changed display locations, each by one level. Both paths scored the same to six decimals on mean Cycles RGB error. This is evidence of visual agreement on the measured views. Bit identity and arbitrary-view equivalence remain unproven.

## How the measurements work

The RTX 3070 Laptop has 8 GiB of dedicated memory. These tests keep the physical target at 1920 × 1080, 4× MSAA, 16× anisotropy, High shadows, full geometry and textures, all 132 emission regions, scene exposure +8 EV and Filmic display. They run uncapped. The showcase recording separately requests VSync and a 60 FPS cap. Timings include the Editor.

[The probe](observe.py) uses the Release solution's compiled objects, libraries, shaders and DLLs. Only a private copy of the host translation unit differs. [The camera driver](navigation.py) uses the Editor’s free navigation pose before snapshot creation. Every frame follows the normal render and UI path. There is no pixel readback in these runs. The two holds set the pose once. Four paths advance on every drawn frame, covering the descent to the shop, a turn into the street, a 36 cm move while turning at the windows, and the scooter approach. These are repeatable samples of free navigation. They do not measure input latency or simulate real-time user speed.

Start after loading and six quiet frames. Each of six windows has four entry and three exit frames outside the measurement. Eight frames follow the route to retire delayed query results. Timed intervals run from the start of a frame to the start of the next one. [The analysis](frame_study.py) checks camera poses against the route, matches the application clock to markers bracketing rendering, requires successive frame numbers, and compares opaque and masked draw counts across trials with identical submission strategies. [The separate replay comparison](paired_timing.py) accounts for the extra geometry submissions described below. It includes stalls inside timed windows. FPS is timed frames divided by elapsed time, never an average of instantaneous rates. GPU pass times use available asynchronous timer results. Pipeline overlap and missing query results can separate those times from elapsed frame intervals. No monitor presentation rate is inferred.

## Cost attribution and shader trials

These [short controls](../../../logs/pre_editor/bistro-night/costPilot/report.json) have ten timed intervals per window on the earlier 5,469,938-site field with three diffuse passes and no contact tiles. The six-pass field was still being computed on the CPU. Shared laptop power, heat and clocks can affect timings. The first and repeated runs bound the observed variation of this control. Only the final field measurements are used to report the objective.

| Same camera sequence | Stationary FPS | Moving FPS | Overall mean ms | Disposition |
| --- | ---: | ---: | ---: | --- |
| Selected visual shader | 2.155 | 1.822 | 520.49 | Baseline |
| Suppress reflection queries | 3.791 | 3.662 | 270.01 | Cost control only |
| Suppress all direct emitter evaluation | 4.488 | 3.359 | 272.73 | Cost control only |
| Zero only the integrated GGX boundary mass | 3.079 | 2.488 | 376.26 | Cost control only |
| Suppress direct and reflection queries | 37.296 | 33.817 | 28.65 | Missing both lighting terms |
| Skip helpers after derivatives | 2.695 | 2.248 | 420.21 | Faster in all six windows |
| Group box tests and combine face rejection | 1.258 | 0.989 | 938.83 | Slower in all six windows |
| Merge duplicate source evaluations | 2.763 | 2.188 | 425.32 | Faster in all six windows |
| Skip helpers and merge duplicates | 3.538 | 2.809 | 331.51 | 36.3% less elapsed time per frame |
| Repeat visual baseline | 2.162 | 1.792 | 526.31 | 1.1% above first run |

The [omission tests](cost_control.py) keep the same buffers, surface coverage and draw workload. These are diagnostic interventions. The times include shader scheduling changes and cannot be subtracted to obtain exact independent costs. Even with one entire term removed the other leaves a frame above 260 ms. The only row over 30 FPS lost both the source illumination and the traced reflections. It is visually invalid.

**Helper invocations.** The [GLSL specification](https://registry.khronos.org/OpenGL/specs/gl/GLSLangSpec.4.60.html) describes fragment helper invocations used when derivatives are needed. Keep every material texture sample, normal derivative, geometric plane, and filter footprint intact. Skip mesh transport for a helper only after these values have been evaluated. No neighboring fragment reads that transport result for a derivative.

**Traversal.** [Aila and Laine](https://research.nvidia.com/publication/2009-08_understanding-efficiency-ray-traversal-gpus) discuss work distribution in GPU traversal. I tested runs of box intersections ending at the next leaf and a common triangle rejection predicate. The test retained the full tree, traversal order and cutout masks. Its cost almost doubled. The extra arithmetic on missed faces and live values are plausible causes. There are no hardware counter results to isolate them.

**Shared source evaluations.** The [four-way merge](shader_trial.py) reads the sorted visibility streams in parallel. An emitter evaluation can be shared only when ID, visible fraction, angular offset and color match exactly. Each tap still accumulates its own light in source order and applies its own spatial weight afterward. At a refinement boundary the coarse and fine stencils are processed separately. Explicit wide IDs and the older unpacked layouts retain their original paths. No fixture, shadow sample, aperture segment or glossy ray is removed. The [OpenGL chart check](../../../logs/pre_editor/bistro-night/chartGather/result.json) exercised 356,400 reconstruction cases across compact and wide layouts with up to 1,024 lights. Maximum absolute channel error was below 8 × 10⁻⁹.

**Aperture arithmetic and visibility records.** Omitting horizon clips on fully visible caps still evaluated all sixteen segments. It cost 342.77 ms against 331.51 ms for the paired shader. A four-byte lookahead in verified angular and color records took 324.23 ms. It preserves every byte of the original payload. Grouping expensive boundaries as a second phase of the source loop cost 472.48 ms. That approach extends the life of the material, stencils and per-tap accumulators.

**Ray coherence.** Keep the closest face of a recent, nearby ray as a possible upper distance bound for traversal. Test the intersection with this ray, traverse in the same order with the same owner, sidedness and cutout tests, and retry without the bound whenever it failed to establish a hit. A hint never provides the radiance result. This change took 323.84 and 318.84 ms. A repeat of the paired baseline took 335.72 ms. Combined with the record lookahead, two trials took 313.52 and 314.65 ms. All 18 [pilot buffers](../../../logs/pre_editor/bistro-night/qualityCoupled/report.json) matched exactly.

A [single-format shader](algorithm_trials.py) cost 294.25 and 293.35 ms. It disagreed at two bright scooter pixels. Speculatively loading the next box and honoring escape links took 303.56 ms. Both were experiments. The retained evaluator retains all supported data formats.

## Separating rasterization and transport

The [first compute experiment](decoupled.py) stored full-precision material inputs for each covered sample, evaluated reflection and light integration in separate dispatches and wrote the 4× linear target. That reduced mean frame time to **160.98 ms** on the pilot. Stationary and moving rates reached 7.019 and 5.875 FPS. Seven full-screen RGBA32F multisample surfaces require 885.94 MiB in addition to the viewport and illumination. The board minimum was 1,986 MiB free with only the small field resident. That allocation would leave too little space for the full field.

The [GPU timestamps](../../../logs/pre_editor/bistro-night/tileProfile/report.json) below isolate the two dispatches on that experiment. Measurements are milliseconds from explicit time queries, one diagnostic sequence per pose. The main timings above use separate runs without these extra dispatches.

| Pose | Reflection loads and store | Constant return for glossy queries | Traversal without radiance lookup | Full reflection | Lighting loads and store | Indirect alone | No boundary mass | Full lighting |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Café | 5.06 | 5.43 | 124.73 | 78.74 | 5.14 | 5.99 | 51.60 | 75.47 |
| Masonry | 5.06 | 5.17 | 7.80 | 7.89 | 4.95 | 5.92 | 49.97 | 61.80 |
| Street | 4.95 | 5.08 | 6.27 | 6.24 | 4.89 | 5.81 | 53.55 | 67.70 |
| Terrace | 4.94 | 5.07 | 45.61 | 40.93 | 4.76 | 5.72 | 28.97 | 46.28 |
| Glazing | 4.81 | 4.86 | 24.97 | 25.19 | 4.62 | 6.02 | 24.42 | 35.20 |
| Metal | 5.36 | 5.43 | 888.02 | 910.47 | 4.69 | 5.61 | 31.46 | 48.57 |
| Scooter | 4.97 | 4.93 | 350.30 | 314.57 | 4.74 | 5.79 | 40.55 | 63.44 |
| Pharmacy | 4.88 | 4.97 | 4.88 | 4.89 | 4.83 | 6.04 | 37.53 | 52.32 |
| Return | 5.04 | 5.06 | 133.70 | 77.38 | 4.86 | 6.13 | 49.77 | 75.86 |

The close metal and scooter views expose the sharp rise in software geometric query time. Constant returns retain the integration loop. A separate mirror control measured 7.20 ms at the café and 8.02 ms at the metal view. Traversing the tree without looking up the hit radiance can cost *more* than the complete shader. Scheduling, compiler choices and divergent work matter. No precise cycle decomposition or cache hit rates are inferred. Reconstructing the surface and its indirect response takes a small part of the lighting pass here. Direct emitter work remains expensive even on the rough masonry and distant pharmacy. The two full dispatches independently exceed the 33⅓ ms frame budget on several views.

### Storage, visibility and quality

A [translated viewport experiment](banded.py) limited intermediate storage to one band. It reached 5.647 and 5.031 FPS. The viewport translation disturbed 12,762 displayed pixels across the nine pilot readbacks, with a maximum difference of 249 on the 8-bit scale. We rejected it. A [fixed viewport and ownership mask](replay_owner.py) restored the original raster coordinates. It reached 5.311 and 4.881 FPS. Six displayed pixels still differed by up to four levels.

The [integrated submission](../../../GEngine/src/Renderer/FrameSubmission.cpp) keeps the viewport fixed and selects this path only for a validated reflective emissive surface layout, HDR and 4× MSAA. It checks the complete set of opaque and masked receivers, depth and blend contracts, instancing, live lights, image format support and available storage. Scenes with no such field never create these shaders or stores. Unsupported views retain forward evaluation. A budget refusal of the optional buffer keeps the full forward integral. It cannot substitute another lighting tier.

* The original draw order, depth comparison, stencil and alpha tests first establish primitive ownership at each sample. Four scissored material submissions keep the original viewport and sample positions. They test equal depth without writing depth or stencil. Only the winning primitive can store data. The opaque and cutout passes keep their original order. A later cutout can still cover an already lit opaque sample.
* At 1080p, the R32UI ownership map and a 480 × 1080 × 7 RGBA32F array, both 4× multisampled, require 265,420,800 bytes (253.125 MiB). The engine charges this under submission. [Post-draw admission](#why-the-buffer-decision-changed) protects the reserve under actual load. Viewport pressure and scene cache retirement release these stores. Clearing a band marks missing samples. There is no reuse of previous frames.
* The [common lighting code](../../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag) keeps the per-sample positions, normal filtering, view vector, surface response, emitter texture, four or eight interpolation taps, visibility records and angular offsets. It executes the 16-segment boundary only for a nonzero finite-source weight. The mirror ray requires a positive mirror contribution. The glossy branch applies to roughness below 0.48 where a finite lobe contributes, with 14 deterministic GGX samples per MSAA stratum. Rays below the shading or geometric horizon cannot contribute. Emitter hits skip redundant glossy radiance reconstruction because the direct integral accounts for them. The mirror still includes them.
* In an intermediate integration, moving sample interpolation behind the per-sample branch changed 68 displayed pixels by up to 176 levels. Restoring interpolation before the ownership branch removed those large changes. [The final pilot comparison](../../../logs/pre_editor/bistro-night/qualityIntegrateD/delta.json) found 28 differing linear pixels (maximum channel delta 0.00000763) and four displayed pixels differing by one level over 18,662,400 pixels. The eight [matched Cycles views](../../../logs/pre_editor/bistro-night/integratedCyclesD/report.json) had mean RGB absolute error 5.5181 and mean RMSE 10.4778 for both implementations. The café error against the Owner frame was 9.508 in both. The integrated pilot ran at 4.753 FPS stationary and 4.437 FPS moving with 2,623 MiB minimum observed board headroom.

Several related proposals were tested as variants of one design. Correctness repairs, repeats and disabled contributions are excluded from the stopping-rule experiment count. No sampling or light limit changed.

## Existing scene comparisons

[Pre-Night intake](../../../logs/pre_editor/bistro-night/preNight/baseline.json) records the actual installed Release Editor, hash beginning `7f7bcea6`. The corrected Editor starts with `64a15ed0`. Of the 315 pre-Night runtime files tested, only the executable, surface fragment program and display program differ. The same project hashes, native lighting data, camera, maximized 2560 × 1360 client, viewport, UI state and render detail were used within each pair. Sponza and Bistro Day use their own High Fidelity fields with AgX at +1.75 and +0.5 EV. Sun Temple uses its own baked hall and reflection visibility with AgX at 0 EV. There is no Night lighting substitution.

[The final pairs](../../../logs/pre_editor/bistro-night/legacyFinal/report.json) use ordinary uncapped Release x64. Each takes 600 consecutive frame starts plus the next start from two seconds after the scene thumbnail cache event. There was no solver, video or image readback during timing. Each pair uses the same settings and viewport focus, with on-disk inputs available from prior launches. Two UI captures follow each timed window. Sponza and Sun Temple ran the intake build first. Day ran the corrected build first. Each arrow means pre-Night → corrected. Variations below are measurements on one laptop, without a significance claim.

| Scene | FPS | Frame P95 ms | Frame P99 ms | Mean opaque GPU ms | Board peak MiB | Minimum free MiB | WDDM dedicated peak MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Sponza | 93.58 → 93.67 | 11.99 → 11.83 | 12.46 → 12.19 | 9.546 → 9.526 | 5,942 → 5,853 | 2,076 → 2,165 | 5,534.08 → 5,458.32 |
| Bistro Day | 67.95 → 68.40 | 16.08 → 16.08 | 16.66 → 16.45 | 10.779 → 10.814 | 5,743 → 5,736 | 2,275 → 2,282 | 5,350.53 → 5,342.64 |
| Sun Temple | 155.02 → 157.85 | 7.89 → 7.95 | 9.11 → 9.13 | 3.043 → 3.064 | 3,459 → 3,445 | 4,559 → 4,573 | 3,052.22 → 3,052.18 |

**Admission and memory.** No comparison logged emissive sample replay. The three projects lack the reflective emissive field required for the Night variant. The [camera and resource checks](legacy_results.py) found matching draws, zero allocation refusals, zero managed bytes at exit and unchanged texture, shadow and viewport pools. Managed peaks in MiB were Sponza 5,252.25 → 5,178.42, Day 5,042.23 → 5,041.98 and Temple 2,774.84 → 2,774.84. These peaks include transfer, thumbnail and environment work. The Sponza delta includes 34 MiB of transfer and 43.90 MiB of environment data that were present at the intake peak alone. Pool values at the aggregate peak need not be individual maxima. No new memory saving is inferred from a different transient peak. The lossless texture charges stayed at 4,317,336,853, 3,836,567,294 and 1,617,603,145 bytes respectively.

**Visual checks.** [The matched captures](../../../logs/pre_editor/bistro-night/borderCheck/evidence.json) compare the whole 1,256 × 707 displayed region including controls. Day and Temple match at every pixel in both captures. Sponza differs at eleven pixels in the first capture and one in the second, each by one level. These observations are separate from the HDR checks below. The opening traces on both builds report a missing environment preview card for the separate sky in Sponza and the daylight environment in Day. The runtime maps bound and the scene images rendered. The thumbnail issue predates the Night correction.

### Discrepancies checked before delivery

**Day investigation.** The [first comparison](../../../logs/pre_editor/bistro-night/pairedB2/report.json) during the CPU bake lost 4.26% throughput. In the [same 600-frame windows](../../../logs/pre_editor/bistro-night/legacySlices/windows.json), mean wall time rose 17.88 → 18.68 ms, while the sum of mean GPU pass times fell 13.52 → 13.19 ms. CPU opaque and masked calls together rose 5.16 → 5.55 ms. Without the solver the GPU sums were 14.48 → 14.41 ms and those CPU calls took 2.15 → 2.13 ms. The first clean pair gained 0.98% FPS. Reversing order lost 0.40%. Neither reproduces the earlier loss. CPU contention is plausible, but these runs do not establish its exact cause. In the final pair the GPU sums were 14.49 → 14.39 ms. The two CPU calls took about 2.22 → 2.16 ms. This additional pair also did not reproduce a sustained Day loss.

The first clean Day launch reached input in 25.14 → 41.45 seconds. By the time all 1,296 objects appeared in the preview, 13.96 → 30.10 seconds had elapsed. The difference was already present before final shading. The warm reverse-order pair took 27.13 → 25.71 seconds. Startup varies with prior work. These are neither controlled cold starts nor a new load-time qualification. The final pair took 26.21 → 26.15 seconds to input.

**First relaunch after the admission correction.** [These earlier samples](../../../logs/pre_editor/bistro-night/legacyFirst/report.json) reuse the preceding comparison's intake controls. Some private derived files had to be regenerated. Sponza measured 95.78 → 94.52, Day 67.82 → 68.46 and Temple 157.98 → 145.40 FPS. Sponza and Temple showed 75.90 and 77.91 MiB higher managed peaks. In the fresh paired launches, the intake Sponza reproduced the same 5,507,387,569-byte high-water mark as the first corrected run. Temple's first corrected peak included 48 MiB more environment and 34 MiB more transfer storage. On repetition the two Temple ledgers matched exactly. Temple's first GPU sum was 3.51 → 3.48 ms, even as mean elapsed time rose 6.33 → 6.88 ms. On repetition the GPU sum was 3.49 → 3.51 ms and mean elapsed time 6.45 → 6.34 ms. The initial Temple loss did not persist. Neither its precise cause nor cold-start equivalence was established.

The first relaunch also changed 7,129 pixels in every image from RGB (56, 56, 59) to (213, 174, 119). They all lie in the outer two pixels of the active viewport border. The interior differed by one code at one Sponza pixel only. The final pairs matched focus and retained the border in the comparison. No visual threshold was relaxed.

### Prior comparisons and HDR evidence

[Before the admission correction](../../../logs/pre_editor/bistro-night/legacySettled/report.json), the same 600-frame procedure on the integrated `3ee993e8` executable gave the following results. [The Day repeat](../../../logs/pre_editor/bistro-night/dayWarm/report.json) reversed order. These runs also showed no emissive replay or draw mismatch.

| Scene | FPS | Frame P95 ms | Frame P99 ms | Mean opaque GPU ms | Board peak MiB | Minimum free MiB | WDDM dedicated peak MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Sponza | 95.78 → 94.39 | 11.62 → 11.68 | 12.00 → 12.34 | 9.345 → 9.454 | 5,852 → 5,851 | 2,166 → 2,167 | 5,458.82 → 5,458.28 |
| Bistro Day | 67.82 → 68.48 | 16.15 → 16.04 | 17.36 → 16.67 | 10.764 → 10.839 | 5,742 → 5,740 | 2,276 → 2,278 | 5,350.54 → 5,348.27 |
| Day repeat | 68.49 → 68.21 | 15.98 → 15.91 | 16.75 → 16.65 | 10.612 → 10.856 | 5,742 → 5,740 | 2,276 → 2,278 | 5,348.45 → 5,348.54 |
| Sun Temple | 157.98 → 157.39 | 7.79 → 7.90 | 8.95 → 8.92 | 3.062 → 3.073 | 3,445 → 3,445 | 4,573 → 4,573 | 3,052.21 → 3,052.19 |

The additional HDR observations used the pre-correction observer with the final shader. The source correction affects optional storage under an eligibility predicate that is false on these projects. [Day HDR](../../../logs/pre_editor/bistro-night/fieldB/reference.json) matched 14/14 previous hashes. **[Sponza's exact-hash check](../../../logs/pre_editor/bistro-night/fieldS/reference.json) failed on three of nine views.** Steps one and three and Gallery differed. I replayed all nine using the original pre-Night GPU residency observer, verified against the historical executable, shader and runtime dependencies. That observer matched only five of its own nine earlier hashes. The original raw buffers were RAM streams and cannot be reconstructed from those hashes.

[The direct comparison](../../../logs/pre_editor/bistro-night/pairedReadbackS/comparison.json) with the fresh original observer found 6,830 differing HDR pixels out of 18,662,400, maximum channel change 0.0009765625. The historical AgX evaluator measured at most 0.110 display levels before rounding. At 313 pixels rounding changes a code. None differed by more than one level. This bounds the new paired result only. No material visual change was apparent. Cross-launch bit identity remains unproven. Sun Temple has ordinary displayed-view comparisons only. No HDR comparison is claimed for it.

These focused non-regression checks preserve the prior scene requirements. In particular, the [Bistro qualification supplement](../gpu_residency/BISTRO_QUALIFICATION.md) remains open. Neither a match to the earlier images nor a rate above 30 FPS qualifies these scenes.

## Showcase and actual render path

[The final video](<../../../ShowcaseVideos/Final 60 Hz/Bistro_Night_High_Fidelity.mp4>) uses the ordinary solution executable, checked project and six-pass pair. Windows Graphics Capture followed the whole maximized Editor on the primary 2560 × 1440, 60 Hz display. The existing NVENC H.264 workflow fit that window to 1920 × 1080 MP4 while the physical scene target stayed at 1920 × 1080. The 60 FPS cap and VSync applied to the recording only. [The preflight](../../../logs/pre_editor/bistro-night/recording/browser/resources.json) tested encoder cost before opening the scene.

[Verification](../../../logs/pre_editor/bistro-night/recording/final/verify.json) decoded all **3,227 frames** with uniform 1/60 s timestamps, **53.783 s** total. The capture was armed before Open. The load took **48.401 s** followed by **5.001 s** of continuous mouse input. The encoder reported 157 duplicates and zero drops. These are constant-rate holds of real output. There is no post-production interpolation or time change. The route is visibly jerky. Nine application frame starts during movement gave **1.84 FPS** across eight intervals.

The [capture log and memory record](../../../logs/pre_editor/bistro-night/recording/final/present.json) show the full forward High Fidelity path. With the maximized window and recorder active, free board memory reached 1,137 MiB. A further 253.125 MiB would have breached the reserve. The optional store and dispatches stayed off. The 2,163,160,532 lighting bytes, 1,591 bindings, all sources, glossy shading, sample counts, detail, exposure and Filmic remained. Refusals and managed bytes live at exit were zero. No engine change was made for capture. [Loading](../../../logs/pre_editor/bistro-night/recording/final/loading.png) and [motion](../../../logs/pre_editor/bistro-night/recording/final/end.png) show the progress UI, settings, whole window and FPS. The old fixed HUD sample coordinates miss this display's live counter. The counter is visible over the upper right of the viewport.

The [earlier stationary pair](../../../logs/pre_editor/bistro-night/currentvideo/stationary/pair.json) documented the three-pass working field during the bake. The two interim clips and three earlier showcases were absent from the destination before the final recording. [Their recorded hashes](../../../logs/pre_editor/bistro-night/recording/prior-receipts.json) and [the interim decode results](../../../logs/pre_editor/bistro-night/currentvideo/stationary/decoded.json) are retained. No earlier file was overwritten. The final showcase is the six-pass recording.

## Requirements for a separate real-time lighting and reflection campaign

No successor campaign is active. Preserve this scene, its uncapped timings, the full lighting solution, the forward reference shader and the resolved images as controls. A new implementation needs the following evidence before it could replace this path.

1. **Budget the whole frame.** Use the same RTX 3070 Laptop, power state, warm cache, ordinary Release control, independent stationary and moving windows and continuous frame starts. Record GPU and CPU times, distributions, clock behavior, load cost, allocation peaks and actual path choice. Require at least 30 FPS for each group with the Editor active. Re-establish the available share of 33⅓ ms after the rest of the renderer. A faster isolated kernel is insufficient. Retain all existing qualification and scalability obligations.
2. **Preserve finite-source visibility and energy.** Support every emitting region, including distant, small and partly occluded sources. A hierarchical integral or precomputed directional representation must bound its error for grazing GGX, the mirror transition, thin cutouts, partial horizons and moving viewpoints. Preserve the signed angular offsets, colored masks, near-contact shadows and indirect directional response. Check energy and bright tails separately from mean image error. Changes to the sampling contract require an explicit decision and independent evidence.
3. **Accelerate geometric queries.** Evaluate a query structure or hardware implementation with measured throughput on divergent glossy paths. Preserve closest hits, back-face and owner tests, alpha cutouts, missed rays, off-screen geometry and emitted versus reflected radiance. Test close chrome, the scooter, grazing glass, reverse views and disocclusion. Check both precise directional hits and roughness-dependent filtering of the outgoing radiance. No graphics API change is authorized here.
4. **Separate reusable work safely.** Prove when covered samples share the same surface, depth, visibility, material, gradients and response. Keep per-sample variation at silhouettes and material boundaries, and retain deterministic motion under free navigation. No prior frame may substitute for rendering the current frame. Budget intermediate storage, transfer overlap, transient peaks and failure handling on an 8 GiB board. Preserve 1,024 MiB free under actual board load.
5. **Qualify visual and editing behavior.** Use the registered NVIDIA view, the 25 matched Cycles views and the exact full-field reference. Compare physical 1920 × 1080 HDR, displayed RGB, local highlight and contact regions, and the 36 cm motion sequence. Inspect for leaks, flicker, false highlights, lost texture relief and overdark corners. Keep 4× MSAA, 16× AF, High shadows, Full detail, High Fidelity, one exposure and tone response. Verify camera edits, stale lighting detection, undo, reload and invalid file handling. Substantial visual equivalence requires Owner review.
6. **Isolate adoption by capability.** Validate format, coverage, resource availability and device support before allocating or dispatching. Preserve a quality-equivalent path on rejection. Do not key selection on a scene name. Repeat matched Sponza, Bistro Day and Sun Temple checks against the preserved pre-Night build, including draw counts, memory by pool, timing and visual comparisons. Retain the lossless residency improvements and resolve any material regression before integration.
