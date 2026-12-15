# Scalable static lighting foundation

**Owner review · two private Release checkpoints · 13 December 2026**

[Compare all eight views](static_foundation/compare.html#camera=arcade) · [Original frames, material regions and timings](static_foundation/measurements.md) · [Index checkpoint](static_foundation/index.json) · [Local checkpoint](static_foundation/local.json)

**Retain the indexing checkpoint. Hold the local checkpoint for Owner review.** The shaded lion is visible at both the diagnostic camera and a new offset. Its display luminance averages **10.02** against **10.17** in Cycles. Recovery averaged **142.70** and the Stage B sky-only control averaged **0.00**. The wall has finite illumination too. A dark stepped fringe, patchy gradients and unresolved parts of the arcade remain. The result does not justify unrestricted camera coverage.

**Performance blocks acceptance.** All eight ordinary Release windows met the preferred targets and four passed the stricter comparison against Recovery. The misses were Terrace parked, both Frontage windows and Warehouse in motion. Both Sponza windows passed. No exception or repeat run was used. Keep Recovery as the technical baseline.

## What changed

I treated [Stage B](LIGHTING_ARCHITECTURE_EVALUATION_OWNER_REVIEW.md) as accepted architecture research. The immediate parent is [Integrated Performance Recovery](BISTRO_INTEGRATED_PERFORMANCE_OWNER_REVIEW.md). Its [candidate](bistro_performance/candidate.json), source state, four frozen workload identities, 5,304 private files, build dependencies, release binaries, retained measurements and underlying archives define the baseline. Checking out the base commit alone is insufficient. Both checkpoints are detached overlays. The installed source, canonical project, material inputs, lighting rigs and original binaries were left in place.

### 1. Lossless indexing

The [encoder](static_foundation/source/tools/directional_lightmap/indexing.py) compares exact table costs for each independent map. For T triangles and S occupied sides the choices are 8T bytes for two wide IDs, 4 × (T rounded up to odd) for paired 16-bit IDs, or 8 × ceil(T/16) + 4S for sparse 32-bit IDs. A dense tie stays dense. A device limit, missing provenance, the transform count or another live allocation can exclude a representation. If none fits, admission fails. The sparse shader tests the appropriate side bit and counts earlier occupied bits to address the compact ID. See the [format and reader contract](static_foundation/FORMAT.md).

| Recovery map | Old index | Sparse index | Saved bytes | Occupied front / back | Total before → after |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Bistro, both cameras](static_foundation/terrace-index.json) | 1,041,108 | 451,312 | 589,796 | 80,292 / 0 | 33,551,956 → 32,962,160 |
| [Sponza](static_foundation/sponza-index.json) | 9,003,380 | 4,604,648 | 4,398,732 | 869,768 / 38 | 33,498,468 → 29,099,736 |
| [Warehouse](static_foundation/warehouse-index.json) | 2,031,832 | 229,712 | 1,802,120 | 25,680 / 0 | 17,254,984 → 15,452,864 |

No transport ran for this checkpoint. Every ID, transform, dependency and signed RGB SH9 mip survived the independent decode. The [Release pairs](static_foundation/specialized.json) returned identical HDR and display bytes on Terrace and Warehouse. Atrium changed 249 HDR pixels with a maximum channel delta of 0.00003052 and ten display pixels by one code against the same loader's dense path. Against archived Recovery this was 227 and eleven. The stored data are lossless. The complete render is not guaranteed bitwise stable.

The initial mixed-layout shader cost 9.48 ms in the parked Atrium control. [Specializing](static_foundation/parity.json) removed the layout decision from the sparse lookup. Final dense → sparse scene GPU medians were 7.797 → 7.808 ms on Terrace, 7.530 → 7.624 on Atrium and 2.593 → 2.618 on Warehouse. These short controls supported proceeding to the second checkpoint.

The loader retains GELM0001/2 and GERV0001/2/3 support. It validates file and source digests, draw geometry, ranges, offsets, unused bits, transform bounds, finite values, sizes and GL limits. [Reader tests](static_foundation/storage_test.cpp) and [encoder checks](static_foundation/maps.py) exercise malformed input, sparse versus dense crossover, restricted capabilities, high IDs and live overlap. An [early detached stale-material control](static_foundation/stale.json) bound no map and charged zero. These tests do not constitute a cross-device campaign.

### 2. Valid local surface support

The [receiver](static_foundation/source/GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag) now tests the covered location for exterior visibility on a diffuse-only depth provider whether the draw lacks a map or its side has no valid ID. A valid zero-fade chart supplies **one total** of exterior and finite indirect light. It replaces the corresponding diffuse provider. Existing fades, local capture weights, separate live sun and rough-response logic stay in place. An unsupported cell can still use applicable local captures and the measured exterior term. A depth hit cannot supply the missing bounce. The diagnostic mode marks the lack of a chart and local capture, and the geometry replay reports missing or blocked support separately.

The [first area](static_foundation/coverage.json) extended a whole blend width into the probe and required 33,870,344 bytes for coarse coverage alone. It exceeded the limit by 315,912. The [retained area](static_foundation/bounded.json) covers the lower, low-X end through half a blend width, intersecting x ≤ −11.2 m, y ≤ 5.2 m and z from −6.65 to 6.65 m. The bounds follow the probe. Placement uses no image values, view votes or named receivers. Existing chart assignments remain intact.

1. [Group connected sides](static_foundation/local_support.py) within the same draw, winding and shared manifold edge. Check the normal cone, radius and outward air segments from centroids, inset corners and edges. The first 27,017 parents serve 119,369 previously unassigned sides.
2. [Reuse reachable transport](static_foundation/support.json) on 448 small flat groups. Normalize only the directly reachable half-metre grid taps. The geometry requested 114 sites, of which 41 matched pinned Stage B data. The other 73 and 26,569 direct surface parents used incremental transport.
3. [Split obstructed sheets](static_foundation/subdivision.json) into 38 projected charts on 113 additional sides. Test the clipped fragments of each 12.5 cm cell. [Filter offline](static_foundation/air.json) within the same sheet after a direct visibility check. The first wall pass left a pronounced square outline. [Partial masks](static_foundation/partial.json) let 510 interrupted cells use one reachable parent on a subset of their footprint. The existing last half stores nine bits exactly. A missing subcell contributes no coverage credit.
4. Reserve point supports and interrupted cells before filtered detail. Point and discrete charts sample a single resident base texel. Only 29 new smooth charts use filtered L1/L2 footprints. Their aligned gutters stay within one side. A rejected refinement can retain the valid parent. No such child substitution was needed in this selection. Four guard rows preserve old edge clamping at each level.

The new work used 2,048 incident directions per site, seed 42 and six bounces. No moving-receiver gather, image-colored coefficients, additional reflection layer, lossy codec or expensive rough kernel was added. The [Release build](static_foundation/build6.json) prepares the ordinary sparse path and the cell path only as needed. Eight of 193 Sponza draws reference cells. Restricting that code to those draws reduced the [all-sparse variant's](static_foundation/sponza-view.json) 8.267 ms parked Atrium median to [7.757 ms](static_foundation/sponza-release-view.json). Compile checks covered all 72 receiver combinations. Depth Prepass, depth-only versus radiance selection, view-uniform reuse and restored glazing remain active.

## Visual inspection

The [viewer](static_foundation/compare.html#camera=arcade) provides original images, synchronized crops, a divider and alternate Fountain controls. The [pixel tables](static_foundation/measurements.md) include RGB and linear errors, material masks, the complete frames and the independent paired observer readings. Each entry below compares to matched Cycles at native resolution. Display Y MAE is in 8-bit codes.

| View | Linear Y MAE, Recovery → local | Display Y MAE, Recovery → local | Inspection |
| --- | ---: | ---: | --- |
| [Bistro Terrace](static_foundation/compare.html#camera=terrace) | .025854 → .025854 | 11.400 → 11.400 | Table, bottle, awnings and adjacent panes retained |
| [Bistro Frontage](static_foundation/compare.html#camera=frontage) | .030500 → .030500 | 10.972 → 10.972 | Posts, awnings, glazing and scooter retained |
| [Bistro Walk, held out](static_foundation/compare.html#camera=walk) | .026344 → .026344 | 12.599 → 12.599 | Street reflection and seating unchanged |
| [Sponza Atrium](static_foundation/compare.html#camera=sponza) | .012449 → .012450 | 5.811 → 5.812 | Slight regression, dark portal and upper window still differ |
| [Sponza Entry](static_foundation/compare.html#camera=entry) | .002020 → .002020 | 4.768 → 4.768 | Five pixels moved by more than one code, grille still too dark |
| [Sponza Aisle, held out](static_foundation/compare.html#camera=aisle) | .029408 → .029400 | 12.654 → 12.650 | Near pier still brighter and grainier than the reference |
| [Sponza Fountain](static_foundation/compare.html#camera=arcade) | .050429 → .029232 | 35.611 → 17.808 | Carving and wall recover shape, vault remains too dark |
| [Sponza Offset, fresh](static_foundation/compare.html#camera=fresh) | .050678 → .028974 | 36.138 → 17.898 | Correction survives the cut, visible steps remain at the trim |

Terrace, Frontage and held-out Walk were byte-identical to Recovery in both HDR and display. That preserves the existing strengths and the existing differences from Cycles. The table and slat sides measure 2.91 and 3.06 codes. The glazing still softens the grille and shifts the green frames. Pane error is 15.75 codes. The two Frontage awnings measure 4.18 and 5.80, and the scooter measures 15.36. The near post and lamp retain visible edge contrast. No reference pixels were copied into a lighting sample.

On Atrium, 428 display pixels moved by over one code. Of these, 346 moved further from Cycles. Entry's five larger changes all worsened. On Aisle, 199 of 314 such pixels improved. The selected left arcade and floor windows stayed at 29.23 and 6.04 codes. The changes are localized and include regressions.

The [fresh camera](static_foundation/entry.json) moved PhysCamera003 by (+0.35, +0.15, −1.00) m with unchanged orientation. Its [independent Cycles frame](static_foundation/fresh-trace.json) used 192 samples, six bounces and the established display transform. Selection preceded allocation. The new image and hit results did not set the map, lighting or materials. The [left recess](static_foundation/compare.html#camera=fresh&area=left%20recess) improved from 106.29 to 7.255 display codes, while the arcade still measures 25.12. The cut compares independently opened views of a resident map. It tests immediate availability at the destination. It does not measure a continuous turn, temporal stability or streaming latency.

### The Fountain test

| Region | Pixels | Cycles mean Y | Recovery | Sky test | First wall pass | Final mean Y | Final Y MAE |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sculpture](static_foundation/compare.html#camera=arcade&area=sculpture) | 39,627 | 10.17 | 142.70 | 0.00 | 10.02 | 10.02 | 2.40 |
| [Surround](static_foundation/compare.html#camera=arcade&area=surround) | 200,248 | 23.14 | 173.23 | 4.54 | 22.66 | 23.16 | 3.98 |
| [Niche](static_foundation/compare.html#camera=arcade&area=niche) | 239,875 | 21.00 | 168.19 | 3.79 | 20.57 | 20.99 | 3.72 |

[Cycles](static_foundation/compare.html#camera=arcade&area=niche&mode=split) shows shadow detail on the face, mane and molding. Simply [adding charts](static_foundation/compare.html#camera=arcade&area=niche&arm=more) left the carving bright. The [sky-only control](static_foundation/compare.html#camera=arcade&area=niche&arm=sky) lost all 39,627 pixels in the sculpture window to display black. The new view shows the carving and its base, with 516 display-black pixels versus two in Cycles. The [first cell trial](static_foundation/compare.html#camera=arcade&area=niche&arm=pilot) left 6,130 black pixels on the surround. The final pass reduces that to 1,644 versus zero in Cycles. Dark outlines and coarse variation remain at intersections. The upper third still has 31.40 codes of error and the full frame averages 77.30 versus 90.26. Whole-frame improvement alone would hide these problems.

## Coverage and leakage

[Independent replay](static_foundation/replay.json) sampled a 256 × 144 geometry grid per camera and an area-weighted scene sample. Old counts measure the presence of a prior chart. New credit requires an actual enabled footprint, no blocked contributing segment and compatible orientation. The last column includes empty cells, blocked samples and surfaces outside the region. Some can use local captures. These counts are neither screen-pixel percentages nor a claim that the prior charts are leak-free.

| Selection | Eligible | Prior chart | Added credit | Without chart credit |
| --- | ---: | ---: | ---: | ---: |
| Atrium | 36,864 | 36,863 | 0 | 1 |
| Entry | 36,864 | 36,654 | 0 | 210 |
| Aisle | 36,857 | 36,552 | 0 | 305 |
| Fountain | 36,864 | 14,548 | 4,201 | 18,115 |
| Niche subset | 4,221 | 0 | 3,940 | 281 |
| Sculpture subset | 680 | 0 | 672 | 8 |
| Offset cut | 36,864 | 16,697 | 4,409 | 15,758 |
| PhysCamera004 | 36,864 | 3,906 | 0 | 32,958 |
| Area sample | 15,087 | 2,301 | 1,155 | 11,631 |

The sculpture subset had no blocked taps. Eight hits on the wall still lacked support. The full Fountain replay found **24 obstructed hits** and 25 missing footprints in 4,250 attempted additions. Offset had 19 and 26 in 4,454. The area sample had 23 obstructed hits and four missing. Discrete witness tests cannot prove visibility everywhere between them. Earlier Stage B findings on old chart crossings still stand.

On the [72 independent pre-material receivers](lighting_architecture/niche.json), the new valid groups have E/π Y errors of .00345 on the sculpture (23/24 credited), .00342 on the previously unassigned surround (21/24), and .00256 on the third group (24/24). Four failed or missing observations are excluded and remain unresolved.

- [Thin geometry](static_foundation/thin.json) yielded 324 mapped opposing triangle pairs 2.37–23.13 mm apart. None shared a chart. [Boundary checks](static_foundation/boundaries.json) found no shared chart across 26,217 sharp edge pairs. These are ownership tests. They cannot rule out every radiometric leak.
- All 58 new filtered mip comparisons reproduced the compatible child means exactly. At L2, 115 Fountain, 84 Offset and 240 area hits had no blocked contribution. The 30 smooth filtered-to-parent edge pairs still show a median absolute E/π Y jump of .00304, P95 .0210 and maximum .2573. Existing-to-parent P95 is .0432. Coarse transitions need further work.

## Shared residency

The cap is **33,554,432 bytes per live lighting set**, including concurrent owners. Values are bytes. Coefficients include fade or coverage bits, padding and all three mips. The GERV column includes visibility and reflection data.

| Final map | Coefficients | Index | Transforms | GERV | Live | Spare |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Bistro | 17,912,832 | 451,312 | 92,800 | 14,505,216 | 32,962,160 | 592,272 |
| [Sponza](static_foundation/sponza-finite.json) | 19,267,584 | 5,134,144 | 1,481,440 | 7,340,032 | 33,223,200 | 331,232 |
| Warehouse | 15,203,328 | 229,712 | 19,824 | 0 | 15,452,864 | 18,101,568 |

Bistro retains 7,864,320 depth bytes, 6,291,456 plane bytes and 349,440 panorama bytes. Sponza retains depth only. Its 92,590 transforms cover 989,228 front and 60 back assignments, including 119,482 IDs above 65,535. The local map spends 4,123,464 of the recovered bytes, finishing 275,268 below Recovery. The serialized GELM is 25,999,872 bytes including 116,704 descriptor bytes. No additional lighting geometry, resident free-space field, staging atlas or reflection layer was used. CPU bake data, archive sizes, material caches, process and board readings are separate from the payload.

The [reservation](static_foundation/source/GEngine/src/Renderer/StaticLightingStorage.h) admits an incoming allocation only while all live map, field and visibility allocations still fit. It releases with the last resource owner. A simultaneous second full Sponza generation cannot fit. Each timed visit used one cold project open. Neither hot replacement nor GPU fence retirement was qualified.

## Ordinary Release comparison

[Unrounded evidence](static_foundation/cost.json) · [Scored sessions](static_foundation/measurements.md#parked-and-moving-application-submissions) · [Recovery](bistro_performance/cost.json)

Each scene had one scored Release x64 visit at a physical 1920 × 1080 render target, 4× MSAA, 16× AF and High shadows. The Editor client was 1600 × 960 on the external LG. Two windows per visit each measure 2,000 application submission intervals after 120 warm submissions. The strict test allows at most 5% FPS loss, P95 growth of max(5%, 0.2 ms) and P99 growth of max(5%, 0.5 ms) against the unrounded Recovery record. Preferred limits remain average ≥60 FPS, P95 ≤16.67 ms and P99 ≤20 ms.

| Visit | FPS | P95, ms | P99, ms | Δ FPS | Δ P95, ms | Δ P99, ms | Strict |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| Terrace parked | 111.04 | 10.8020 | 11.8152 | −3.14% | +0.7650 | +1.0471 | MISS P95 and P99 |
| Terrace moving | 106.93 | 11.3647 | 12.6388 | +0.01% | +0.0005 | +0.3820 | PASS |
| Frontage parked | 114.85 | 10.4216 | 11.5649 | −2.34% | +0.7502 | +1.0475 | MISS P95 and P99 |
| Frontage moving | 114.17 | 9.7232 | 13.3974 | −0.86% | +0.1045 | +2.8308 | MISS P99 |
| Sponza Atrium parked | 119.04 | 9.2354 | 9.6328 | −3.27% | +0.1151 | +0.1789 | PASS |
| Sponza Atrium moving | 116.40 | 9.5239 | 10.0958 | +0.16% | −0.1285 | −0.0222 | PASS |
| Warehouse parked | 293.32 | 3.9762 | 4.3240 | −0.30% | −0.0141 | +0.0656 | PASS |
| Warehouse moving | 290.07 | 4.4975 | 5.0897 | −0.13% | +0.2997 | +0.1961 | MISS P95 |

Every window stayed within the FPS allowance. The largest tail change was Frontage motion P99, up 2.8308 ms against an allowance of 0.5283 ms. The longest single interval was 22.0304 ms. The retained collector and independent reconstruction passed the setting, cooldown, trace loss and interval-count checks. The single comparison cannot isolate the cause of tail variation. The indexing checkpoint has controlled paired evidence only. Do not infer an eight-window pass for it from these results.

The [Recovery results](BISTRO_INTEGRATED_PERFORMANCE_OWNER_REVIEW.md) stand at 8/8 against Reflection, 2/8 against Published and 4/8 against fixed Stage 3A. The [Integrated misses and failed trials](bistro_closeout/performance.md), [Stage 3E results](PHASE_42_STAGE_3E_OWNER_INSPECTION.md), 17 daylight misses, both GI-2 rejections, [earlier exceptions](FOUNDATIONAL_LIGHTING_FIDELITY_OWNER_REVIEW.md) and [three scoped pilot exceptions](PHASE_42_ROOM_IRRADIANCE_PILOT_CLOSURE.md) retain their original scope. No exception transfers.

## Recovery and limits

Use the detached [checkpoint verifier and launcher](static_foundation/open_checkpoint.py) with the original Recovery chain. The hashes below are SHA-256 of the ZIP deltas. The manifests bind the exact source overlays, maps, scenes, ordinary and paired executables and dependency identities.

| State | Manifest | Verified archive |
| --- | --- | --- |
| Performance Recovery | [Original](bistro_performance/candidate.json) | [`0e23e62d2b54cbaa16a88cd11d65fcc2378cbbaf16844aee03d06fd2150e2579`](bistro_performance/review.zip) |
| Index | [Checkpoint 1](static_foundation/index.json) | [`e8a842f759a708b12ca24c696fcdfa8d298ea216864deb1a02a88047015bc90b`](../../logs/pre_editor/static-foundation/index.zip) |
| Local | [Checkpoint 2](static_foundation/local.json) | [`52af11127e7641bd25dd8d6452f6cc7f932f7b5acbc05acca11bdfd0a441224b`](../../logs/pre_editor/static-foundation/local.zip) |

Run from the worktree root to verify without launching.

```powershell
python -B docs/pre_editor/lighting_architecture/baseline.py check
python -B docs/pre_editor/static_foundation/open_checkpoint.py index --check
python -B docs/pre_editor/static_foundation/open_checkpoint.py local --check
```

For an isolated Owner copy the launcher accepts `--site arcade` or `--site fresh` in place of `--check`. Use the current launcher alongside the manifests. The ZIPs depend on the retained base, DLLs and private project inputs. Keep the Recovery chain, the [private artifacts](../../logs/pre_editor/static-foundation/) and the paired buffers under `runtime/tmp/ssf/readback`. The [evidence index](static_foundation/evidence.json) binds the delivery. Only the paired run's 774 untracked derived texture and IBL cache files were cleared after capture, recovering 6,898,973,989 bytes. The existing timing collector also discards its own disposable profiles and verifies raw trace archives before removing duplicates.

The first mirror build needed the same relative RBS test headers. The first geometry setup could not open an unused historical GI-1 report. The working snapshot excludes that seed dependency and checks its geometry counts, bounds, project and scene against the Stage B snapshot. Release builds warn about private temporary intermediate paths (MSB8029). The existing missing sky preview card warning also appears on Sponza. The lighting source checksum and runtime binding were verified independently. These observations and the earlier controls remain in the private logs.

The [roadmap](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md) and [lighting stages](SCALABLE_INDIRECT_LIGHTING_STAGES.md) retain their authority. `UNQUALIFIED_MAPPING` remains open. These results qualify neither physical scanout nor the four frozen 32-light workloads, six independent shadow owners or 3.5 / 5.0 ms dirty-shadow limits. D0, PERF65-04, OD-11 and Milestone D exit retain their prior dispositions. Phase 43 remains rejected and unpublished.

**Stop at Owner review.** No full virtual lightmap, Hybrid-3, dynamic GI, PBR qualification, reflection experiment, production integration, commit, tag, push or publication was started.
