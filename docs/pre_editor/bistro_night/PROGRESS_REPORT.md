# Bistro Night interim progress report

**19 December 2026, 06:42:59 UTC · In progress · Mandatory 30 FPS criterion unmet**

The strongest integrated pilot reached **4.753 FPS stationary and 4.437 FPS moving**. Both are well below 30. The full lighting bake has reached diffuse pass four of six. No full-field frame rate, final visual finding or qualification is available at this cutoff. This snapshot uses existing runs only. The [campaign objectives](OBJECTIVES.md) and [research record](RESEARCH.md) describe the requirements and methods.

## Elapsed time and milestones

About **13 h 50 min** elapsed since the [first recorded intake](../../../logs/pre_editor/bistro-night/entry/record.json) at 16:53 UTC on 18 December. That is elapsed wall time from the local evidence timestamp, including concurrent work. The [full solve](../../../logs/pre_editor/bistro-night/rigged/full/command.json) started at 21:04 UTC and has run for about **9 h 39 min**.

* **Verified.** Preserved the installed pre-Night Release, checked original assets and reference material, registered the café and strings, identified 132 emitting regions from 160 connected components, and built the editable scene recipe with 21 cameras. The recipe shares 3,025 original inputs. It adjusts two string instances and five material bindings. The complete [Release x64 solution Build](../../../logs/pre_editor/bistro-night/buildOptimized.log) completed for 12 projects with zero warnings and zero errors.
* **Verified on smaller fields.** Completed controlled lighting, material, visibility and reflection studies, 25 [matched Cycles renders](../../../logs/pre_editor/bistro-night/cyclesD/run.json), GPU cost isolation, shader and compute experiments and the integrated pilot. Preserved the original visual shader for comparison. Retired the temporary pilot links with retained file hashes verified.
* **Running.** Full direct visibility finished in 26,500 s across 27,514,010 sites, averaging 23.94 visible links per site. Three diffuse updates finished, the latest two in 2,276 and 2,271 s. The [live log](../../../logs/pre_editor/bistro-night/rigged/full/console.log) last reported 14,942,208 sites in pass four at this cutoff. That is 54.3% of this pass and approximately 39% of the diffuse ray count. The sixth pass alone accounts for four ninths of the diffuse rays.
* **Pending.** Finish transport, produce outgoing radiance, encode and check the visibility data, bind and open the full editable project, compare the optimized and preserved reference renderers, validate edits and free navigation, and verify the full image set. No daytime payload is used.

## Visual comparison

The Owner-supplied [NVIDIA frame](file:///C:/dev/GEngineAssetLibrary/References/Bistro/Bistro_Night.png) is the primary visual reference. The [integrated pilot](../../../logs/pre_editor/bistro-night/candidateFramesD/cafe.png) shares the registered view, warm fixtures, colored strings and one scene-wide Filmic response at +8 EV. Its café mean absolute RGB error is **9.508** on the 0–255 display scale after resizing to the reference. The original lighting setup and radiometry cannot be recovered uniquely from the image. String registration, dark façades, illuminated interiors, contact shadow definition, sign highlights and grazing reflections still warrant inspection. The exterior has no general emissive pane material.

Across **eight** matched [Cycles comparisons](../../../logs/pre_editor/bistro-night/integratedCyclesD/report.json), the pilot's mean RGB absolute error is **5.518**, mean RMSE **10.478**, signed bias **−2.18** display levels. Both implementations agree to the shown precision. Cycles used 256 samples, six path bounces and denoising. It shares scene translation but computes lighting independently. The [nine-view optimization comparison](../../../logs/pre_editor/bistro-night/qualityIntegrateD/delta.json) found four displayed pixels differing by one level and 28 differing HDR pixels with a maximum linear channel delta of 0.00000763 in 18.66 million pixels. These figures support pilot comparability. They do not establish acceptance on the full field or all 25 offline views.

### Earlier visual and architectural controls

[The detailed study](RESEARCH.md#what-the-controlled-tests-changed) records the poses, held variables and denominators. These tests isolate quality. No FPS gains are attributed to tests without matched timing.

| Controlled change | Measured effect and decision |
| --- | --- |
| Indirect light and directional surface response | Removing bounce increased café error 5.71 → 9.43 and terrace error 5.65 → 10.23. Retain directional diffuse transport. Removing geometric reflection increased window error 4.45 → 6.87. Retain the off-screen hierarchy. |
| Sampling and contact resolution | Adaptive spacing and 8 mm tiles reduced rear tire error 26.04% → 2.44% and stand error 8.25% → 2.11% in the contact study. Retain local refinement. Direct factor 12 → 48 reduced estimated error 1.056% → 0.427%. Final diffuse 512 → 2,048 rays reduced it 4.737% → 2.007%. |
| Finite sources and visibility | Widened lobe → boundary integral reduced ideal-cap error 47.65% → 1.80%. Angular moments reduced projected-light error 20.77% → 0.39%. Retain measured offsets and tints. Sorted lossless records preserve wide IDs. The 356,400-case chart test stayed below 8 × 10⁻⁹ maximum absolute error. |
| Surface and glossy response | Flat and flipped normals worsened the café. Alternative hemisphere reconstruction raised error 5.32 → 5.60. Disney diffuse increased Owner error 9.47 → 9.92 despite lower Cycles bias. Retain the authored response. Restoring the mirror limit, correcting variance, per-sample surface evaluation and gradients brought motion error 4.296 → 4.138. Retain 56 glossy directions over four samples despite only 0.0018 mean improvement from doubling. |
| Color and filtering | Earlier fixed-pose display errors were 17.25 clipped, 15.69 Neutral, 16.12 AgX and 15.30 Filmic. The inverse-root shoulder preserved sign levels in the simulation with café error 9.468 → 9.471. The matched footprint trial improved Cycles MAE 5.376 → 5.054, while Owner MAE moved 9.469 → 9.506. Different pose sets prevent comparison across tables. |

## Latest uncapped timings

[Measured pilot intervals](../../../logs/pre_editor/bistro-night/candidateSpeedDStats/report.json) use the integrated Release probe, recording off, ten consecutive intervals per window. The CPU bake was active. The production shader matches the installed build. The 5,469,938-site, three-pass field is smaller than the pending review field. Percentiles describe these short runs only. All times below are milliseconds.

| Workload | Frames | FPS | Mean | Min | Median | P95 | P99 | Max | GPU pass sum, mean | Opaque | Masked | Resolve |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Stationary | 20 | 4.753 | 210.40 | 156.29 | 203.52 | 285.65 | 298.38 | 301.56 | 210.19 | 181.41 | 28.43 | 0.33 |
| Free camera | 40 | 4.437 | 225.39 | 136.52 | 240.50 | 315.03 | 346.09 | 356.96 | 226.16 | 198.87 | 26.39 | 0.33 |

The café and terrace holds reached 3.804 and 6.334 FPS. The descent, street, turn and scooter paths reached 3.860, 3.935, 6.689 and 4.186 FPS. The stationary deficit is **25.247 FPS** or 177.07 ms over budget. Motion is **25.563 FPS** short or 192.06 ms over budget. Meeting 33⅓ ms requires about **6.31×** and **6.76×** current throughput respectively.

## Memory and existing scenes

At 06:42:58 UTC the idle graphics board showed **409 MiB used and 7,609 MiB free** during CPU baking. Under the integrated pilot, 407 board samples showed **5,395 MiB peak used and 2,623 MiB minimum free**, 1,599 MiB above the required reserve. The ledger peaked at 4,814 MiB with zero refusals and zero live bytes at exit. These accounting systems overlap.

**Forecast only.** The [full link histogram](../../../logs/pre_editor/bistro-night/prePackForecast/estimate.json) indicates about 1,521 MiB additional storage. With optional buffers, unchanged background load would leave about 1,102 MiB free, only 78 MiB above reserve. Verify board and driver readings on the final project and separately during video. Keep the full forward evaluator if optional storage cannot be admitted. The latest C drive sample showed 27.07 GiB free. Preserve 20 GiB and keep all writes on C.

### Preliminary ordinary Release comparisons

The [preserved pre-Night build](../../../logs/pre_editor/bistro-night/preNight/baseline.json) and installed build used the same projects, camera, settings, maximized client and 600 uncapped stationary intervals apiece. The CPU solve ran concurrently. Columns show intake → current. Sponza and Day use their original High Fidelity data. Sun Temple uses its original baked hall configuration.

| Scene | FPS | Mean opaque ms | Peak board MiB | Minimum free MiB | Two viewport crops |
| --- | ---: | ---: | ---: | ---: | --- |
| [Sponza](../../../logs/pre_editor/bistro-night/pairedS3/report.json) | 87.05 → 88.96 | 10.286 → 10.039 | 5,841 → 5,852 | 2,177 → 2,166 | First identical, second differs at two pixels by one level |
| [Bistro Day](../../../logs/pre_editor/bistro-night/pairedB2/report.json) | 55.91 → 53.53 | 9.977 → 9.810 | 5,728 → 5,748 | 2,290 → 2,270 | Both identical |
| [Sun Temple](../../../logs/pre_editor/bistro-night/pairedT2/report.json) | 87.00 → 90.35 | 2.906 → 2.909 | 3,447 → 3,445 | 4,571 → 4,573 | Both identical |

**Open finding.** Day lost 4.26% frame throughput while opaque GPU time fell. The cause is unresolved. No scene admitted the optional replay allocation. Texture, mesh and shadow accounting remained matched. Sponza had small transfer and thumbnail differences. Repeat all three pairs without the bake and compare saved HDR routes before delivery. Existing qualification standards remain unchanged.

## Remaining work, feasibility and checkpoint

**Estimate.** Approximately 77 billion diffuse rays remain at this cutoff. Recent passes imply about 3½–4 hours of transport at comparable throughput. Allow additional time for radiance reconstruction, lossless packing, safety checks, final scene comparisons, timing and capture. This is an estimate of computation, with no guaranteed delivery time.

**Engineering judgment.** The current implementation is unlikely to reach 30 FPS. Even unrestricted intermediate storage reached only 7.019 and 5.875 FPS. Finite-source evaluation and geometric visibility each independently exceed the entire budget in multiple views. A different accelerated query and filtered directional radiance representation would need its own validation for off-screen hits, occlusion, energy, sample equivalence and moving views. Forward+, clustered light lists, ReSTIR, DDGI and directional bases were [evaluated conceptually](RESEARCH.md#other-designs-considered). No measured gain is assigned to an unimplemented alternative.

1. Condition 1 remains unmet. Neither pilot workload meets 30 FPS and visual review is outstanding.
2. Condition 2 has no established sequence of three consecutive materially distinct failures. The integrated design improved performance and preserved pilot quality.
3. Condition 3 is the likely stopping point if the full measurements confirm the need for a separate architecture. Preserve the best stable implementation and report **INCOMPLETE** in that case.
4. Condition 4 has not triggered. Board admission and disk space remain active constraints.

Complete the existing bake, clean comparisons and uncapped full-scene tests first. Then verify the ordinary Release scene, editing, gallery and real-time showcase capture with the actual cadence visible. No new expensive feature is planned. The authorized combined research checkpoint on `origin/pre-editor/refactor` with annotated tag `pre-editor-bistro-night-integrated-checkpoint` is **pending**. No commit, tag or push for this checkpoint has occurred. Phase 43 stays rejected and unpublished. There is no Owner visual acceptance.

## Experiment record

The following results include unsuccessful trials, diagnostic controls and repeated baselines. All FPS values here are preliminary. The [raw run table](../../../logs/pre_editor/bistro-night/costPilot/report.json) includes individual distributions and GPU timings.



The RTX 3070 Laptop has 8 GiB of dedicated memory. These tests keep the physical target at 1920 × 1080, 4× MSAA, 16× anisotropy, High shadows, full geometry and textures, all 132 emission regions, scene exposure +8 EV and Filmic display. They run uncapped. The planned showcase recording separately requests VSync and a 60 FPS cap. Timings include the Editor.

[The probe](observe.py) uses the Release solution's compiled objects, libraries, shaders and DLLs. Only a private copy of the host translation unit differs. [The camera driver](navigation.py) uses the Editor’s free navigation pose before snapshot creation. Every frame follows the normal render and UI path. There is no pixel readback in these runs. The two holds set the pose once. Four paths advance on every drawn frame, covering the descent to the shop, a turn into the street, a 36 cm move while turning at the windows, and the scooter approach. These are repeatable samples of free navigation. They do not measure input latency or simulate real-time user speed.

Start after loading and six quiet frames. Each of six windows has four entry and three exit frames outside the measurement. Eight frames follow the route to retire delayed query results. Timed intervals run from the start of a frame to the start of the next one. [The analysis](frame_study.py) checks camera poses against the route, matches the application clock to markers bracketing rendering, requires successive frame numbers, and compares opaque and masked draw counts across trials with identical submission strategies. [The separate replay comparison](paired_timing.py) accounts for the extra geometry submissions described below. It includes stalls inside timed windows. FPS is timed frames divided by elapsed time, never an average of instantaneous rates. GPU pass times use available asynchronous timer results. Pipeline overlap and missing query results can separate those times from elapsed frame intervals. No monitor presentation rate is inferred.

### Cost attribution and shader trials

These [short controls](../../../logs/pre_editor/bistro-night/costPilot/report.json) have ten timed intervals per window on the earlier 5,469,938-site field with three diffuse passes and no contact tiles. The six-pass field was still being computed on the CPU. Shared laptop power, heat and clocks can affect timings. The first and repeated runs bound the observed variation of this control. Only the pending full-field measurements can decide the objective.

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

A [single-format shader](algorithm_trials.py) cost 294.25 and 293.35 ms. It disagreed at two bright scooter pixels. Speculatively loading the next box and honoring escape links took 303.56 ms. Both were experiments. The integrated evaluator retains all supported data formats.

### Separating rasterization and transport

The [first compute experiment](decoupled.py) stored full-precision material inputs for each covered sample, evaluated reflection and light integration in separate dispatches and wrote the 4× linear target. That reduced mean frame time to **160.98 ms** on the pilot. The two groups reached 7.019 and 5.875 FPS. Seven full-screen RGBA32F multisample surfaces require 885.94 MiB in addition to the viewport and illumination. The board minimum was 1,986 MiB free with only the small field resident. That allocation would leave too little space for the full field.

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
* At 1080p, the R32UI ownership map and a 480 × 1080 × 7 RGBA32F array, both 4× multisampled, require 265,420,800 bytes (253.125 MiB). The engine charges this under submission. Device and logical availability must cover the protected reserve and an extra 512 MiB margin for the difference between driver and board readings. Viewport pressure and scene cache retirement release these stores. Clearing a band marks missing samples. There is no reuse of previous frames.
* The [common lighting code](../../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag) keeps the per-sample positions, normal filtering, view vector, surface response, emitter texture, four or eight interpolation taps, visibility records and angular offsets. It executes the 16-segment boundary only for a nonzero finite-source weight. The mirror ray requires a positive mirror contribution. The glossy branch applies to roughness below 0.48 where a finite lobe contributes, with 14 deterministic GGX samples per MSAA stratum. Rays below the shading or geometric horizon cannot contribute. Emitter hits skip redundant glossy radiance reconstruction because the direct integral accounts for them. The mirror still includes them.
* In an intermediate integration, moving sample interpolation behind the per-sample branch changed 68 displayed pixels by up to 176 levels. Restoring interpolation before the ownership branch removed those large changes. [The final pilot comparison](../../../logs/pre_editor/bistro-night/qualityIntegrateD/delta.json) found 28 differing linear pixels (maximum channel delta 0.00000763) and four displayed pixels differing by one level over 18,662,400 pixels. The eight [matched Cycles views](../../../logs/pre_editor/bistro-night/integratedCyclesD/report.json) had mean RGB absolute error 5.5181 and mean RMSE 10.4778 for both implementations. The café error against the Owner frame was 9.508 in both. The integrated pilot ran at 4.753 FPS stationary and 4.437 FPS moving with 2,623 MiB minimum observed board headroom.

Several related proposals were tested as variants of one design. Correctness repairs, repeats and disabled contributions are excluded from the stopping-rule experiment count. No sampling or light limit changed.

### Additional timings for the variants above

Each pair gives stationary / moving FPS over the same six pilot windows. The original was 2.155 / 1.822. The paired helper and merge variant repeated at 3.464 / 2.784. Image equivalence is unverified for timing-only variants unless the comparisons above state otherwise.

| Variant | FPS | Decision |
| --- | ---: | --- |
| Skip unnecessary horizon clipping | 3.405 / 2.722 | Slower than paired |
| Coherent ray bound, repeat | 3.570 / 2.893, 3.689 / 2.918 | Retain with full retry |
| Record lookahead | 3.604 / 2.877 | Retain in combination |
| Bound and record lookahead, repeat | 3.725 / 2.976, 3.619 / 2.996 | Matched both buffer types |
| Single format, repeat | 3.925 / 3.185, 3.923 / 3.199 | Keep general evaluator |
| Separate boundary loop | 2.469 / 1.976 | Reject |
| Speculative next box | 3.856 / 3.071 | Experimental only |
| Full-screen compute | 7.019 / 5.875 | Too much storage for full field |
| Translated band | 5.647 / 5.031 | Reject pixel drift |
| Fixed viewport with ownership | 5.311 / 4.881 | Refine |
| Intermediate integration | 4.908 / 4.461 | Reject interpolation change |
| Corrected integration | 4.753 / 4.437 | Retain for full comparison |
