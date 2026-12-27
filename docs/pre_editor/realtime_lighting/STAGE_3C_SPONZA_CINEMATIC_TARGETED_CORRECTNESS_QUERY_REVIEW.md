# Stage 3C · LookDev-2C-U-F · Targeted lighting correctness and secondary queries

**Negative feasibility decision. Stop for Owner review. Stage 3C remains OPEN AND UNPUBLISHED.** Keep Night Cinematic out of production. The Silk wall leak and the sampled signed failures have effective local fixes. The Court still has unsupported highlights, granular velvet and unstable paving detail. Even the faster test before the extra reflection work missed the frame budget on every Court observation. The implementation with the final image changes took **50.77 ms in Moon Court and 46.23 ms in Silk Arcade** before Editor overhead.

[Inspect matched native crops](../../../logs/pre_editor/cinematic-2cuf/panels1/index.html) · [Measurements by region](../../../logs/pre_editor/cinematic-2cuf/matched1/quality.json) · [Paired cost and capacity](../../../logs/pre_editor/cinematic-2cuf/performance2/costs.json) · [Prior U-R decision](STAGE_3C_SPONZA_CINEMATIC_RESIDENT_LIGHTING_ADAPTIVE_RECONSTRUCTION_REVIEW.md)

The [objective](OBJECTIVES.md) remains stable 30 FPS at native 1920 × 1080 with Full textures, 16× AF, High shadows and the original 4× MSAA reference. About 29 ms is private engineering headroom. No Owner threshold or visual acceptance changed. Both U-R and this test remain rejected.

| Small matched workload | Moon Court | Silk Arcade |
|---|---:|---:|
| U-R rerun, mean work in ms | 39.79 | 36.40 |
| Corrected field and signed ownership, optimized, ms | 35.86 | 33.27 |
| Intervals above 33.333 ms on that test | 22/22 | 14/22 |
| Final contact and reflection test, optimized, ms | 50.77 | 46.23 |
| Final minimum / median / interpolated p95, ms | 48.49 / 51.26 / 51.87 | 41.60 / 46.42 / 48.22 |
| Final intervals above 33.333 ms | 22/22 | 22/22 |
| Final mean gap to 33.333 ms | 17.44 | 12.90 |

## What was tested

The [entry record](../../../logs/pre_editor/cinematic-2cuf/entry.json) binds the retained source ledger, full research field, address directory, material and geometry identities, witnesses, camera matrices, wall data and Release dependencies. The private [test tools](../../../tools/cinematic_bridge/targeted/trial.py) reuse the U-R GL 4.6 renderer and optional OptiX 7.7 service on the RTX 3070 Laptop GPU, 8 GiB, driver 610.88. The same Release host lends geometry and Full mip chains. No engine rebuild or installation was needed. The private shaders and query code were compiled and run.

The [small test](../../../tools/cinematic_bridge/targeted/sample_f.py) used 11 retained matrices per camera, each once in each order with state reset. These were home, outbound 8, 12, 16, 24, 30 and 32, walk 8, 15 and 42, and reverse 4. Warmup, settling, controls and image readbacks are separate. Timed work includes native raster, adaptive shading, GL/OptiX transfers and waits, signatures, film, verified RGBA8 blit, hidden SDL swap with VSync off and checks. These are work intervals. They establish neither interactive pacing nor thermal stability. No complete 224-frame trace was repeated.

Each corrected pair alternated the serial and optimized paths on the same field. Counters, page requests and 8,192-word signatures matched in both cameras. The home and four outbound captures also matched byte for byte. Their replays match timed signatures. See [Court](../../../logs/pre_editor/cinematic-2cuf/fcourt3/matches.json) and [Arcade](../../../logs/pre_editor/cinematic-2cuf/fsilk3/matches.json). The viewer keeps U-R, the first corrected test and the final test separate. Only the last column represents the 50.77 / 46.23 ms result.

The separate Owner screenshot files were unavailable in this session. I used the Owner's descriptions to choose regions on the retained, hash-checked [approved Cycles frames](../../../logs/pre_editor/sponza-cinematic/manifest.json) and the matching native U-R frames. The stills use 1,024 spp and the existing denoised AgX display. The five-pose checks reuse the [registered controls](../../../logs/pre_editor/cinematic-2cur/score2/assessment.json). No new reference images, exposure edits, material edits or output filters were used.

## Surface support and architectural light

**Reproduction came first.** Replaying the retained Silk addresses and finite wall intersections reproduced [wall observations](../../../logs/pre_editor/cinematic-2cuf/wall/wall.json) and [segment evidence](../../../logs/pre_editor/cinematic-2cuf/segments/segments.json) byte for byte. At (1540, 910) all four lanes address site 1,563,121. Incident blue is 0.22257 raw and 0.22258 compact, versus 0.01191 above. The representative is 0.338 mm behind draw 68. The second is 3.474 mm behind it. The original ceiling samples also showed abrupt changes at the fixture. Loading more precise coefficients at the same positions would preserve the wall error.

I used the [Day Cinematic](STAGE_3C_SPONZA_CINEMATIC_DAY_INTEGRATION_REVIEW.md) principles of connected support, packed placement on real triangles and visibility checks. The fixes are bounded to identified geometry. They do not classify receivers by color or change global pitch.

* [Local splits](../../../tools/cinematic_bridge/targeted/contacts.py) kept original connected groups separate. At door draws 46, 43 and the independent 40, a verified finite wall intersection defines a boundary on the 10 cm local grid. On draw 8, only groups near fixtures 95 and 98 were eligible for 5 cm cells, within horizontal radii of 88 and 32 cm. These changes replaced 653 sites and added 2,413. The first check still found an obstructed lift.
* [Trim intersections](../../../tools/cinematic_bridge/targeted/trim.py) cut 68 more cells at the longest actual in-cell chord of draw 6. Both clipped parts receive packed representatives. Each cut needs three plane words and two indices in the grid. The [final placement checks](../../../logs/pre_editor/cinematic-2cuf/contact3/geometry.json) found **0 obstructed 1 mm lifts out of 3,134**. These are validation segments, with no global change to ray bias.
* In Court, the [geometry-only relocation](../../../tools/cinematic_bridge/targeted/outer.py) required a real crossing into an exposed portion of the same signed support, a packed address round trip and a clear lift. It moved 1,917 existing one-sided representatives across 11 receiver/blocker pairs, without adding sites. Six obstructed candidates were refused. Nonlinear strips stayed unchanged. The [sampled cross-draw segment failures](../../../logs/pre_editor/cinematic-2cuf/outer1/changes.json) fell from **162 to zero**. These were targeted failing segments, so this result cannot certify all contacts or hidden portions of a shared cell.

### Silk Arcade

| Retained witness | U-R → final site | U-R → final display RGB | Approved RGB |
|---|---|---|---|
| Wall (1540, 910) | 1,563,121 → 1,563,139 | 55 71 96 → 35 18 4 | 42 22 4 |
| Second wall (1348, 878) | 1,561,736 → 1,561,719 | 66 76 101 → 45 24 6 | 47 25 5 |
| Vault (1044, 26) | 2,007,355 → 2,094,668 | 77 48 24 → 77 48 24 | 83 51 26 |
| Fixture (1044, 111) | 2,006,599 → 2,094,588 | 197 150 109 → 196 149 108 | 188 140 96 |

All ten selected GL site IDs agree with the independent address check. In the original 35 × 78 wall patch the number with blue more than 20 above red fell from **2,174 to zero**, matching both controls. Mean absolute display luma error fell from 38.42 to 3.31 codes. The 186 × 138 ceiling crop improved from 9.05 to 6.25, with detail error down from 2.61 to 2.36. A few local values remain too bright or dark.

Independent height probes at three doors went from 3/18 obstructed to 0/18. At fixture 95 the 96 radial probes went from five intersections to two, both on the receiver draw at depths under 0.00005 mm. At fixture 98 they went from 3/36 to zero. Binary visibility to the nearest pane centroid disagreed with actual receiver visibility 3 → 2 times at 95, with 17 clear controls. At 98 all 36 controls were occluded and stayed so. This tests contact placement only. The two remaining discrepancies and the ceiling's residual steps prevent a general visibility pass.

### Moon Court

For a reproducible screen-space diagnostic, count a pixel when blue exceeds Cycles by more than 35 codes, its excess exceeds the red excess by more than 25, and blue is more than 5 above red. This flags inspection points, including real reflected light. It cannot alone identify a leak. The middle column uses the first F test with the same samples as the depth ablation. The final column includes both contact relocation and additional reflection sampling.

| Region | U-R | First F | Reversed FP32 depth only on first F | Final F |
|---|---:|---:|---:|---:|
| Rear wall below lion | 1,119 | 1,109 | 1,111 | **44** |
| Upper arches | 1,857 | 1,860 | 1,849 | **1,188** |
| Inner arch and trim | 539 | 539 | 538 | **534** |
| Curtain and floor near column | 66 | 65 | 65 | 41 |
| Right column foot | 47 | 48 | 48 | 38 |
| Central paving | 153 | 154 | 154 | 76 |

At (825, 833) the representative at site 2,021,916 lay 22.53 mm below the paving. Of 103 selected points on draw 119, 102 crossed a floor draw. On that receiver alone, the flagged pixel count fell from 720 in U-R to 2. At (904, 135) upper-wall site 1,866,109 lay 27.98 mm behind ceiling triangle 8,372 of draw 150. Draws 158 and 150 together improved from 468 to 52 flagged pixels. The inner-arch brick receiver on draw 5 still has 300 versus 303. The left and right wall-floor checks also retain 253 and 88 flagged pixels versus 271 and 95. The body of right column 18 retains 16 versus 17. I found no intervening draw on its 16 inspected first-pass segments or on the 154 inspected paving segments.

[Depth and term isolation](../../../logs/pre_editor/cinematic-2cuf/inspection1/isolation.json) used the same XY and frustum with reversed zero-to-one FP32 depth. This removed none of the original rear flags, 12 upper and one inner flag. The [independent shadow test](../../../logs/pre_editor/cinematic-2cuf/bias1/shadows.json) traced 68,508 rays at 692 selected positions using the inherited opaque mask, face exclusion, disk center and 32 lunar directions. Shifting along the geometric normal by 1 µm changed zero hit/miss decisions. At 100 µm, 15 of 22,836 changed. Neither explains widespread rear leakage.

There is a separate shadow disagreement. Where the unshadowed signal was measurable, the observed High contribution implied more than half visibility despite zero of 32 visible disk samples at 7/150 inner-arch points and 1/9 by the column. At (965, 435) the stone trim blocked the center ray while inferred visibility was 0.84. At (1238, 869) a **blue curtain**, draw 390, blocked it 27.55 mm above the floor while High gave approximately 1.0. These are sampled comparisons with a filtered shadow map, with visibility inferred from the linear lighting increment. No such conflict was found at the rear or upper sample set. The inner region's average blue increment from reflected light was also 0.0323 versus 0.0098 from the moon pass. **Residual trim, contact and reflection errors remain unresolved.** High shadows, bias and depth policy stay as supplied.

## Signed energy and path ownership

U-R counted 7 Court and 2,004 Arcade jobs below −0.001 across the historical traces. I instrumented nine retained poses per camera and recovered **all 74 observations at those poses** with the original counts. These are jobs, including 25 anchor checks before reconstruction. This is a subset of the old trace. One of 8,192 signature words differed from the archive in each of Arcade walk 15 and Court outbound 12. The localized replays retained the counts and term identities. See the [per-job decompositions](../../../logs/pre_editor/cinematic-2cuf/terms1/terms.json), [instrumentation](../../../tools/cinematic_bridge/targeted/meter.py) and [reconciliation](../../../tools/cinematic_bridge/targeted/energy.py).

| Worst red-channel jobs | Stored and other prior terms | Subtracted finite baseline | Current finite | Returned reflection | Actual total |
|---|---:|---:|---:|---:|---:|
| Arcade home (29, 124) | 0.003767 | 0.014213 | 0 | 0.000510 | **−0.009934** |
| Court walk 15 (1919, 538) | 0.003637 | 0.007779 | 0.000293 | 0.000666 | **−0.003183** |

Small differences in this sum come from intermediate half storage. Maximum observed composition residual was 0.00000183. Every observed failure was present in the primary terms before the nonnegative reflected return. All 69 Arcade jobs were red velvet on 13 sites, with emitter index 9 the largest negative contributor. The emitter center was behind the geometric horizon in 66, grazing in three. In 67 the entire current finite term was zero. In 65 there was positive opposite-side illumination and in 12 a positive reflected term. The five Court jobs involved four column heads and one trim, two sites, with index 2 dominant and its center behind all five current surfaces.

Source bits, sidedness and contribution sums matched. **The subtraction did not match what had been deposited.** The field encoded directional moments of visible, stratified spherical panes at the representative. U-R took away a diffuse baseline using a quantized visible solid angle at the current center direction or sparse nearby weights. It could subtract a positive shading-normal cosine even as the geometric hemisphere rejected the full lobe. At Arcade site 1,036,872 the center cosine changes from +0.0838 at the representative to −0.0962 on the actual triangle. The mismatch is systematic. Finite sample variance and quantization can change its size, but resampling the reflected return cannot restore the missing identity.

The [research recurrence](../../../tools/cinematic_bridge/targeted/solve.py) still puts the actual finite integral into fixed P for diffuse transport. Only the published root moments separate sky plus final gather from the root finite contribution. Each [current finite owner](../../../tools/cinematic_bridge/targeted/owners.glsl) now adds its complete weighted response once. For a dominant lobe the selected term waits for the footprint result, including the zero-extra-tap case. The live close-emitter fan owns that glossy integral exclusively. Actual pane hits, ordered coverage and the original Fresnel weights remain required. Reflected surfaces contribute their own illuminated response without a second copy of direct emitter radiance.

[Rear irradiance](../../../tools/cinematic_bridge/targeted/through.glsl) reads the other signed site's mask, weights and oriented hemisphere. The same emitter ID indexes the same source power. Near directions retain their solid-angle weights, distant sources use the visible mass at the current center, and diffuse irradiance uses cosine divided by π. Front and reverse contributions are separate. No new signed cancellation, display clamp, darkening, exposure compensation or material change was introduced. The distant representation can still miss real spatial and angular variation.

The matched U-R reruns recorded 10 Court and 166 Arcade jobs below −0.001 over two orders. The first optimized correction had zero negative finish totals and reflected inputs in 39,213,450 and 36,534,430 jobs. The final optimized test had **zero at either threshold** (below zero and below −0.001) in 74,526,096 and 69,401,656 jobs. The serial pairs agreed. This is a sampled pre-display sign check, separate from radiometric accuracy.

| Independent 2,048-sample controls, relative L1 | Court U-R → final | Arcade U-R → final |
|---|---:|---:|
| Primary irradiance | 9.39% → 10.01% | 17.01% → 17.81% |
| Primary outgoing | 6.63% → 7.27% | 12.31% → 12.57% |
| Reflected irradiance | 12.87% → 15.40% | 20.72% → 22.84% |
| Reflected outgoing | 4.23% → 4.17% | 4.96% → 7.59% |
| Reflected transmission | 28.09% → 27.95% | 20.73% → 20.43% |
| Primary transmission | No eligible samples | 65.95% → 65.55% |

The [Court](../../../logs/pre_editor/cinematic-2cuf/fcourt3/device.json) and [Arcade](../../../logs/pre_editor/cinematic-2cuf/fsilk3/device.json) witnesses use retained receiver and reflected-hit controls. Eliminating negative totals leaves appreciable bias, particularly in Arcade transmission. No conservation or visual pass is inferred.

## Velvet, paving and relief

The [term probe](../../../tools/cinematic_bridge/targeted/probe.comp) read the same primary lane, Full derivatives, signed orientation and actual before/after lighting buffers. It isolated net sheen by differencing the closure with sheen disabled in the probe only. Transmission uses the signed rear site. The returned increment includes spatial reconnection. The sample excludes mixed-draw coverage, coatings and near fans. The sum of the five terms reproduced the first test's pre-coat linear RGB at selected peaks to mean absolute error under 0.000006. These measurements keep the Day fabric model's Charlie distribution, Neubelt visibility and directional albedo treatment, with Night's own sheen 0.39, transmission 0.16, normal strength 0.66 and thread mask gain 0.78.

Detail here is display luma less its four-neighbor mean. A granular excess must exceed the approved pixel in **both** luma and detail by over 25 codes. The first F sample had 1,365 such pixels in 67,293 eligible red pixels and 383 in 22,124 green. The table gives mean linear luma on those peaks and the count where each term was largest. Dominance alone does not assign all error to that term.

| Component | Red mean / largest | Green mean / largest |
|---|---:|---:|
| Diffuse | 0.01361 / 485 | 0.01259 / 91 |
| Direct glossy | 0.00855 / 112 | 0.00808 / 25 |
| Net sheen | 0.00053 / 0 | 0.00040 / 0 |
| Transmission | 0.00026 / 0 | 0.00007 / 0 |
| Indirect glossy | 0.01408 / 768 | 0.01468 / 267 |

There were 85 and 45 reverse-facing peaks. None had an invalid normal/geometry or normal/view sign. Median roughness was 0.908 and 0.901. The mapped normal was filtered, but 1,332 and 382 peaks had no extra direct footprint quadrature. The first-percentile normal/geometry cosines were 0.61 and 0.69. Genuine texture variation and direct highlights remain significant.

Forcing local sampling with the original sequence changed mean absolute linear luma by 0.00157 / 0.00110. Changing the local sequence changed it by 0.01338 / 0.01382. Reconnection explains part of the texture, while return variance is larger on this selected set. At the original peaks, display luma was 75.76 / 73.22 against approved 31.63 / 31.80. Independent local sequences averaged about 49 / 48. These conditional averages favor a change of sequence. I therefore recounted the **whole masks**.

The [bounded variance test](../../../tools/cinematic_bridge/targeted/detail_f.py) combined the current adaptive estimate with two more current-view visible-normal samples at equal weights for thin sheen materials and the paving material, leaving split and near-fixture paths alone. It reused the existing list after consumption. It introduced no previous-view radiance, blur or global sampling change. The original peaks fell to 60.04 / 58.12, but whole-mask red peaks rose from 1,365 to **1,385** and green fell from 383 to **226**. Final red / green detail magnitude remained 9.00 / 7.71 against approved 4.33 / 1.65. The fabric defect remains visible.

* **Warm paving.** Central blue flags fell 153 → 76 and reference-warm pixels short by over 32 codes fell 1,397 → 1,321. Yet granular excesses rose 527 → 623 and detail error rose 7.17 → 8.16. Under the right lantern, 2,365 of 8,034 reference-warm pixels remained short versus 2,546 before. Two of 83 qualifying rows still missed more than half their warm pixels. Warm means reference luma above 80 and red minus blue above 30, with at least ten such pixels for the row test. The grazing response and wear maps are intact. Reflection continuity is insufficient.
* **Lion.** The base seam is much reduced. The 218 × 197 relief itself has detail error 4.25 → 4.24, with 156 missing detail peaks versus 164. Display detail magnitude is 4.69 against approved 3.37. The carving remains readable, with residual uneven highlights and shadow detail.
* **Broader checks.** Using U-R's separate eight-neighbor isolated excess test above 32, home counts went 2,358 → 1,531 in Court and 1,044 → 1,317 in Arcade. Isolated missing counts stayed 16 and 3. There is no uniform improvement.

| Registered region over five poses | Moving detail error U-R → final | Missing above 32 | Excess above 32 |
|---|---:|---:|---:|
| Floor lamp | 4.85 → 4.85 | 252 → 253 | 42 → 42 |
| Paving | 8.43 → 9.86 | 25 → 21 | 2 → 16 |
| Capital | 8.84 → 8.49 | 390 → 390 | 53 → 52 |
| Lantern | 8.10 → 8.09 | 739 → 738 | 273 → 273 |

Moving error is the mean absolute change in the difference from reference detail. These [matched measurements](../../../tools/cinematic_bridge/targeted/assess_f.py) use home and the four saved outbound poses. There is no new continuous-motion qualification.

## Secondary query and return cost

A static outgoing RGB value is unsafe for these hits. The stored incident field supports sky and indirect diffuse response. The visible material still depends on the actual hit footprint, signed side, filtered base color and metallic mask. Fresnel, sheen, view-dependent attenuation, transmission and the emitter fan also need the current direction. I reused invariant incident lighting, with a current receiver evaluation. I found no valid whole-return cache in the retained data.

The [optimized implementation](../../../tools/cinematic_bridge/targeted/variant.py) fuses hit shading with the finite evaluation while the material and address are live. It removes the interim queue record, secondary setup dispatch and reload. Simple ordered overlays with no normal map and roughness above 0.55 skip unused tangent work. They keep the filtered material, signed normal and ordered alpha. The coat path shares its close-source decision. All other materials retain the full path.

[Partitioned OptiX work](../../../tools/cinematic_bridge/targeted/parallel.cu) divides each 32-tap secondary fan into disjoint ranges in the same launch. The consumed queue prefix holds partials. [GL reduction](../../../tools/cinematic_bridge/targeted/reduce.glsl) uses fixed order with bounds checks and a single-job fallback. The emitter geometry, owner, face skip, ordered transmittance and tap weights survive. There is no new exchange, extra allocation, reduction in tap count or elimination of the visibility query. A changed floating-point reduction order is possible even though the sampled outputs matched.

| Mean ms, corrected serial → optimized | First Court | First Arcade | Final Court | Final Arcade |
|---|---:|---:|---:|---:|
| Secondary window, GL | 8.323 → 3.773 | 7.832 → 3.412 | 14.892 → 6.572 | 14.016 → 5.843 |
| Nested CUDA query | 6.011 → 1.448 | 5.542 → 1.143 | 10.489 → 2.139 | 9.805 → 1.674 |
| Hit including finite setup | 5.907 → 5.349 | 6.562 → 5.885 | 11.046 → 9.973 | 11.195 → 10.003 |
| Finish including reduction | 0.888 → 0.951 | 0.854 → 0.892 | 1.650 → 1.792 | 1.548 → 1.657 |
| Additional coat and split setup | 2.649 → 1.971 | 1.813 → 1.363 | 2.610 → 1.978 | 1.784 → 1.366 |
| Whole frame work | 41.406 → 35.864 | 38.794 → 33.266 | 60.504 → 50.773 | 55.747 → 46.229 |

CUDA times are inside GL windows. Do not add them. [First cost case](../../../logs/pre_editor/cinematic-2cuf/performance1/costs.json) and [final cost case](../../../logs/pre_editor/cinematic-2cuf/performance2/costs.json) compare the same per-pair work. In the first case about 39,915 / 23,610 secondary requests per frame remain. The final case incurred another 1,605,145 / 1,493,963 reflection jobs per frame, bringing secondary requests to 56,862 / 34,255. The two extra directions cost far more than the available budget. The first case is already insufficient without them. Neither provides a credible path to stable 30 FPS here.

## Address, storage and admission

* The [final directory](../../../logs/pre_editor/cinematic-2cuf/outer1/layout.json) retains complete coarse addressing. It uses **2,095,283** sites versus 2,092,802. There are 1,869 remaining 21-bit IDs. The 256-site directory needs 8,185 pages with 179 valid entries on the last. Each demand class has 8,192 bits. The existing package check requires strictly fewer than 8,192 pages. Only 77 slots in the current page plus six further pages, **1,613 sites**, are usable under both limits. There is no room for general subdivision.
* The [packed bank](../../../logs/pre_editor/cinematic-2cuf/bank3/root.json) keeps 640 pinned 12 KiB refinement pages, 7.50 MiB. A zero slot falls back to the exact site's compact base. The 29-bit source mask has 4,146,572 active contributions. The packed angle stream uses 3,745,627 words and the close set 1,289,428 directions, both within their respective 24-bit offsets. The cell table has 633,533 words. All 29 visibility/area codes matched the old field for every one of 2,090,232 unchanged representatives.
* **Real resident cost** went from 116,368,772 to 116,476,212 bytes, 111.080 MiB final. The 107,440-byte increase consists of 22,512 address bytes, 59,544 base and horizon bytes, 25,348 angle bytes and 36 slot bytes. Separating root finite energy needs no duplicate coefficients or outgoing-color allocation. Reverse transmission now walks the signed reverse light list once per through lookup. First optimized Court / Arcade incurred 12,376,402 / 11,763,056 primary and 6,674,882 / 5,876,040 reflected reverse accesses over 22 intervals. Measured material + direct + refine was 2.796 → 2.718 / 2.752 → 2.710 ms from U-R to corrected serial. Hit including finite setup was 5.873 → 5.907 / 6.519 → 6.562 ms. Those are inclusive lookup and shading costs, with small work and timing differences. They do not isolate a per-read latency. Final reflected reverse accesses rose to 15,616,522 / 12,673,670. All four lookup classes had zero missing requests.
* The [private full-domain solve](../../../logs/pre_editor/cinematic-2cuf/split3/coarse.json) used 16 pane strata and Q0 with 512 gather and 32 lunar directions. Six whole-domain updates used 128 directions five times and 512 at Q6. Fixed P stayed byte-identical across updates. Separate ping/pong buffers, completion barriers, level stamps, finite-value checks and full output hashes bind each input to its predecessor. All 2,095,283 representatives round-tripped, including 412,854 reverse addresses. All 565,096 transmission checks found separate sides. The inherited 21 low-length geometric normals remain flagged. The solve bound including scratch was 362.39 MiB, retired before live use. No production lighting was generated.

| Measured free MiB | CUDA | GL | Board |
|---|---:|---:|---:|
| Final solve checkpoints | 1,698.31 | 2,414 | 2,403 |
| First corrected pair, minima | 1,284.97 | 1,995.92 | 1,996 |
| Final pair, minima | 1,333.47 | 1,995.67 | 1,996 |

GL frame values are paired readings. The separate whole-MiB checkpoint minimum was 1,995. The final forecast covered another 692.88 MiB after leases with 32 MiB admission margin. The 712 MiB GL allowance leaves just **23.67 MiB** above the 1,260 MiB study guard at the paired minimum. Both the 1,088 MiB guard and absolute 1,024 MiB reserve remain in force. The inherited 786,432-record exchange peaked at 293,099 / 267,467 payload records. Frame storage remained 174,766,480 bytes. The engine ledger returned to zero. Board sampling cannot exclude every transient. This headroom cannot be promised to an ordinary Editor.

## Compatibility and stop

Only the new private [targeted tools](../../../tools/cinematic_bridge/targeted), this review and [local research evidence](../../../logs/pre_editor/cinematic-2cuf/entry.json) were added. The original Sponza Day, Day Cinematic, Bistro Day and Bistro Night resources and settings remain intact. The original Directional, Point and Spot paths, AA policies, OpenGL provider, optional service and materials were untouched. The [prior transition and recovery proof](../../../logs/pre_editor/cinematic-2cur/verified.json) is reused by identity. There was no new ordinary Editor launch, dynamic-light qualification or claim of acceptance. The failed observation shader builds, incomplete trim serialization and intermediate measurements remain recorded separately. A baseline settling frame could overwrite a signature slot in the first harness. Baseline times and counters were retained. The paired tests disabled the settling signature and verified their own captures.

**Stop here.** Keep the addressing, synchronized transport, visibility measurements and query optimization as research evidence only. Do not promote the detail test or the faster intermediate result. No broad campaign, production Night generation, later phase, staging, commit, tag, push or publication. Owner review is pending.

## Disk Cleanup

The [allocation record](../../../logs/pre_editor/cinematic-2cuf/cleanup.json) covers only this private C:/dev trial. C: free space was **46.77 GiB at task entry**, **45.20 GiB immediately before cleanup** and **45.71 GiB afterward**. The volume gained 515.21 MiB during cleanup. The independently counted allocation saving was **540,241,920 bytes (515.21 MiB)**, counted once per file. The retained evidence accounts for much of the net consumption since entry.

The [scoped closeout](../../../tools/cinematic_bridge/targeted/close_f.py) reused the existing guard and lossless compression on 149 verified single-owner files. Readbacks and field data saved 365.61 MiB, address and field tables 137.18 MiB, and measurements, signatures, shader assembly and telemetry 11.87 MiB. The only removal was the 0.56 MiB private OptiX cache. All 36 captures were unique. No files were linked or overwritten across studies. The external SSD was untouched.

The [retained set](../../../logs/pre_editor/cinematic-2cuf/retained.json) contains 769 files. The post-cleanup checks cover those hashes, the prior 906-file U-R set, source snapshots, directory and page hashes, captured matches, review links, all 72 crop views and the unchanged Release executable and service binaries. They include 12 runtime libraries, 80 shaders, four scene identities and settings, 11 nonempty resource extents, Q6 and R4A identities and availability of four recovery bases and 15 archives. Large recovery archives were checked for availability without rereading their entire contents. Current and recoverable builds, accepted resources, original references, checkpoints and unrelated work were preserved. Free space remains inside the preferred 40–50 GiB range and above the 20 GiB floor.

The four worktrees remained unchanged. No worktrees were removed and no salvage was needed (0 bytes).

| Worktree | Branch | HEAD |
|---|---|---|
| C:/dev/GEngine | feature/imgui_editor | 2829cfa |
| C:/dev/GEngine-physics | physics/refactor | 8903028 |
| C:/dev/GEngine-pre-editor | pre-editor/refactor | c964bbc |
| C:/dev/GEngine-rendering | rendering/refactor | 9995074 |

**Stage 3C remains OPEN AND UNPUBLISHED. Stopped for Owner review.**
