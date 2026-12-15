# Bistro Integrated performance recovery

**Owner review pending.** Integrated remains a recoverable visual intermediate. [Compare the native frames](bistro_performance/compare.html) or [open the original closeout](BISTRO_MATERIAL_LIGHTING_OWNER_REVIEW.md). Both Bistro cameras match Integrated byte for byte in HDR and on the display readback. Sponza changed by at most one display code.

## Release results

**All eight windows passed the preferred targets and the strict comparison with Reflection.** Integrated had passed four of the eight strict comparisons. Sponza recovered about 1.2 ms of median scene GPU time. Frontage paid less CPU time for repeated program changes. Its parked rate remains 3.83% below Reflection, the largest FPS loss. The Warehouse tail still varies.

Each cell gives average FPS / P95 ms / P99 ms. Each row is one window from the original Reflection and Integrated records and one new recovery window. The last column shows what Integrated missed against Reflection. Recovery cleared all three limits in every row.

| Window | [Reflection](reflection_fidelity/cost.json) | [Integrated](bistro_closeout/cost.json) | [Recovery](bistro_performance/cost.json) | Integrated misses |
| --- | --- | --- | --- | --- |
| Terrace parked | 113.88 / 10.291 / 11.162 | 110.72 / 10.581 / 11.499 | 114.64 / 10.037 / 10.768 | None |
| Terrace moving | 104.97 / 11.521 / 12.643 | 103.93 / 11.716 / 13.067 | 106.92 / 11.364 / 12.257 | None |
| Frontage parked | 122.29 / 9.698 / 10.913 | 114.12 / 10.372 / 11.758 | 117.61 / 9.671 / 10.517 | FPS, P95, P99 |
| Frontage moving | 114.51 / 10.327 / 11.144 | 109.66 / 10.703 / 12.156 | 115.16 / 9.619 / 10.567 | P99 |
| Sponza parked | 119.91 / 9.088 / 9.517 | 106.31 / 10.341 / 10.756 | 123.07 / 9.120 / 9.454 | FPS, P95, P99 |
| Sponza moving | 109.46 / 10.228 / 10.650 | 99.64 / 11.194 / 11.695 | 116.22 / 9.652 / 10.118 | FPS, P95, P99 |
| Warehouse parked | 294.90 / 3.910 / 4.124 | 294.19 / 3.993 / 4.305 | 294.21 / 3.990 / 4.258 | None |
| Warehouse moving | 290.26 / 4.710 / 4.996 | 288.70 / 4.700 / 5.097 | 290.44 / 4.198 / 4.894 | None |

The existing [reducer](bistro_performance/results_release.py) checked [Release x64 sessions](../../logs/pre_editor/bistro-performance/release/) with a physical **1920 × 1080** render target, **4× MSAA**, **16× AF** and **High** shadows. The Editor client was 1600 × 960 on the external LG display. Each window used 2,000 consecutive application submission intervals after 120 warm submissions. All eight passed the cooling, input, count and trace-loss checks. The longest of 16,000 was 18.9218 ms. Display mapping remained `UNQUALIFIED_MAPPING` in every window. These figures describe application submissions. Physical scanout remains unresolved.

The preferred limits were ≥60 FPS, P95 ≤16.67 ms and P99 ≤20 ms. The strict limits allowed 5% FPS loss, P95 growth up to the greater of 5% and 0.2 ms, and P99 growth up to the greater of 5% and 0.5 ms. The comparison used unrounded results. Each scene had one scored recovery visit. The shader controls, CPU control, compiler inspection and readbacks were separate.

| Scene | Median scene GPU ms, Integrated → Recovery, parked / moving | Peak process local / whole board MiB | Open s |
| --- | --- | ---: | ---: |
| Terrace | 7.509 / 7.214 → 7.547 / 7.126 | 5066.59 / 5464 | 69.08 |
| Frontage | 6.130 / 5.938 → 6.058 / 5.776 | 5066.59 / 5463 | 65.88 |
| Sponza | 8.852 / 8.949 → 7.671 / 7.732 | 6492.97 / 6891 | 69.59 |
| Warehouse | 2.510 / 2.506 → 2.483 / 2.486 | 1398.32 / 1796 | 7.55 |

Scene GPU timestamps come from separate ordinary Editor visits. They exclude presentation, UI, selection readback and display passes. Open time falls outside the measured windows. Whole-board memory includes other processes.

### Comparisons still open

- **Published, 2/8 passed.** Terrace and Sponza missed FPS, P95 and P99 in both windows. Frontage missed FPS and P95 in both.
- **Fixed Stage 3A, 4/8 passed.** Parked Terrace missed FPS and P95. Parked Frontage and both Sponza windows missed all three.
- Recovery passed 8/8 each against Integrated closeout, Optimized, Hybrid-2, Foundation B, perimeter and recess. Foundation and the earlier Integrated Appearance pilot passed all four applicable comparisons each.

The [Integrated scorecard](bistro_closeout/performance.md) still records its two misses against Optimized, all Reflection and older misses, and both failed Terrace P99 measurements with the unnormalized curvature trial. That trial’s Frontage visual visit had no timing result. The [Reflection scorecard](REFLECTION_AND_MATERIAL_FIDELITY_OWNER_REVIEW.md) and older unresolved gates retain their original results. This comparison grants no exception or retrospective qualification.

## What changed

### Sponza spent the extra millisecond in opaque shading

The [three controlled visits](bistro_performance/passes.json) used the same private Release executable, scene, camera, 180 mapped draws, depth prepass and 307 parked opaque draw calls. Only the shader input changed. The third visit removed the optional radiance definition from the Integrated program. A fourth visit checked that the rebuilt Editor selected the intended variant itself. The pairs below are parked / moving medians.

| Sponza program | Scene GPU ms | Opaque GPU ms | Graphics MHz | GPU °C |
| --- | ---: | ---: | ---: | ---: |
| [Reflection](../../logs/pre_editor/bistro-performance/sponza-reflection/visit.json) | 7.756 / 7.826 | 6.954 / 7.029 | 1500 / 1515 | 75.5 / 78 |
| [Integrated](../../logs/pre_editor/bistro-performance/sponza-integrated/visit.json) | 8.715 / 8.831 | 7.895 / 8.013 | 1485 / 1485 | 79 / 81 |
| [Integrated with depth only](../../logs/pre_editor/bistro-performance/sponza-depth/visit.json) | 7.658 / 7.737 | 6.863 / 6.945 | 1493 / 1500 | 82 / 83 |
| [Recovery](../../logs/pre_editor/bistro-performance/release/sponza-visual/visit.json) | 7.671 / 7.732 | 6.876 / 6.945 | 1500 / 1500 | 82 / 83.5 |

The opaque pass accounts for 0.941 of the 0.960 ms parked increase and 0.984 of 1.005 ms moving. The three controls ran in P0 at 6001 MHz memory, about 90 W and 100% median board utilization. The fastest control ran last and hottest. The clock difference between Integrated and depth only was about 1% or less, while the scene cost fell by about 12%. The samples were observational and clocks were free to vary.

**Cause and correction.** The previous selector compiled radiance whenever the device could bind it. Sponza has a 14-layer GERV0002 depth asset and a diffuse-only local probe. It cannot supply reflection planes or a panorama. The runtime guard already kept the finite-capture mix at zero. The measured penalty comes from carrying that additional code in the linked program even when its result is unavailable.

The [scene](../../GEngine/src/Project/SceneDocumentResources.cpp) now chooses among no visibility, depth and depth with radiance from the actual loaded resources. The [receiver key](../../GEngine/include/GEngine/Renderer/SceneRenderResources.h) keeps these cases separate through lightmap fallback and both direct-light kernels. [Shader generation](../../GEngine/src/Renderer/SceneRenderResources.cpp) still checks hardware support. Current geometry and current lightmap bindings still gate radiance at draw time. Both mapped and unmapped Bistro receivers keep access to the volume.

### What the compiler evidence supports

A [compile-only check](bistro_performance/receiver_check.cpp) covered all 36 receiver keys, including recovery of the unmapped key. An isolated [linked-program inspection](bistro_performance/linked.json) on the RTX 3070 Laptop GPU, driver 610.88, reused the NVIDIA program query with the same mapped opaque material interface. The probe linked the following variants inside one process. Only the ordinary recovery path rendered. The table counts static fragment program lines, declared R temporaries and explicit-LOD texture instruction sites (`TXL`). Pairs give the complete / profile variants.

| Program body | Lines | R temporaries | TXL sites |
| --- | ---: | ---: | ---: |
| Reflection | 6870 / 6498 | 58 / 47 | 37 / 37 |
| Add roughness-dependent volume direction | 6912 / 6540 | 58 / 47 | 37 / 37 |
| Also add the broad chart path and curvature fallback | 7021 / 6641 | 59 / 47 | 37 / 37 |
| Integrated, including energy coupling and multiple scattering | 7182 / 6801 | 60 / 48 | 38 / 38 |
| Recovery on a depth-only provider | 6392 / 6020 | 56 / 45 | 33 / 33 |

The direction change alone added no texture sites or temporary vectors. The finite chart path added normal and position derivatives outside the finite-capture branch. It reused the same seven atlas layers. Sponza still evaluates its diffuse-only chart reflection and depth visibility. The extra energy term can use a panorama sample on an unmapped finite receiver. Sponza’s local specular flag is zero, so it cannot take that branch. The counts of `TXD`, `TXG` and `TEX` stayed constant within each column of variants.

The shorter program and lower temporary count support eliminating unnecessary code. The [driver representation](../../logs/pre_editor/bistro-performance/linked/) cannot establish hardware register allocation, spills, occupancy, executed texture fetches or the individual cost of each term. No per-term timing or claim that energy compensation alone caused the slowdown is warranted.

### Frontage repeated view settings across shader switches

The [Integrated traces](bistro_closeout/performance.md) showed faster scene GPU time than Reflection but slower submissions. The new coverage raised mapped draws from 62 to 127. Parked opaque submissions went from 607 to 636 and median CPU time in that pass rose from 1.480 to 1.886 ms. The [private control](../../logs/pre_editor/bistro-performance/frontage-control/engine.log) counted 110 executions of the reflection uniform block in frame 100.

[Frame submission](../../GEngine/src/Renderer/FrameSubmission.cpp) now remembers which lit programs have received the current view’s settings. The list lasts for one submission. Excess programs fall back to updating their settings. The per-draw triangle offset, material, textures, selection, ordering and depth pass remain intact.

The [matched control and recovery](bistro_performance/passes.json) use the same project, GLSL and rebuilt engine. The control substitutes the old submission unit with a one-frame count. Both issued 636 / 637 median opaque draws. The ordinary viewport images match exactly.

| Frontage opaque CPU ms | Control median / P95 / P99 | Recovery median / P95 / P99 |
| --- | ---: | ---: |
| Parked | 1.944 / 2.428 / 2.955 | 1.686 / 2.120 / 2.364 |
| Moving | 2.097 / 3.043 / 3.521 | 2.042 / 2.839 / 3.279 |

The control’s median scene GPU time was 5.880 / 5.735 ms and recovery measured 6.058 / 5.776 ms. The CPU improvement is measurable. The separate submission visits also include synchronization, UI, presentation and scheduling. Their full tail improvement cannot be assigned to the uniform change alone.

The [chronological trace analysis](bistro_performance/tails.json) counted intervals over the Reflection P99 allowances of 11.4588 / 11.7014 ms. Reflection had 14 / 9, Integrated had 30 / 38 and recovery had **3 / 3**. Consecutive pairs fell from 16 / 22 to 1 / 1. Integrated’s median board samples were 1515 / 1365 MHz at 84.5 / 87 °C and 81 / 83% utilization. Recovery measured 1500 / 1395 MHz at 84 / 86 °C and 82.5 / 82%. Both used 6001 MHz memory. Board samples are too sparse to assign individual delays to clock changes.

### Warehouse variability remains unresolved

Warehouse has no reflection visibility provider. In motion, the median interval was 3.515 ms for Reflection, 3.524 ms for Integrated and 3.526 ms for recovery. Intervals above the prior 4.235 ms diagnostic cutoff numbered 178, 190 and 98 of 2,000 respectively, with 1, 1 and 0 consecutive pairs. After a long interval, the next median was 2.232, 2.296 and 2.250 ms. The moving medians on the board were all 86 °C, with memory at 5501, 6001 and 5501 MHz. Similar medians and isolated delays are consistent with variable pacing. They do not identify a cause.

The original Optimized run had 36 such delays. Reflection missed moving P95 against Optimized and the [Optimized replay](reflection_fidelity/warehouse-control.json). A cooler [standalone visit of the same Reflection build](reflection_fidelity/warehouse-pair.json) had 25 at 82 °C and measured 294.77 / 3.9668 / 4.2983. Integrated missed moving P95 and P99 against Optimized. Recovery cleared both this time. Its P95 of 4.1978 ms has only about 0.037 ms of headroom against Optimized. No Warehouse-specific fix or repeatability claim follows.

## Visual preservation and cost

The [paired comparisons](bistro_performance/views.json) used matching scene, project, pose, shader and draw settings. Each view contains 2,073,600 pixels. The two Bistro half-float HDR and display buffers and the saved PNGs are **byte-identical to Integrated**. The comparisons include all 19 recorded Bistro regions.

| Native frame | Changed HDR pixels | Largest linear RGB difference | Changed display pixels | Largest code difference |
| --- | ---: | ---: | ---: | ---: |
| [Shaded Terrace](bistro_performance/resultterrace.png) | 0 | 0 | 0 | 0 |
| [Café Frontage](bistro_performance/resultfrontage.png) | 0 | 0 | 0 | 0 |
| [Sponza atrium](bistro_performance/resultsponza.png) | 384 | 0.000977 | 19 | 1 |
| [Door surround](bistro_performance/resultentry.png) | 290 | 0.0000306 | 17 | 1 |

- **Terrace** retains the [wood, slat sides, bottle shoulder, ashtray and awnings](bistro_closeout/materials-terrace.png). Scene-linear mean absolute Y error against matched Cycles remains 0.02585, down from 0.03538 in Reflection.
- **Frontage** retains the [scooter awning, shaded furniture, cross street and façade](bistro_closeout/materials-frontage.png). The same error remains 0.03050, down from 0.04115. Glazing pixels match throughout both final views. The prior [102,556-sample glazing check](bistro_closeout/coverage.json) is retained as historical reflected-channel evidence. This run compared final HDR and display output.
- **Sponza** retained all 2,019 atrium and 219 doorway bright-edge flags without additions or removals. Mean absolute linear Y change was below 0.000000005 in both views. The separate compiler probe’s incidental atrium display differed from the paired recovery capture by one code at 25 pixels. It was excluded from the paired score.

In ordinary Editor visits, the parked 768 × 432 viewport matched Integrated exactly for both Bistro cameras and Warehouse. Sponza differed by one code at 19 pixels. Warehouse’s parked opaque pass recorded 469 items in 189 draws versus 474 in 190 before. Its camera, input hashes and full client image matched Integrated. The reason for the count difference remains unverified, which limits interpretation of the small GPU change. Warehouse had no native HDR readback in this campaign.

Review the ordinary motion captures for [Terrace](bistro_performance/motion-terrace.webp), [Frontage](bistro_performance/motion-frontage.webp), [Sponza](bistro_performance/motion-sponza.webp) and [Warehouse](../../logs/pre_editor/bistro-performance/release/warehouse-visual/motion.webp). They have independent timing. The [shifted Terrace views](bistro_closeout/translation.png) remain from the original closeout.

The [shader](../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag) is byte-identical to Integrated. The roughness-dependent direction, normal-turn fallback, directional chart reconstruction, coupled diffuse and specular weights and multiple-scattering term remain intact. The seven chart texture reads still provide both lighting evaluations. The lightmap keeps all **8,254 incremental samples**, comprising [7,366 initial](bistro_closeout/bake.json) and [888 supplemental](bistro_closeout/returns.json) sites. Lighting inputs, material descriptors, reflection captures, exposure and sampling are unchanged. No bake ran.

The shared lighting limit is 33,554,432 bytes. Both Bistro views load **33,551,956 bytes**, with 2,476 bytes spare. Sponza loads 33,498,468 and Warehouse 17,254,984. The [allocation breakdown](bistro_closeout/coverage.json) and the new load traces agree. These figures exclude general application and driver residency.

The [remaining visual limitations](bistro_closeout/evidence.md) include the smaller table, left lamp post, curb coverage, real seams and sunlit edges, the opaque bottle, Sponza recesses and the low-roughness direct BRDF. Prior environment preview-card warnings also appear in the daylight launch logs. The scenes presented and bound their lightmaps. Owner visual acceptance remains open.

## Recovery and scope

The [recovery manifest](bistro_performance/candidate.json) pins the [source and binary delta](bistro_performance/review.zip), [build](bistro_performance/build.json), [pre-edit source copies](../../logs/pre_editor/bistro-performance/before.zip) and inherited inputs. The archives depend on this worktree’s retained project assets and DLLs.

| Candidate | Manifest SHA-256 |
| --- | --- |
| [Recovery](bistro_performance/candidate.json) | `216b073e76d42b6ea50c1485637179c0409f00bb6b2f4aebc85e96b9c8dc4836` |
| [Integrated](bistro_closeout/candidate.json) | `0dd500f40ee4c72da7384364f5b102056cf329b081d393cd351e7605ec08f5e3` |
| [Reflection](reflection_fidelity/candidate.json) | `c442b09f904bd3fdf0b0402361f67aa86900d46ab3d48da871510629323e8a56` |

The [Optimized control](native_performance/candidate.json) is also retained. All four share base `26757af9a5db4ca1b6dfe28247ef0dde3171ad1b`. The measured recovery executable is `c5c740baf6167bb23991942db1a74fdc927c3076b0c619626160451099f44bc5`. The installed Editor and existing owner work remain untouched.

From the worktree root, close each Editor before opening another. The first live recovery launch makes a detached copy under `runtime/tmp/bipo`. Other sites are `frontage`, `sponza`, `entry` and `warehouse`.

```powershell
python -B docs/pre_editor/bistro_performance/open_recovery.py --check
python -B docs/pre_editor/bistro_performance/open_recovery.py --site terrace
python -B docs/pre_editor/bistro_closeout/launch.py --site terrace
```

The read-only launcher check passed. It verified the archived members, inherited inputs, recovery executable and DLLs. The [delivery hashes](../../logs/pre_editor/bistro-performance/delivery.json) include the review, measurements, tools and captures. The [scratch inventory](bistro_performance/retention.json) records 39.26 GiB free at entry, 28.32 GiB before cleanup and 38.34 GiB after. Cleanup reclaimed 10.02 GiB from the new private texture and thumbnail caches, one private precompiled header and 281 duplicate files checked against retained assets. The release link inputs, original readbacks, controls, source snapshots and uncommitted work remain available.

The private Release build completed. MSBuild reported MSB8028 for shared intermediate paths during reference queries. Compilation used separate project directories and no Clean target. The existing readback observer emitted C4996 for `getenv`. Python module-name collisions affected setup, the first control’s reduction and viewer generation. The original control capture was retained and reduced with the intended module. No measurement was replaced. The [original failed diagnostics and trials](bistro_closeout/evidence.md#retention) remain on record.

The [roadmap](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md), [lighting stages](SCALABLE_INDIRECT_LIGHTING_STAGES.md) and [architecture audit](RENDERING_FOUNDATIONS_ARCHITECTURE_AUDIT.md) retain their dispositions. The three earlier pilot P99 exceptions apply only to those visits. The 17 historical daylight misses and both GI-2 rejections stand. Frozen workload identities were verified. The 32-light, six-shadow-owner and dirty-shadow workloads were not requalified. Phase 43 remains rejected and unpublished. No further closeout, architecture work, Hybrid-3, staging, commit, tag, push or publication occurred.
