# Can GEngine deliver the accepted lighting in 33.33 ms?

**Stage 1 closed · Major architectural blocker · 19 December 2026**

[Compare 70 native images and GPU times](COMPARE.html) · [Stage 2 proposal](ARCHITECTURE_PLAN.md) · [Design decisions](ARCHITECTURE_DECISIONS.md) · [Experiment guide](experiments/README.md) · [Disk recovery](DISK_CLEANUP_REPORT.md)

**No tested family qualifies for 30 FPS.** On the complete representative workloads, the frozen renderer remains at **3.799 FPS stationary and 3.602 FPS moving**. In shorter instrumented windows the GPU already spends **38.93 / 34.44 ms** outside the two transport dispatches. Even replacing both dispatches with zero-cost work leaves those windows over budget. Reducing the existing renderer to one native sample still took **148.18 / 179.66 ms**. An accelerated ray query alone cannot solve either problem.

The most promising direction is a compact visibility buffer with independent material, light and ray rates, hierarchical integration of the existing six-pass data, and a bounded closest-hit interface. Keep **4× MSAA** for coverage and as the supported reference. The design still needs to demonstrate a fast way to preserve spatially varying finite lights and sharp reflections within the remaining memory. Faster native ray queries also disagreed at geometry boundaries. **This is a research recommendation. Production implementation, an AA change, Phase 43 approval and publication have no authorization here.**

## Baseline and preservation

The local branch, local tracking ref `origin/pre-editor/refactor` and peeled tag `pre-editor-bistro-night-integrated-checkpoint` agree at `d4a473bc5f2f5a5860588bf5fe36487434e02a81`. The [published checkpoint](../../../pre-editor-checkpoints/bistro-night-integrated-checkpoint.json), [publication receipt](../../../logs/pre_editor/bistro-night/release-checkpoint/published.json) and later [Owner Visual Reference PASS](../BISTRO_NIGHT_OWNER_VISUAL_ACCEPTANCE.md) remain independent. The [signed-off settings and identities](../active/BISTRO_NIGHT_OWNER_VISUAL_ACCEPTANCE_01.json) concern only the six-pass visual implementation. Performance remains INCOMPLETE under condition 3. Phase 43 remains REJECTED & UNPUBLISHED under the [remediation roadmap](../proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md).

- **Stage 0** raised C: free space from 23.066 to 54.348 GiB, a net 31.282 GiB on 936.177 GiB. No worktree or project directory was removed. Only verified private caches, duplicates and AutoPCH were retired. Superseded readbacks were losslessly archived and closed build products compressed. [Before and after checks, recovery instructions and retained consumers](DISK_CLEANUP_REPORT.md) cover 7,166 identities and 16 legacy checks. The external SSD was left alone.
- **Stage 1** used private copies, the existing GELM/GEHF pair and original 47,477.69-second bake. There was no new bake. After removing the study's byte-identical DLL and asset copies, 50.84 GiB remained free including research outputs. The [final verification](../../../logs/pre_editor/realtime-lighting/finish.json) matched the opening snapshot. [Local recovery](experiments/README.md#local-storage) retains the original evidence and explains private cache warm-up.
- **Platform** was the RTX 3070 Laptop, 8,192 MiB, driver 610.88, production OpenGL 4.6, native 1920 × 1080, Full geometry and textures, 16× AF, High contact-hardening shadows, High Fidelity, +8 EV Filmic. All ordinary settings and executables stayed in place. Only isolated AA probes changed sample count in memory.

## 1. Whole-frame budget

### Measured full workloads

The [final six-pass route](../bistro_night/PERFORMANCE.md) has 162 matched poses including transitions. Each group uses total completed intervals divided by elapsed time. Two holds and four free-camera paths have 20 timed intervals each. [Rate calculation](../../../logs/pre_editor/bistro-night/assessResident/result.json) · [Frame clocks and pass queries](../../../logs/pre_editor/bistro-night/costResident/report.json).

| Workload | Count | FPS | Mean ms | P95 / P99 ms | Opaque / masked GPU ms | Time to remove | Required gain |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Stationary | 40 | 3.799 | 263.26 | 336.00 / 336.26 | 231.85 / 32.16 | 229.92 ms | 7.90× |
| Moving | 80 | 3.602 | 277.62 | 384.43 / 406.68 | 243.77 / 32.89 | 244.29 ms | 8.33× |

The [ordinary installed café](../../../logs/pre_editor/bistro-night/measureResident/report.json) took 335.36 ms over 84 frames, 2.981 FPS. The prior forward path took 668.00 / 703.03 ms on the full route. The retained optimizations already delivered about 2.5×. The smaller field's ablations and per-pass estimates do not price the final 27,514,010-site field.

### Measured attribution on the final field

[Ordered timestamps](../../../logs/pre_editor/realtime-lighting/field1/ledger.json) in an isolated Release Editor measured positions 11–16 in each window, 12 stationary and 24 moving intervals. They cover 1,591 scene draws at the same settings. The script checked the pose, interval, group order and individual pass queries. Captures ran separately after timing. [Two private capture attempts](experiments/README.md#diagnostic-exclusions) produced repeated rows and an unexplained process exit respectively. The earlier timing rows were intact. Only the subsequent address-checked captures supplied surface data. Short samples explain the cost distribution. Their means and tails do not replace the complete route.

| Mean ms | Stationary | Moving |
| --- | ---: | ---: |
| Visibility, coverage, depth and ownership | 10.255 | 8.736 |
| Material replay, setup, clears and surface writes | 27.764 | 24.215 |
| Finite lights, indirect reconstruction and combine | 148.550 | 146.626 |
| Geometric reflection and hit radiance | 75.303 | 111.141 |
| Resolve | 0.323 | 0.319 |
| Main Editor UI draw | 0.091 | 0.090 |
| Other measured GPU work and gaps | 0.501 | 1.074 |
| **Marked GPU span** | **262.787** | **292.202** |
| **Span excluding light and ray dispatches** | **38.934** | **34.435** |
| **33⅓ ms less that remainder** | **−5.601** | **−1.101** |
| Wall interval | 262.789 | 294.818 |

The moving residual includes 0.577 ms of picking. Resource reads, dependent stalls, cache effects and adjacent memory barriers are charged to the measured intervals. The timestamps do not separately identify DRAM time, register spills or driver stalls. On the CPU, opaque plus masked submission took 5.479 / 5.786 ms, Editor UI 0.866 / 0.787 and present 250.717 / 280.912. Present overlaps GPU execution. Adding these to the GPU span would double count. Wall minus GPU span was +0.001 / +2.617 ms on average and changed sign by view because of pipelining.

The café leaves only 5.16 ms for both dispatches. The terrace and window turn exceed the frame allowance by 16.36 and 18.13 ms even before those dispatches. An optimistic fourfold cut to both dispatches with the same remainder gives **94.90 / 98.88 ms** by arithmetic. Removing work can change overlap. The subtractions describe the observed schedule only.

### Proposed allocation, in milliseconds

| Geometry and visibility | Materials | Direct + indirect | Reflections | AA, tone, resolve | Queues, access and synchronization | Editor | Critical-path margin | Total |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 4.00 | 5.00 | 8.50 | 8.00 | 1.50 | 2.00 | 1.00 | 3.33 | **33.33** |

These are **design limits**, with no projected FPS claim. Each pass owns its normal reads and writes. Charge separate packing, ownership transfer, barriers and waits only once. Include picking, transparent work, resource lifetime, submission, UI and presentation in a simultaneous end-to-end check. Direct plus indirect would need about **17.5× / 17.3×**, reflection **9.4× / 13.9×** and visibility plus material **4.2× / 3.7×** versus these short samples. No measured combination supplies all three gains.

## 2. Three architecture families

| Family | Representative test | Disposition |
| --- | --- | --- |
| A · 4× visibility with fewer shading jobs | Compact the actual sample records, keep full frequency on disagreements, test both finished light and individual stencil terms | Retain coverage and decoupling. Sharing only inside today's replay misses the required gain. Replace replay itself. |
| B · Native 1× or 2× plus reconstruction | Real Editor sample patterns and measured spatial filters on ten full views | Faster 1× still exceeds the target several times over. No tested filter justifies changing defaults. |
| C · Split current-frame transport with accelerated geometry | Identical real software, hardware triangle and hardware box queries plus independent radiance reconstruction | Large query speedup, unresolved closest-hit differences, storage and handoff. Keep a backend-neutral hit contract and an OpenGL fallback. |

These tests examine overlapping work. Do not multiply their speedups or add medians from different captures into a synthetic production frame. They support a combined design with three independent decisions per covered sample. Determine the visible surface, determine which material and incident-light terms can be shared, then determine which directional queries must be executed.

### A. Decoupling and finite lights

Today the [submission path](../../../GEngine/src/Renderer/FrameSubmission.cpp#L4136) records winners separately for opaque and masked groups. It replays the material draws in four fixed-viewport scissored bands per group. Each band stores seven RGBA32F layers per sample before [separate reflection and light evaluation](../../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag#L3095). There are 8,294,400 coverage positions before cutouts and overlap. Merely caching one color per primitive would erase variation in normals, material textures, visibility fractions, emission and reflected direction.

[Validated surface records](../../../logs/pre_editor/realtime-lighting/field3/samples.json) cover a fixed 8 × 8 patch in each 32 × 32 region, 130,560 pixels per camera. Fourteen poses supplied 7,311,360 strata. The window midpoint appeared twice and was counted once. The [GL queue comparison](../../../logs/pre_editor/realtime-lighting/queue1/summary.json) used all three original field buffers, cleared recorded secondary and final color, then recomputed the current samples. Its full control agreed within one display code at every tested pixel. It covered 6,777,296 active samples and 1,670,225 reflection jobs across 13 distinct views.

| Experimental change | Direct jobs saved | Sum of batch medians, ms | Mean RGB error | Pixels over 8 | Worst channel |
| --- | ---: | ---: | ---: | ---: | ---: |
| All lanes and original rays | 0 | 249.33 | 0 | 0 | 0 |
| Guarded reuse of direct and indirect | 3.40% | 251.26 | 0.006 | 0 | 5 |
| Reuse on the same oriented side alone | 62.87% | 220.32 | 1.026 | 59,915 | 207 |
| One glossy ray per stratum, retain mirror | 0 | 99.70 | 0.040 | 2,789 | 146 |

Each row sums 13 medians of five warmed GPU runs through classification, integration, reflection and resolve. These are sparse batches without geometry, material generation, Editor or presentation. Patch selection, active lanes and divergence preclude scaling by area. Errors compare against the full control on a 0–255 display scale. Counts use maximum absolute channel error per pixel. **Eight codes is a diagnostic, never an acceptance threshold.**

A [second direct test](../../../logs/pre_editor/realtime-lighting/basis1/summary.json) retained each lane's interpolation weights, diffuse multiplier, emission and indirect response. It shared only the four site sums for incident diffuse factors and specular response at a representative point, normal and view. The same frame's secondary term was held fixed on both sides. Restricting reuse to a common non-contact stencil and rough materials with close normal, roughness, F0 and diffuse saved 8.92% of 3,121,618 direct shading jobs. The six batch medians totaled **43.67 ms versus 40.83** with full evaluation, maximum error three. Permitting differing materials on those rough stencils saved 30.98% of jobs and took **35.70 ms**, but 6,456 pixels exceeded eight codes and the worst differed by 142. The issue extends beyond interpolation weights. Evaluating the BRDF at a single representative direction remains unsafe.

**Recommendation.** Store exact per-sample visibility first. Keep the same viewport, depth, stencil, cutout texture footprint, backface, partial coverage and draw order. Build compact tile lists of unique draw, instance, primitive and side records. Reconstruct perspective-correct attributes at actual sample positions and retain analytic projected UV gradients for 16× AF. Material and light reuse require separate tests. Preserve sample shading at discontinuities, on alpha detail, thin surfaces, high normal variation, grazing views, narrow lobes, contact grids and emissive detail. Only coalesce proven equivalent work. If a surface cannot reproduce the raster result, route it to the existing full-quality path. This follows [decoupled sampling](https://research.nvidia.com/publication/decoupled-sampling-graphics-pipelines) and the [visibility buffer](https://jcgt.org/published/0002/02/04/paper.pdf). Respect sample-qualified inputs, derivative helper execution, image ordering and explicit barrier scope in [OpenGL 4.6](https://registry.khronos.org/OpenGL/specs/gl/glspec46.core.pdf) and [GLSL 4.60](https://registry.khronos.org/OpenGL/specs/gl/GLSLangSpec.4.60.html).

**Change the representation of repeated light work.** The [current integrator](../../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag#L2794) already gathers identical records for 132 finite emitters over four or eight taps, including direction corrections, color and partial visibility. A light list alone leaves this cost. Derive a spatial and directional hierarchy from existing records. Group smooth, compatible source regions in linear RGB, preserve flux and angular extent, and store conservative residual bounds. Reuse view-independent decoding, visibility and incident directional terms. Evaluate each material's current response. Refine any group whose error could matter under the pixel's normal/view cone, roughness, exposure and projected footprint. Descend to the original finite integral at contacts, horizon crossings, occlusion changes, tinted apertures and sharp highlights. All energy belongs either to a group or to its descendants, exactly once. A failed bound requires refinement.

Use [Lightcuts](https://research.cs.cornell.edu/lightcuts/) and [PBRT light sampling](https://www.pbr-book.org/4ed/Light_Sources/Light_Sampling) for hierarchy and error reasoning. A probability of selection does not bound the error of omitting a light. [LTC](https://eheitzresearch.wordpress.com/415-2/) and its [public fit](https://github.com/selfshadow/ltc_code) merit a conditional fast path for suitable polygonal lobes. They supply neither the measured occlusion nor the original clipped angular distribution. Validate against the 16-segment GGX integral before substitution. No hierarchical error bound, compression ratio or LTC speedup has been demonstrated here.

### B. Native anti-aliasing and temporal options

The [1×](../../../logs/pre_editor/realtime-lighting/n1/ledger.json) and [2×](../../../logs/pre_editor/realtime-lighting/n2/ledger.json) probes used the original forward evaluator. Their read-only scene copies changed only sample count after parsing. Reducing the rate also changes the number of reflection strata and the forward versus replay path. It cannot isolate the cost of AA alone.

| Focused Editor path | Stationary wall ms | Moving wall ms | Peak managed MiB | Minimum board free MiB |
| --- | ---: | ---: | ---: | ---: |
| Native 1× | 148.18 | 179.66 | 5,971.03 | 1,458 |
| Native 2× MSAA | 254.89 | 298.06 | 6,018.49 | 1,342 |
| Reference 4× MSAA | 262.79 | 294.82 | 6,336.58 | 1,093 |

The timings exclude image copies. Board minima include capture. There were no managed refusals or live charges on exit in these three runs. The moving 2× result illustrates why halving coverage does not guarantee a proportional improvement.

[Ten matched native views](COMPARE.html) use the original display response and the [public SMAA shader and lookups](https://github.com/iryoku/smaa) with the High preset. Post 2× filters the already resolved 2× image. [SMAA S2x](https://www.iryoku.com/smaa/) processes each actual 2× sample separately with the appropriate lookup indices and blends in linear light after individual display transforms. GL positions were (0.75, 0.75) and (0.25, 0.25). The row convention maps these to the filter's pattern without resampling. [Measured filter times](../../../logs/pre_editor/realtime-lighting/postTiming/times.json) are medians of ten per-view medians, 15 warmed GPU repetitions per mode. Exclude uploads, separation, readback and the renderer. S2x includes its two tone maps. The second timing pass reproduced all 30 output images byte for byte.

| Method | Filter ms | RGB to Cycles | RGB to 4× | High-frequency error to Cycles | Detail vs 4× | Motion error to Cycles |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 4× reference | — | 3.764 | 0 | 1.463 | 100% | 2.982 |
| Native 1× | — | 4.304 | 1.245 | 2.086 | 104.2% | 3.524 |
| SMAA 1x | 0.226 | 4.067 | 1.088 | 1.778 | 86.2% | 3.192 |
| 2× MSAA | — | 3.987 | 0.803 | 1.726 | 98.3% | 3.158 |
| Post 2× + SMAA | 0.224 | 3.965 | 0.936 | 1.680 | 78.8% | 3.188 |
| SMAA S2x | 0.570 | 3.823 | 0.961 | 1.609 | 82.1% | 3.105 |

[Image metrics](../../../logs/pre_editor/realtime-lighting/aaMetrics/metrics.json) average absolute 8-bit display errors by view. High frequency is luma minus a Gaussian blur of σ 1.35 pixels. Detail is the ratio of mean absolute high frequency where the reference magnitude exceeds 20. Extra contrast may indicate aliasing. Motion compares signed RGB changes across four approximately 9 cm steps on the matched window track. This measures spatial consistency, with no TAA history, camera-cut or ghosting test. The original [25 matched Cycles views](../BISTRO_NIGHT_OWNER_REVIEW.md) average 3.533 codes. The separate supplied 1200 × 675 NVIDIA comparison is 8.650. The ten-view subset has its own baseline.

- On [glazing](../../../logs/pre_editor/realtime-lighting/spatial1/s2x-glazing.png), S2x improved the Cycles comparison from 3.350 to 3.290. On the [pharmacy sign](../../../logs/pre_editor/realtime-lighting/spatial1/s2x-pharmacy.png), it worsened from 4.099 to 4.527, retaining only 74.1% of strong detail amplitude. Inspect the [4× sign](../../../logs/pre_editor/bistro-night/reviewFrames/pharmacy.png) and [Cycles sign](../../../logs/pre_editor/bistro-night/referenceFull/pharmacy.png). S2x bright-region error on close metal was 6.69 codes against 4×.
- Before filtering, mean absolute linear RGB difference divided by total reference RGB was 3.07% for 1× and 1.95% for 2×. Small signed biases hid local differences. Native 2× came closest to 4× on RGB error. S2x came closest to Cycles among alternatives. Neither qualifies as a replacement.

**Keep all AA options and defaults.** Native TAA and SMAA T2x remain conditional research paths. Jitter visibility at native resolution and compute new lighting each frame. Supply consistent unjittered motion vectors for camera and object transforms, prior depth and coverage, per-view exposure and reliable object identity. Reject invalid reprojection, disocclusions, emissive changes, unstable highlights and history across transparent boundaries. Clamp against the current neighborhood in a consistent color space. Reset on cuts, resize, projection or field changes and viewport reassignment. T2x needs the correct alternating pattern and subsample indices. Give invalid history zero weight. Verify thin wires, signs, foliage, trailing highlights, grain, texture sharpness and cut recovery on continuous motion before judging [temporal AA](https://www.leiy.cc/publications/TAA/TemporalAA.pdf).

[CMAA2](https://www.intel.com/content/www/us/en/developer/articles/technical/conservative-morphological-anti-aliasing-20.html) targets conservative edge processing. Its [public implementation](https://github.com/GameTechDev/CMAA2) would need adaptation and cannot recover missing reflected energy. [Projected-space specular filtering](https://www.jcgt.org/published/0010/02/02/paper.pdf) is useful when the normal distribution is undersampled. Preserve existing filtering and test variance-aware mip footprints, lobe normalization and grazing response. A blanket roughness increase would dim sharp highlights. These alternatives were evaluated analytically only.

#### NVIDIA features and interoperability

NVIDIA lists [RTX 30-series hardware eligibility](https://www.nvidia.com/en-us/geforce/graphics-cards/compare/) for DLAA, Super Resolution and Ray Reconstruction. [NGX](https://docs.nvidia.com/ngx/programming-guide/index.html), its [Vulkan interface](https://github.com/NVIDIA/DLSS/blob/main/include/nvsdk_ngx_vk.h) and the [Streamline programming guide](https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuide.md) provide no documented direct OpenGL path for these features. Generic NGX CUDA entry points do not establish DLSS support for GL textures. A device-specific support query, driver and feature version, application identity, model availability, resource tagging and lifetime checks would be required. No SDK was integrated and no neural timing or VRAM claim follows from hardware eligibility.

| Feature | Feasibility and decision |
| --- | --- |
| [DLAA](https://developer.nvidia.com/rtx/dlss) | Native in and out. Consider only as validated AA after current-frame transport. Needs jitter, current color, depth, motion, camera constants, correct exposure and reset semantics. A second device API, transfers and opaque storage are substantial risks for this budget. |
| [DLSS Super Resolution](https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideDLSS.md) | Optional separate research mode. Lower-resolution input disqualifies it from native 1080p qualification. It does not establish transport feasibility. |
| [Ray Reconstruction](https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideDLSS_RR.md) | Reconstructs noisy ray-traced signals. Requires reliable diffuse/specular albedo, normal, roughness, depth and motion plus reflection motion or specular hit distance and transforms. No validated mapping of this renderer's multi-lobe reflections to those inputs exists. It supplies no traversal and its temporal transport reconstruction falls outside the AA-only history allowance. Exclude it. |

A future feature probe must verify each selected adapter with `slIsFeatureSupported`, account for resource states until the consumer completes, query feature memory such as `slDLSSGetState` and test resets, resize, viewport changes and unsupported-device fallback. Never feed the Editor UI through temporal reconstruction. No frame generation or previous-frame lighting is used or budgeted.

### C. Reflection and hardware acceleration

The [current shader](../../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag#L2873) samples up to 14 deterministic GGX directions per stratum for contributing narrow lobes below roughness 0.48. Four strata can reach 56 glossy directions before horizon rejection. The mirror component has its own directional query. Rough surfaces already have a broader directional response. In the sparse metal batch the one-ray trial fell from **80.48 to 12.21 ms**, but 2,103 pixels exceeded eight codes and the worst error was 146 at (396, 631) in top-left coordinates. Preserve chrome, reflected bulbs, glazing, off-screen shapes and cutouts even if mean error looks small.

[Eight batches of real rays](../../../logs/pre_editor/realtime-lighting/rays1/report.json) span café, street, terrace, close metal, scooter, glazing, flowers and a reverse view. They contain 673,746 mirror and 645,419 glossy rays, including 28,826 reference misses, 10,517 emitter hits and 58,800 masked hits, against all 2,832,120 triangles. Dense metal and scooter use every eighth and second 8 × 8 block respectively. The same rays went to all implementations. Direction bucketing within 16,384-query groups increased software time including radiance from 28.46 to 32.49 ms even before sorting cost. Results were identical. Retain local order.

| Query implementation | Query ms | GL radiance ms | Changed hits | Mirror / masked disagreements | Same hit, Δt over 1 mm | RGB error over 10⁻⁵ |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [GL software BVH](../../../logs/pre_editor/realtime-lighting/post1/results.json) | 28.016 | 0.416 | 0 | 0 / 0 | 0 | 0 |
| [Native triangles](../../../logs/pre_editor/realtime-lighting/native4/summary.json) | 1.730 | 0.414 | 19 | 11 / 3 | 51 | 16 |
| [Hardware boxes, explicit triangle test](../../../logs/pre_editor/realtime-lighting/boxes1/summary.json) | 7.152 | 0.425 | 7 | 4 / 1 | 31 | 3 |

These are sums of eight warmed five-run GPU medians. The GL geometry-only control preserved all IDs and the separate GL lookup reproduced the original radiance. The **16.19×** native triangle and **3.92×** box ratios measure query throughput for these inputs. Isolated queries start without cross-ray hints. They exclude generation, submission, transfers, interop, queue waits, reconstruction, Editor work and acceleration structure builds. The full shader uses alternate-ray hints and a different execution pattern. No ratio here is a whole-pass multiplier.

The [Vulkan probe](experiments/query.comp) preserved sidedness, owner exclusion, the 8 × 8 opacity mask, emitter flag and closest offered hit. There was one extra native hit and no emitter-flag changes. The maximum absolute radiance error was 0.001144 for native triangles and 0.000748 for boxes. An [independent float64 scan](../../../logs/pre_editor/realtime-lighting/oracle1/oracle.json) over all stored triangles for the **23 contested rays only** found matching face and side for 18 native results, 6 box results and 4 software results. These counts can overlap. They cannot estimate global accuracy. Terrace ray 76,934 returned distance 22.734 in GL and boxes, 7.284 in native triangles, and 7.284 on a different face in double precision. None matched the oracle's face. Reconstructing vertices from stored edges, numerical precision, shared boundaries and traversal order require an explicit tie and robustness policy. Blindly enforcing either implementation's IDs would be unsafe.

**Recommendation.** Use one current-frame ray interface with origin, range, direction, owner, masks, lobe and stable sample index. Return first valid oriented hit, primitive, distance, barycentrics and emitter classification. Separate diffuse hit radiance from traversal. Reference visibility uses two-sided cutouts, self exclusion, the geometric horizon and the original miss policy. A glossy emitter hit occludes farther geometry while direct integration owns that emitter's energy. A mirror hit includes emission and removes the corresponding direct weight. Keep normalized Fresnel, visibility and roughness transitions. Preserve precomputed reflection and material paths on other fields.

Use exact geometric rays for mirror, tight lobes, silhouettes, contact and high angular variance. For broader responses, investigate spatially valid directional radiance with an explicit error bound over the lobe footprint. Keep visibility and radiance separate. Refine where parallax, visibility, emitter extent or energy variance breaks the bound. Use current depth or screen-space hits only as verifiable candidates for a tighter search distance. A nearer hidden occluder can be missing from screen space. Perform the unrestricted geometric fallback on miss or uncertainty. Screen-only reflection, a fixed low ray count everywhere and temporal reuse of lighting are rejected.

Compact active jobs by tile and work type. Dispatch bounded ray waves instead of a monolithic material and traversal shader. Compare any future conservative outward-rounded wide BVH with the compact escape-link tree, including per-thread stack pressure, overflow fallback, mask tests and cache traffic. [GPU traversal efficiency](https://research.nvidia.com/publication/2009-08_understanding-efficiency-ray-traversal-gpus), [compressed wide BVHs](https://research.nvidia.com/publication/2017-07_efficient-incoherent-ray-traversal-gpus-through-compressed-wide-bvhs), [wavefront scheduling](https://research.nvidia.com/publication/2013-07_megakernels-considered-harmful-wavefront-path-tracing-gpus) and [PBRT Chapter 15](https://www.pbr-book.org/4ed/Wavefront_Rendering_on_GPUs/Mapping_Path_Tracing_to_the_GPU) support the tradeoff. Additional queues cost bandwidth. Different register use can reduce occupancy. Split only where measured divergence or live state justifies the traffic. The [Ampere tuning guide](https://docs.nvidia.com/cuda/ampere-tuning-guide/index.html) informs these checks. No new wide BVH or claimed occupancy measurement is included.

#### OpenGL boundary

The [local GL extension inventory](../../../logs/pre_editor/realtime-lighting/gl-features.json) exposes Win32 external memory and semaphores. Core GL 4.6 has no ray-query stage. The independent Vulkan device reported [ray queries](https://docs.vulkan.org/refpages/latest/refpages/source/VK_KHR_ray_query.html), [acceleration structures](https://docs.vulkan.org/refpages/latest/refpages/source/VK_KHR_acceleration_structure.html) and import/export feature bits for the tested opaque Win32 storage-buffer and semaphore handles. The default loader returned `VK_INCOMPLETE` even in adapter enumeration. The successful diagnostic processes excluded the implicit AMD switchable-graphics layer with a [child-only loader filter](https://github.com/KhronosGroup/Vulkan-Loader/blob/main/docs/LoaderLayerInterface.md). No installed layer, system setting or engine backend changed. This machine-specific workaround is unsuitable as a production dependency.

A future interop path must match GL and Vulkan device identity, check each handle, usage, alignment, layout and ownership rule, import each store once, and bound in-flight buffers. GL packs current rays, signals and flushes. Vulkan waits, acquires, queries, releases and signals. GL waits and consumes hits before reuse. Protect cross-context retirement, failure, cancellation and device loss. Avoid a CPU readback or blocking wait per tile. [Khronos external objects](https://registry.khronos.org/OpenGL/extensions/EXT/EXT_external_objects_win32.txt), [Vulkan interoperability](https://docs.vulkan.org/guide/latest/extensions/external.html) and [ray traversal rules](https://docs.vulkan.org/spec/latest/chapters/raytraversal.html) constrain this path. Buffer flags alone say nothing about image compatibility or actual wait time.

At 32 bytes in and 16 out, one query per native pixel represents 94.92 MiB of payload. Explicit device copies in both directions read and write about 189.84 MiB in addition to production and consumption. A shared buffer avoids that duplication but still incurs memory traffic and handoffs. At one query per pixel, 65,536-entry batches need 32 waves. A hypothetical 2 ms total queue allowance leaves at most 62.5 µs per serialized round trip **before** packing and other synchronization. More rays tighten the limit. These are byte counts and a time ceiling. No shared-buffer transfer, semaphore latency or interop frame has been measured.

## 3. Capacity, bandwidth and lifetime

The [six-pass installation](../bistro_night/INTEGRATION.md) charges 85.36 MiB for the base and 1,977.59 MiB for three GEHF stores. Geometry, transport and reflection account for 108.04, 1,578.62 and 290.93 MiB respectively. The complete route peaked at 6,334.90 MiB managed and 6,925 MiB board, with **1,093 MiB minimum free**. The ordinary café reached 1,091 MiB. Above the 1,024 MiB reserve that leaves 69 / 67 MiB. With the retained 64 MiB optional replay margin it leaves only **5 / 3 MiB** at those samples. These device-wide readings can miss brief peaks. They confer no standing right to allocate.

Preserve the [residency calculation](../gpu_residency/BUDGET.md) and the [post-first-draw admission check](../bistro_night/PERFORMANCE.md#why-the-buffer-decision-changed). On this device the basic growth limit in MiB is `max(0, min(8192 − live charges, available device memory) − 1024)`. Continue to check the stricter applicable margin. Do not add correlated process, board and managed peaks. Count staging, retained generations, context allocations and pending GPU retirement. Recheck after preparation, first-use fence, transition, resize and cancellation. On failure retain or return to a current full-quality path. Resource pressure must never silently change quality.

| Store or transaction | Size in MiB | Interpretation |
| --- | ---: | --- |
| 4× R32UI owner + 480 × 1080 × 4 × 7 RGBA32F | 31.64 + 221.48 | Current 253.125 MiB replay allocation |
| Same material payload across full screen | 885.94 | Avoid. At full coverage a single material write and read move 1.73 GiB of logical data per layer before cache or compression effects. |
| One extra 32-bit plane at 1080p | 7.91 single / 31.64 at 4× | Even one single-sample plane exceeds the observed post-margin slack. |
| Two 4× 32-bit planes, one 64² × 4 × 96-byte tile, two 65,536 × 48-byte ray batches | **70.78** | Illustrative replacement, 182.34 MiB lower than replay. Excludes draw tables, overflow, counters and other workspaces. |
| New field data across all 27.51 million sites | 26.24 per byte per site | A 12-byte RGB directional record costs 314.87. Deduplicate by chart, replace existing bytes or use bounded local storage. |
| Software reflection nodes / faces / hit radiance | 56.33 / 129.64 / 104.96 | Existing 1,845,851 nodes. Keep faces and radiance for the conservative comparison. |
| Triangle BLAS + TLAS / build input / scratch | 188.92 / 97.23 / 57.14 | **+132.59** steady if replacing only software nodes and sharing faces. Private query harness tracked 342.57 resident, 472.94 peak. |
| Box BLAS + TLAS / build input / scratch | 101.06 / 64.82 / 205.69 | **+44.73** under the same substitution. Harness tracked 254.70 resident, 501.22 peak. |
| SMAA edge, weight and destination planes | 3.96 + 7.91 + 7.91 | Plus lookup tables, source and intermediate colors. Two separately materialized RGBA16F layers would add 31.64. |
| Native temporal example | 47.46 | Two RGBA16F histories, one RG16F motion plane, one R32F prior-depth plane. Extra validation metadata and current inputs excluded. |
| DLAA example input and output surfaces | 47.46 | Full HDR in/out plus motion and depth. Actual incremental cost depends on aliasing and model storage. RR guides would add 39.55 for packed RGBA16F normal/roughness, two RGBA8 albedos and R32F hit distance. |

This **storage calculation** assumes all listed replacements can retire at the right time. With 182.34 MiB released, a shared-face triangle structure would leave **49.75 MiB** of that saving. One extra byte per lighting site lowers this to 23.51 MiB. Keeping the old nodes resident adds 56.33 MiB. A second face copy adds 129.64 MiB. Either can break the estimate. Cold triangle and box BLAS builds cost 19.52 and 15.05 GPU ms in isolation. They require a separate loading schedule before full residency, or a proven staged build that also fits transitions. Their harness peak excludes the full Editor. Shared resources and aliasing have to be demonstrated. Old stores only earn credit after readers and GPU fences retire. Preserve the [Bistro residency controls](../gpu_residency/BISTRO_QUALIFICATION.md) and [GPU memory review](../GPU_MEMORY_ARCHITECTURE_OWNER_REVIEW.md).

## 4. Existing scenes

The [last paired 600-frame comparisons](../../../logs/pre_editor/bistro-night/legacyFinal/report.json) are controls. None used the new experimental branches. Maintaining existing results and targeting 60 FPS with new reflections enabled are different checks.

| Scene | Before → installed FPS | Installed P95 / P99 ms | Board peak MiB | Managed peak MiB | Mean room to 16.67 ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Sponza | 93.58 → 93.67 | 11.83 / 12.19 | 5,942 → 5,853 | 5,252.25 → 5,178.42 | 5.99 ms |
| Bistro Day | 67.95 → 68.40 | 16.08 / 16.45 | 5,743 → 5,736 | 5,042.23 → 5,041.98 | **2.05 ms** |
| Sun Temple | 155.02 → 157.85 | 7.95 / 9.13 | 3,459 → 3,445 | 2,774.84 → 2,774.84 | 10.33 ms |

The last column subtracts mean installed time from 1000/60. It grants no regression allowance. Day has only about 0.22 ms at P99 to that same threshold. Its sun and shadow work makes indiscriminate new passes especially risky. Sponza stresses textured geometry, masks and residency. Its earlier historical HDR equality check failed in 3/9 views and the old observer itself reproduced just 5/9. Preserve that discrepancy. Temple's earlier transient slowdown makes matched cache state important. [Original visual and timing caveats](../bistro_night/PERFORMANCE.md#existing-scene-comparisons) remain in force.

Select work by available lighting representation, material and geometry capability. Aim for at least 60 FPS with the reflection architecture enabled where practical and preserve the performance of the existing modes. Avoid new allocation, shader variants, context initialization and probes on ineligible paths. Keep the existing sky, static lighting, sun, shadow, environment and reflection behavior. Measure the additional reflection path enabled in each scene against its own native configuration. Compare matched warm holds and navigation, P95/P99, submissions, HDR and display, allocation peaks, opening, cancellation and first use. No legacy scene was requalified in Stage 1.

## 5. Decision and next work

The unresolved obstacle is **simultaneously** reducing visibility and material work to about 9 ms, lighting to 8.5 ms and reflections to 8 ms without losing coverage, energy or closest-hit correctness. The fastest measured intersection kernel addresses only one of these. Broad coalescing, very low ray counts and tested AA replacements all produced measurable local losses. There is no defensible combined FPS projection.

The [Stage 2 plan](ARCHITECTURE_PLAN.md#stage-2-proposal) starts with exact visibility and material reconstruction under the 4× reference. It next tests hierarchical lighting against the original leaves, then current-frame reflection with a strict hit and energy contract. Only after these meet the measured budget together should alternative AA or optional hardware integration advance. The [decision record](ARCHITECTURE_DECISIONS.md) connects these choices to earlier rejected experiments and published research.

The final test remains independent uncapped stationary and moving rates on the full route in the actual Editor, alongside ordinary installation, visual, resource and legacy checks. A new visual decision belongs to the Owner. **Stage 1 ends at the blocker. Stage 2 has not started.**
