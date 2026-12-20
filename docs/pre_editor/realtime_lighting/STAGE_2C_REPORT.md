# Bistro Night · Stage 2C

**19 December 2026 · Local opt-in, ready for Owner visual review.** The retained hybrid averaged **34.98 FPS stationary** and **34.63 FPS in free-camera navigation** over twelve consecutive runs of the original route. Both workload averages cleared 30 FPS on every run. The café and descent still averaged below 30 FPS. Frame times above 33.33 ms remain common in those views.

[Compare native captures](STAGE_2C_COMPARE.html) · [Verification and switches](stage2c/README.md) · [Stage 2B](STAGE_2B_REPORT.md) · [Stage 2A](STAGE_2A_REPORT.md) · [Independent six-pass acceptance](../BISTRO_NIGHT_OWNER_VISUAL_ACCEPTANCE.md)

The selected path uses **local radiance probes and up to two current-frame planar views**. It samples the existing scene's outgoing light. It performs no per-frame BVH traversal, secondary material pass, extra light integration or previous-frame shading. One bounded capture job still uses the original masked geometry at field initialization. The ordinary six-pass implementation, field, installation and 4× default remain available. No rebake, AA change, lower internal resolution, upscaling or generated frames.

On the original short comparison, reflection GPU time fell from **82.70 / 137.20 ms to 1.26 / 1.40 ms** stationary / moving. On the longer route, charging all shared overhead to reflections gives an estimated **4.14 / 4.07 ms**. Warm probe preparation adds **19.56–24.84 ms once**. The cost of this choice is most visible on close chrome, scooter details and reflected lamp edges. The [viewer](STAGE_2C_COMPARE.html) opens on glazing with 2B at left and 2C at right.

## Complete Editor intervals

[Production submission object](../../../logs/pre_editor/realtime-lighting/rcHybridUnit/identity.json) · [Sustained results](../../../logs/pre_editor/realtime-lighting/rcEndurance/results.json) · [Camera records](../../../logs/pre_editor/realtime-lighting/rcEndurance/observed.csv) · [Board samples](../../../logs/pre_editor/realtime-lighting/rcEndurance/board.csv)

Development Release Editor on an RTX 3070 Laptop GPU, 8 GiB, NVIDIA 610.88, OpenGL 4.6, native 1920 × 1080, compact 4× MSAA, Full geometry and textures, 16× AF, High shadows, High Fidelity lighting, +8 EV and Filmic. The retained test host drives the actual perspective camera and observes complete begin-frame intervals including UI and presentation. The primary run links the unmodified submission source without the extra per-stripe timers. The ordinary engine's pass and frame clocks remain enabled. This is a local instrumented Editor host, separate from the installed release.

Each [162-pose route](../bistro_night/PERFORMANCE.md) contains two stationary holds and four navigation windows of 20 measured intervals each. All 42 setup and transition poses run. Following the original protocol, they are outside those six windows. FPS is completed intervals divided by elapsed seconds. Across all 1,944 intervals including transitions the rate was 34.87 FPS. The 12 repetitions included 480 scored stationary and 960 scored moving intervals. The only image readback followed the last repetition.

| Sustained workload | Intervals | FPS | Mean ms | P95 ms | P99 ms | Worst ms | Above 33.33 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| **Stationary** | 480 | **34.98** | 28.59 | 35.84 | 36.20 | 37.05 | 238 |
| Café hold | 240 | 28.64 | 34.92 | 35.96 | 36.27 | 37.05 | 238 |
| Terrace hold | 240 | 44.93 | 22.26 | 23.22 | 23.85 | 23.98 | 0 |
| **Moving** | 960 | **34.63** | 28.88 | 35.32 | 36.30 | 37.38 | 262 |
| Descent | 240 | 29.56 | 33.83 | 35.80 | 36.45 | 37.38 | 149 |
| Street | 240 | 30.39 | 32.90 | 35.65 | 36.45 | 36.72 | 113 |
| Turn | 240 | 52.51 | 19.04 | 21.51 | 22.12 | 22.21 | 0 |
| Scooter | 240 | 33.64 | 29.73 | 31.40 | 31.77 | 32.14 | 0 |

The slowest individual tour still averaged 34.66 / 34.34 FPS for the two groups. Board telemetry with >6,700 MiB used and >85% utilization gave a 1,500 MHz median graphics clock, 89.81 W median power and 84 °C peak across 510 samples. The test covers about 56 seconds of rendered intervals. Longer sessions, user-driven workloads and an ordinary packaged build remain unqualified.

**Remaining deficits.** Mean headroom was 4.75 / 4.46 ms. Group P95 exceeded budget by 2.50 / 1.99 ms. Café needs 1.58 ms and descent 0.50 ms removed just to reach 30 FPS on their means. The adverse street case has only 0.43 ms mean headroom and needs about 2.31 ms at P95. Eliminating even the entire measured café reflection pass would leave a deficit there. Owner visual acceptance of this new path remains open.

## Matched GPU and frame measurements

Pairs below are **stationary / moving**, in ms unless labeled. Full runs use 40 / 80 scored intervals. The shorter Stage 2B protocol uses 12 / 24 and 13 subsequent matched captures. The original Stage 2B report remains intact. A fresh run of the archived Stage 2B host supplies the longer matched control.

| Run | Visibility + materials GPU | Lighting GPU | Reflection GPU | Editor mean | Editor P95 | FPS |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [2B focused](../../../logs/pre_editor/realtime-lighting/lbFinal4x/results.json) | 5.76 / 5.60 | 18.33 / 18.27 | 82.70 / 137.20 | 107.96 / 163.33 | 145.53 / 277.55 | 9.26 / 6.12 |
| [2C focused](../../../logs/pre_editor/realtime-lighting/rcMatched/results.json) | 6.22 / 6.15 | 20.56 / 20.91 | **1.26 / 1.40** | 29.13 / 30.00 | 36.11 / 36.38 | 34.33 / 33.33 |
| [2C reversed captures](../../../logs/pre_editor/realtime-lighting/rcNightRev/results.json) | 6.09 / 6.09 | 20.74 / 21.08 | 1.25 / 1.39 | 29.20 / 30.11 | 35.95 / 36.12 | 34.25 / 33.21 |
| [2B full](../../../logs/pre_editor/realtime-lighting/rcBaseline/results.json) | 5.69 / 5.68 | 18.61 / 18.43 | 83.97 / 116.00 | 109.19 / 141.57 | 146.05 / 247.69 | 9.16 / 7.06 |
| [2C full A](../../../logs/pre_editor/realtime-lighting/rcTourA/results.json) | 6.17 / 6.13 | 20.99 / 20.67 | **1.28 / 1.38** | 29.39 / 29.65 | 36.42 / 35.68 | 34.03 / 33.72 |
| [2C full B](../../../logs/pre_editor/realtime-lighting/rcTourB/results.json) | 6.19 / 6.10 | 20.95 / 20.65 | 1.27 / 1.37 | 29.36 / 29.60 | 36.66 / 36.00 | 34.06 / 33.79 |

**Street remains adverse.** The original focused 2B street measured 206.18 ms of reflection and 244.72 ms per frame. The fresh full-route 2B street measured 128.57 ms and 164.57 ms, with 264.01 ms P95 frame time. The selected focused street took 1.23 ms and 35.14 ms. Full A and B took 1.18 ms of reflection each and 33.67 / 33.61 ms per frame, slightly below 30 FPS in both instrumented runs. The sustained run above is the separate submission-code check. All results are retained.

### What the reflection budget includes

[GPU timestamps](../../../logs/pre_editor/realtime-lighting/rcTourA/markers.csv) cover every dispatch of all 20 stripes. Consecutive boundaries include work submission gaps and barriers. Final readback of the query results, image grabs and diagnostic counters occurs after timing. The historical marker named `ray` now ends the current reflection and composite kernel. The ordinary MSAA resolve is unchanged and stays in the Editor interval.

| Full A, GPU ms | Stationary | Moving |
| --- | ---: | ---: |
| Transition from primary visibility and reset | 0.006 | 0.005 |
| Current coverage, plane selection, culling and ordered packing | 0.089 | 0.095 |
| Native projected visibility, raster state and transition | 0.140 | 0.180 |
| Bind maps and counts | 0.001 | 0.001 |
| Probe evaluation, planar hit reconstruction, Fresnel, composite, HDR store and stripe barriers | 1.026 | 1.080 |
| Final ordering and last-use fence | 0.013 | 0.014 |
| **Recurring reflection total** | **1.276** | **1.376** |
| Reflection P95 | 1.503 | 1.939 |

Lighting owns the broad indirect weight and staging of the base color. The material pass writes the uncovered-lane sentinel. Their fused costs cannot be separately timestamped. Charging **all** additional visibility, material and lighting time relative to the full 2B control to the hybrid gives **4.14 / 4.07 ms** for A and **4.10 / 4.01 ms** for B. This is a sensitivity estimate including run variance, calculated as the new three-pass sum minus the old visibility, material and lighting costs. Adding one generation spread across 162 rendered intervals gives **4.29 / 4.23 ms** for A. There is no double charge in the measured totals. The 5–6 ms engineering budget is credible in steady use. First use is substantially more expensive.

The visibility and material stage stays inside 9 ms. The full A lighting delta is +2.37 / +2.24 ms. The narrower working set incurs more refills and stripe overhead. Claim, fill, reconstruction and refinement cost 6.00 / 5.96, 4.52 / 4.25, 6.57 / 6.18 and 3.91 / 4.28 ms respectively. Lighting retains most of Stage 2B's improvement over 134.71 / 129.49 ms but still exceeds its 8.5 ms target by 12.49 / 12.17 ms. No independent lighting optimization or lower-AA campaign was run.

| Most constrained windows | Full A visibility + materials | Full A lighting | Full A reflection | Including shared cost, A / B |
| --- | ---: | ---: | ---: | ---: |
| Café | 6.56 | 27.18 | 1.07 | 4.44 / 4.45 |
| Descent | 6.40 | 25.29 | 1.12 | 4.24 / 4.15 |
| Street | 6.49 | 24.42 | 1.18 | 4.37 / 4.31 |

Each final-column estimate subtracts the same window's 2B visibility, material and lighting time. The largest direct reflection cost was on the turn at 1.88 ms in full A. That window had ample frame headroom. The hardest windows spent 24–27 ms on lighting.

## Architecture decision

The [entry snapshot](../../../logs/pre_editor/realtime-lighting/rcEntry/snapshot.json) binds the unpublished 2A and 2B work, 2B observer, installed program, original shader and product identities. Work continued on those files, with the published d4a473b checkpoint left in place. No rendering-backend migration or additional scene-specific code was needed.

| Decision | Evidence |
| --- | --- |
| **Local probes alone** | [First integrated run](../../../logs/pre_editor/realtime-lighting/rcMaps/results.json) reached 36.86 / 35.53 FPS with 1.30 / 1.35 ms of recurring reflection. [Images](../../../logs/pre_editor/realtime-lighting/rcMaps/quality.json) showed boxy highlights, loss of lamp shapes and weak façade detail. On average 13,635 pixels per image changed by more than 32 display codes relative to 2B. The largest connected change covered 21,895 pixels. |
| **Current-frame screen-space tracing with fallback** | [Projected 1,319,165 recorded ray samples](../../../logs/pre_editor/realtime-lighting/rcEntry/coverage.json) from the original cameras. Only 17.91% of glazing, 6.48% of reverse, 16.58% of close-metal and 4.14% of scooter **mirror hits** projected inside the current view. Glossy hits reached 31.14% on metal and 44.90% on the scooter. Street mirror hits reached 100%. These are angular coverage ceilings before depth, backface and occlusion rejection. The reverse sample held 96.21% of recorded mirror energy inside the view despite low hit coverage. Counts and energy describe different limitations. This screened SSR as a weak fix for the missing detail. No SSR kernel or performance claim. |
| **Probes with selective planar visibility** | The [first hybrid](../../../logs/pre_editor/realtime-lighting/rcPlanes/results.json) restored glazing detail at 1.50 / 1.55 ms. [Its image error](../../../logs/pre_editor/realtime-lighting/rcPlanes/quality.json) fell to 0.213 codes per channel from 1.168 for probes alone. The final version fits receiver normals from vertex and material data, constrains interpolation at triangle edges, attenuates blocked probes and uses stable draw order. |

This was two integrated designs and one analytical screen-space assessment. The current-frame workload does not issue selective geometric rays. The remaining visible errors did not justify another BVH path or a fourth option.

### Data flow and energy split

1. **Prepare once per admitted generation.** Sample up to 512 triangle centroids per draw, with texture-driven roughness, positions, geometric and mapped normals. The survey found 31 of 1,591 draws with smooth samples. Favor large low-roughness surfaces, separate nearby placements and offer multiple exterior locations around curved geometry. Neither the camera nor asset names choose probes. Fill up to 32 local 80² cubemaps using 1,228,800 bounded directions in this scene. Reuse the authenticated geometry, opacity masks, sidedness, interpolation stencils and packed outgoing radiance. This is a visibility query against the existing solution, with no additional lighting bake.
2. **Filter directional radiance.** The base RGBA16F level records RGB and signed radial range. A negative sign identifies a hit on an emitter. Four box-filtered mip levels exclude emitter radiance while retaining the hit distance. Select a level from roughness squared. Use the two best nearby probes with a penalty for probes behind the shading normal. Intersect a finite sphere, adjust once from stored depth and limit that adjustment across discontinuities. Compare receiver distance to the probe depth to damp intervening leaks. This approximates local occlusion and roughness filtering. The mip chain is not an exact GGX convolution.
3. **Generate current planar visibility.** Group coherent near-mirrors into at most 16 planes. Sample zero of the current 4× owner buffer, read every fourth pixel on both axes, estimates plane coverage. Select up to two planes, fading to probes when insufficiently prominent or near a slot change. Reflect the camera using the fitted material normal, clip against the geometric plane, cull spatially ordered 64-triangle blocks and rasterize one indirect draw. Both views share a native one-sample face ID and depth pair. Overlaps use the receiver ID at sample zero. Winding, sidedness and the existing 8 × 8 cutout masks are honored. The [recorded views](../../../logs/pre_editor/realtime-lighting/rcMatched/projected.csv) used 0–4,941 instances, with 4,854 at glazing and none at flowers or pharmacy. The original 2,832,120 triangles remain available.
4. **Shade once, then add the narrow response.** Stage 2A supplies four current strata. Stage 2B integrates direct diffuse, direct specular and indirect diffuse, preserving surface emission. For roughness ≥0.48 the broad indirect response finishes the lane. Smoother lanes recycle the emission slot for the unrounded base, including the weighted broad term. The last dispatch computes the real view-dependent reflected direction, uses the projected face when compatible, corrects the lookup once, constrains interpolation to that triangle and reads the outgoing field once. Spatial probes cover curved, glossy and unselected receivers. The result is added before the usual HDR clamp and MSAA resolve.
5. **Keep finite light energy separate.** The original mirror blend through roughness 0.045 reduces the direct specular weight only on valid mirror directions. Only the sharp fraction can include emitter hits. Glossy levels exclude those emitters. A Fresnel term and approximate masking response weight local radiance. The narrow and broad weights sum to one through the 0.12–0.48 transition. No final-frame color feeds the field. Reuse ends with the admitted field or resource generation. Camera motion rebuilds visibility and evaluates current radiance without history.

## Fidelity and motion

[All image metrics](../../../logs/pre_editor/realtime-lighting/rcMatched/quality.json) · [13-view comparison](STAGE_2C_COMPARE.html) · [Reverse order](../../../logs/pre_editor/realtime-lighting/rcNightRev/results.json)

The table compares the selected opt-in to the retained 2B geometric evaluator. Display MAE is mean absolute RGB change on an 8-bit scale. HDR error is absolute mean RGB difference divided by mean reference RGB, before display mapping. Changed pixels have a difference greater than 32 in any display channel. Every metric uses full native captures at matching lenses and poses.

| View | Display MAE | HDR error | Changed pixels | What to inspect |
| --- | ---: | ---: | ---: | --- |
| [Café](../../../logs/pre_editor/realtime-lighting/rcMatched/cafe.png) | 0.051 | 0.056% | 557 | Small window and door highlights |
| [Street](../../../logs/pre_editor/realtime-lighting/rcMatched/street.png) | 0.020 | 0.017% | 225 | Right-hand glazing and distant lamp edges |
| [Terrace](../../../logs/pre_editor/realtime-lighting/rcMatched/terrace.png) | 0.167 | 0.276% | 1,287 | Reflected bulb outline and nearby dark features |
| [Close metal](../../../logs/pre_editor/realtime-lighting/rcMatched/metal.png) | 0.665 | 0.199% | 9,318 | Smoother chrome, brighter pockets below the fender, altered headlamp detail |
| [Scooter](../../../logs/pre_editor/realtime-lighting/rcMatched/scooter.png) | 0.191 | 0.241% | 3,325 | Stand and rack reflections lose local detail |
| [Glazing](../../../logs/pre_editor/realtime-lighting/rcMatched/glazing.png) | 0.253 | 0.804% | 1,837 | Lamp edge shift and isolated holes, with façade and planters still visible |
| [Reverse](../../../logs/pre_editor/realtime-lighting/rcMatched/legacyreverse.png) | 0.180 | 0.119% | 1,255 | A thin changed band under the reflected globe |
| All 13, equal view weights | **0.183** | **0.329%** | **1,798** | Full-image averages hide localized changes |

- **Chrome remains the most conspicuous compromise.** The grazing and rack crops have MAEs of 1.51 and 1.55. The close view lifts 4,459 previously dark pixels by over 32 codes. Lower-guard facets also appear in the original 2B view. The new spatial approximation changes brightness and placement around them. The strongest connected change spans 991 pixels at the reverse lamp rim. A single channel can differ by 247 codes.
- **Planar coverage is intentionally limited.** The projected target has one winner per pixel. Real 4× receiver positions share that winner before correction. Thin reflected silhouettes and partial occluders can move or break by a few pixels. The fallback limits sharp radiance to 0.008 per channel in this field to suppress oversized sub-texel lamp squares. This can understate very bright small mirrors. A fitted plane, coarse selection grid, bounded probe count and depth heuristic cannot guarantee room isolation, exact parallax or seamless transitions on every scene.
- **Against the Owner reference**, display MAE was 1.065 and relative HDR error 0.582%. Edge response was 97.67% of the Owner capture on its high-frequency mask. On the 12 available Cycles views, display MAE was 4.315 for 2C, 4.228 for 2B and 3.783 for the Owner renderer. Reverse has no Cycles match.
- **Motion.** Four signed frame changes across pan 00, 04, 08, 12 and 16 differed from Cycles by 3.393 codes versus 3.126 for 2B, 2.982 for the Owner and 4.249 with probes alone. The candidate's step error against 2B was 0.423. These sparse comparisons expose displacement and highlight changes. They cannot establish that every moving highlight is artifact-free.
- **Order checks.** Replacing an unordered geometric append with deterministic mask packing removed the observed [30-pixel variation](../../../logs/pre_editor/realtime-lighting/rcReverse/results.json) on the [larger cache](../../../logs/pre_editor/realtime-lighting/rcOrder/results.json). With final storage, 12 views were identical in both HDR and display after reversing the capture sequence. The street differed at one display pixel by at most two codes and at three HDR pixels by at most 0.00000668. The [first](../../../logs/pre_editor/realtime-lighting/rcMatched/traffic.json) and [reversed](../../../logs/pre_editor/realtime-lighting/rcNightRev/traffic.json) sequences had one and two unplaced street requests respectively, recovered by the original complete refinement. No fill queue overflow. The largest observed refill count was 142,113 of 196,608. The [disabled path](../../../logs/pre_editor/realtime-lighting/rcSwitch/results.json) reproduced all ten 2B files for café, street, terrace, close metal and glazing.

## Memory, preparation and retirement

[Selected managed peak](../../../logs/pre_editor/realtime-lighting/rcEndurance/gpu-memory.csv) · [Scene and shader admission](../../../logs/pre_editor/realtime-lighting/rcEndurance/console.log) · [Full A preparation timestamps](../../../logs/pre_editor/realtime-lighting/rcTourA/generation.csv) · [Full B](../../../logs/pre_editor/realtime-lighting/rcTourB/generation.csv)

| Selected GPU storage | Bytes | Role |
| --- | ---: | --- |
| 32 cube probes with all five levels | 13,094,400 | RGBA16F at 80, 40, 20, 10 and 5 per face |
| Placement and receiver table | 131,120 | 32 probe slots, 16 planar groups, 1,591 draw entries |
| Bounds, bit masks, command, two windows and visible batches | 1,781,704 | 44,252 blocks with room for both lists |
| Projected face ID and depth | 16,588,800 | Native R32UI + D32F, reused by both views |
| **Reflection-specific subtotal** | **31,596,024** | **30.13 MiB** |
| Six RGBA32F records × 4 lanes × 96 columns × 1,080 | 39,813,120 | Includes emission slot reused for the base |
| Incident records, two lists, stream and counters | 76,185,632 | 786,432 cache slots, unchanged refill and contact limits |
| 4× owner IDs, draw table and triangle directory | 33,710,992 | Existing 2A data |
| **Complete compact allocation** | **181,305,768** | **172.91 MiB**, down 49.18 MiB from 2B |

The existing 2,073,651,532-byte high-fidelity field stays intact. In particular, its detail buffer provides both capture geometry and outgoing values for projected hits. No duplicate triangle store, shaded secondary scene or full-frame lighting copy. The selected [instrumented](../../../logs/pre_editor/realtime-lighting/rcTourA/gpu-memory.csv) and production-unit runs peaked at **6,254.68 MiB managed**, versus 6,303.86 MiB in the matched 2B control. Active hybrid board peak was **6,872 MiB**, minimum sampled free **1,146 MiB**. The 2B control reached 6,882 MiB and 1,136 MiB free. Board occupancy at launch was [407 MiB for 2B](../../../logs/pre_editor/realtime-lighting/rcBaseline/run.json) and [439 MiB for 2C](../../../logs/pre_editor/realtime-lighting/rcEndurance/run.json). The monitor samples approximately every 100 ms and cannot exclude shorter driver spikes. Completed runs recorded no allocation refusals and zero managed bytes at exit.

- **Preparation.** The material survey reads 127,280 bytes back once. It is followed by CPU placement, upload, block bounds, capture and mip generation. The two full-route observers measured **24.84 / 19.56 ms once**, split into 3.89 / 2.56 ms through placement and bounds, 20.89 / 16.95 ms of capture and 0.066 / 0.061 ms of filtering. These are timestamp spans including the survey round trip. Compilation, initial scene loading and allocation are outside those spans. No refresh during navigation. The first selected host reported 5.48 s of on-demand linking across 13 source programs and four cache hits. Warm observers imported all 17 programs in about 9 ms. A previous smaller-cache trial recorded [166 ms of initialization](../../../logs/pre_editor/realtime-lighting/rcChoice/generation.csv) on first compilation. The selected cold startup is not guaranteed to match a warm capture.
- **Guard and lifetime.** Reserve 1,024 MiB plus the existing 64 MiB safety allowance. Require an additional 64 MiB of forecast headroom for driver allocations when admitting this hybrid. Recheck the ordinary margin after allocation and on continuing frames. An invalidated field, incompatible receiver, material, texture, sample or viewport change retires the cache behind its last-use fence. The route held 2,148 resident handles including two new ones. The selected sustained launch logged one generation and one retirement. Storage lives in memory only.
- **Failed trials preserved.** The [larger allocation](../../../logs/pre_editor/realtime-lighting/rcSustained/exit.json) fell to 1,071 MiB free under pressure and rebuilt 164 times. After introducing a single retirement on pressure and reducing cache residency by 36 MiB, [another run](../../../logs/pre_editor/realtime-lighting/rcSteady/exit.json) dropped briefly to 1,077 MiB. It retired once and stayed on the slow reference. Both were stopped early and are incomplete. Neither crossed the 1,024 MiB reserve. Neither qualifies for timing or clean shutdown.
- **Final storage trade.** [64 columns](../../../logs/pre_editor/realtime-lighting/rcLong/results.json) provided 1,167 MiB minimum free and 32.87 / 32.74 FPS sustained, but [30 stripes](../../../logs/pre_editor/realtime-lighting/rcNight/results.json) raised measured lighting to 23.02 / 23.18 ms. The selected 96 columns need 20 stripes, retain the same 4× inputs, and recover about two milliseconds of lighting while keeping the additional admission check. The historical 128-column 2B variant remains available. No guard was weakened.

## Focused legacy controls

Each link contains a separate pair of complete Editor launches, first 2B then 2C, or the reverse. Each launch settled for 200 intervals and timed 1,000 before the HDR and display grab. Columns always show **2B / 2C**, in milliseconds. The switches were requested. These existing scenes did not admit the new field path.

| Scene and launch order | Mean | P95 | Opaque + masked GPU | Managed peak MiB, both |
| --- | ---: | ---: | ---: | ---: |
| [Sponza forward](../../../logs/pre_editor/realtime-lighting/rcPairSrcHybrid/paired.json) | 10.56 / 10.60 | 11.54 / 11.51 | 9.48 / 9.51 | 5,176.35 |
| [Sponza reverse](../../../logs/pre_editor/realtime-lighting/rcBackSrcHybrid/paired.json) | 11.31 / 11.28 | 12.14 / 12.49 | 10.15 / 10.13 | 5,176.35 |
| [Bistro Day forward](../../../logs/pre_editor/realtime-lighting/rcPairBrcHybrid/paired.json) | 14.86 / 14.96 | 15.86 / 16.45 | 14.41 / 14.52 | 5,039.98 |
| [Bistro Day reverse](../../../logs/pre_editor/realtime-lighting/rcBackBrcHybrid/paired.json) | 14.98 / 14.66 | 16.10 / 15.90 | 14.54 / 14.23 | 5,039.98 |
| [Sun Temple forward](../../../logs/pre_editor/realtime-lighting/rcPairTrcHybrid/paired.json) | 5.20 / 5.04 | 6.20 / 5.76 | 1.92 / 1.92 | 2,772.75 |
| [Sun Temple reverse](../../../logs/pre_editor/realtime-lighting/rcBackTrcHybrid/paired.json) | 5.14 / 4.97 | 5.94 / 5.79 | 1.91 / 1.91 | 2,772.75 |

All six pairs had identical HDR and display bytes, camera settings, draw counts, texture and geometry storage. The minimum sampled free memory across them was 2,198 MiB. The Day forward P95 increased by 0.59 ms and the Sponza reverse P95 by 0.34 ms. Neither shift repeated in the other order. The earlier [Sponza variations](stage2b/README.md#legacy-checks) stand. These holds check for regressions on accepted paths. They give no evidence of new reflections on these scenes.

**Portability.** Placement and plane ranking use surface geometry, material values and current visibility. No asset names or fixed camera locations select the algorithm. The prototype depends on compatible static VDC3 receivers, GEHF detail and radiance, 4× primary samples, bindless resources, required subgroup operations and 32-wide subgroups. A new scene would need a compatible provider, sufficient spatial coverage and validated radiance units for the fallback cap. The fixed probe and plane budgets may be inadequate in larger or partitioned environments. There is no support here for live geometry changes or newly transmitted light.

**Preservation.** System drive free space began at 25.45 GiB. The lowest recorded launch exit had 22.52 GiB and the closing check had about 23.03 GiB. Shared storage for identical new readbacks retained 332 paths with 124 file identities, avoiding 2,460 MiB of duplicate raw data before compression. No previous trial, protected input, installation or reference was retired. The external SSD was left untouched. [Reproduction notes](stage2c/README.md) describe the build, package and input checks.

## Technical basis

- The comparison of localized, planar and screen-space methods follows *Real-Time Rendering*, fourth edition, sections 11.6.1 and 11.6.4–5, via [public chapter notes](https://www.adnn.fr/notes_graphics/rtr.html). [Lagarde's local cubemap analysis](https://seblagarde.wordpress.com/2012/09/29/image-based-lighting-approaches-and-parallax-corrected-cubemap/) motivated finite-distance projection and blending. This implementation uses stored radial ranges instead of authored boxes.
- [PBRT fourth edition on microfacets](https://pbr-book.org/4ed/Reflection_Models/Roughness_Using_Microfacet_Theory) and [Ray Tracing Gems II, chapter 9](https://link.springer.com/chapter/10.1007/978-1-4842-7185-8_9) inform roughness, masking and the Fresnel approximation. [Ray Tracing Gems, chapter 32](https://link.springer.com/chapter/10.1007/978-1-4842-4427-2_32) motivates separating radiance storage from view-dependent specular response.
- [Karis on prefiltered IBL](https://de45xmedrsdbp.cloudfront.net/Resources/files/2013SiggraphPresentationsNotes-26915738.pdf#page=5) and [Filament's material and lighting model](https://google.github.io/filament/main/filament.html) give higher-quality filtering references. The short, emitter-aware mip chain trades angular accuracy for bounded generation and storage.
- [McGuire and Mara's screen-space traversal](https://jcgt.org/published/0003/04/04/) and [FidelityFX SSSR](https://gpuopen.com/manuals/fidelityfx_sdk/techniques/stochastic-screen-space-reflections/) informed the coverage test, miss handling and reconstruction assessment. [Unreal's planar reflections](https://dev.epicgames.com/documentation/unreal-engine/planar-reflections?application_version=4.27) motivate the reflected view and clipping. Reusing field radiance avoids a second complete shading pass.
- [OpenGL 4.6](https://registry.khronos.org/OpenGL/specs/gl/glspec46.core.pdf), [bindless residency](https://registry.khronos.org/OpenGL/extensions/ARB/ARB_bindless_texture.txt) and [timer queries](https://github.com/KhronosGroup/OpenGL-Registry/blob/main/extensions/ARB/ARB_timer_query.txt) guide indirect dispatch ordering, resource lifetime and delayed timing reads. [NVIDIA's Ampere tuning guide](https://docs.nvidia.com/cuda/ampere-tuning-guide/) informed the working-set and memory-traffic trade. All timing claims here come from this OpenGL application.

## Requirements for a separately authorized Stage 3

1. **Close the frame tails.** Start with café, street and descent on the unchanged 4× route. Recover at least 2.50 / 1.99 ms at the observed group P95 to reach 33.33 ms there. Measure cache claims, refills and reconstruction in those windows and look for savings that leave the eight-lobe input, contact refinement and response intact. Track the 8.5 ms lighting target separately from the actual Editor budget.
2. **Prove ordinary operation.** Repeat stationary and moving workloads independently in an ordinary packaged Editor, with sustained thermal load, interactive navigation away from the route, cold and warm entry, viewport changes and pressure retirement. Retain the 1,024 MiB reserve and safety margins. Check generation stalls, shader startup, release of handles and absence of repeated generation.
3. **Review the visible compromises.** Take the [matched viewer](STAGE_2C_COMPARE.html) and actual movement to the Owner. Prioritize chrome, the undercarriage, glazing edges, abrupt changes in selected planes and probe boundaries. Check sparse and densely occluded locations. Preserve the six-pass decision separately.
4. **Establish scene applicability before broader adoption.** Audit provider compatibility, directional coverage, radiance scale, material response and path isolation for each additional scene. Protect existing accepted outputs and qualify any future enabled paths independently.

**Stopped at Stage 2C.** The hybrid is a local development opt-in. No Stage 3 work, change of AA default, Phase 43 approval, commit, tag or push. Phase 43 remains REJECTED & UNPUBLISHED.
