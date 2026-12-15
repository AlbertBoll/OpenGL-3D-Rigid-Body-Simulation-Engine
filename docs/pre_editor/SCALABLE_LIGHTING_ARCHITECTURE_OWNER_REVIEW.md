# Scalable lighting architecture | Owner review

[Compare full frames and camera turns](scalable_lighting/compare.html) · [Inspect a private build](scalable_lighting/RECOVERY.md) · [Measurements](scalable_lighting/MEASUREMENTS.md) · [Original screenshots and diagnosis](scalable_lighting/DIAGNOSIS.md)

**Awaiting Owner visual and architecture review.** I recommend inspecting **Confirmed**, the 62.86 MiB connected surface map. It restores much of the missing bounce light, reduces display luminance error in all eleven Sponza views and preserves all three measured Bistro images byte for byte. **The strict performance gate failed.** Moving Frontage exceeded its P99 limit. Thin seams, incorrectly lit contacts and missing reflections remain. No version has been promoted.

| What matters | Measured result |
| --- | --- |
| Independent Sparse Index | 8/8 preferred and 8/8 strict against Recovery |
| Selected candidate | 8/8 preferred and **7/8 strict**. Both Atrium windows pass. |
| Atrium during movement | 126.69 FPS, 9.06 ms P95, 9.50 ms P99 at physical 1920 × 1080, 4× MSAA, 16× AF and High shadows |
| Coverage | All 405,198 eligible camera hits assigned. 403,650 (99.62%) had unobstructed, correctly oriented support. |
| Resource decision | 64 MiB build on this 8 GiB board. Two larger trials loaded their maps and then failed to open a full-quality viewport. |
| Disk recovery | [All four worktrees](scalable_lighting/SPACE.md#allocation-at-owner-review) audited. Free space rose from 5.61 to 100.10 GiB before restart and stood at 92.34 GiB at handoff. |

For a first look, open the [saved Owner window](scalable_lighting/compare.html#camera=owner) and [reconstructed staircase](scalable_lighting/compare.html#camera=stairs). The divider compares any two recorded stages. For the private Release Editor, run this command from the worktree root.

```powershell
python -B docs/pre_editor/scalable_lighting/open_confirmed.py --site owner
```

The [launcher and identities](scalable_lighting/RECOVERY.md) bind the existing Recovery dependencies, the Resident archive and the sample correction. Git HEAD alone is insufficient. Keep the [source overlay](scalable_lighting/source/), both archives and the uncommitted source tree. The installed Editor, ordinary source files and Owner's projects remain in their original state.

## Decision and controls

I recorded the Owner's [budget amendment and scope](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md#scalable-lighting-architecture-and-scene-wide-fidelity). The project-wide 32 MiB limit is removed for this work. An explicit, bounded device policy takes its place. The [architecture evaluation](LIGHTING_ARCHITECTURE_EVALUATION_OWNER_REVIEW.md), [Foundation](SCALABLE_STATIC_LIGHTING_FOUNDATION_OWNER_REVIEW.md) and their matched references, visibility tests and solver informed the choice. The [registered views and sampling plan](scalable_lighting/design.json) reserve Balcony and Upper before allocation. Geometry and transport determine all lighting assignments.

* **Sparse Index qualifies independently for submission cost.** I measured the archived build against [Recovery](BISTRO_INTEGRATED_PERFORMANCE_OWNER_REVIEW.md). All eight ordinary Release windows met the preferred and strict targets. Its prior lossless indexing and visual checks apply to those exact files. It keeps the original gaps in lighting coverage.
* **Local remains at four strict passes out of eight.** Switching from the Index to the Local fragment shader in the same executable added 0.125 ms median scene GPU time on Frontage and 0.011 ms in Warehouse. Both image pairs were identical. The Warehouse submission counts differed slightly. This can explain some extra work on Frontage. It cannot explain the entire 2.831 ms increase in moving P99. All 32 intervals above that limit were isolated. [Measurements and caveats](scalable_lighting/INDEX.md)
* **Use one connected static surface map for new bakes.** For each admissible side, keep either a direct point address or a projected patch of a connected sheet. Place and solve all coarse samples before spending more on interrupted surfaces and areas of high irradiance variation. Price the complete packed layout. Keep signed transport, sheet-specific visibility and a single diffuse contribution. Use the existing live direct lights, material response and reflection model.

### How storage changed the decision

| Tested configuration | Atrium lighting, including visibility | Outcome |
| --- | ---: | --- |
| 32 MiB, Index | 27.75 MiB | Fast control. Missing local surface support. |
| 128 MiB, coarse | 119.50 MiB | All eligible sides assigned. Interpolation across solids still leaked. |
| 256 MiB, fine | 237.28 MiB | Bound the map, then **failed** to fit the first High-shadow viewport. No native quality result. |
| 128 MiB, Balance | 126.90 MiB | Rejoined compatible patches and cut interpolation at solids. Complete paired images. |
| 256 MiB, Detail | 143.96 MiB | More valid support in the paired images. **Ordinary first viewport refused** even with the reduced 145 MiB build allowance. No Atrium timing window. |
| 64 MiB, Resident and Confirmed | 62.86 MiB | Compact storage with a higher minimum density on rejoined sheets. |

A [complete coarse pass](scalable_lighting/surfaces.json) requires 988,097 charts. Even one 24-byte texel per chart, 233,680 directory headers and 7,340,032 bytes of exterior visibility add up to 33,858,520 bytes, **32.29 MiB** before any run addresses, transforms or padding. With the [rejoined layout](scalable_lighting/confirmed-map.json), one texel for each of 832,587 charts plus its actual directory, transforms and exterior visibility would require 36.28 MiB. A smaller global lighting limit would force some receivers out of this representation in Atrium. The small fixture fits 32 MiB easily.

The [two refusals](scalable_lighting/FORMAT.md#admission-and-retirement) are material. After accounting for measured subsequent allocations and the drop in available memory, the estimated allowance here fell to 74.02 MiB. I selected the next smaller tier. None of the larger trials warrants a larger default. [Full-colour trials](scalable_lighting/full-precision.json) remain separately recoverable. The six completed [Detail timing windows](scalable_lighting/detail-cost.json) do not qualify the missing two.

### What the 64 MiB selection changes

[GELM0005](scalable_lighting/FORMAT.md#gelm0005-in-the-review-candidate) encodes runs of identical addresses within 16-triangle blocks, embeds point coordinates in those addresses and shares repeated binary visibility grids within a sheet. A 2,048 × 948 texture array uses three filtered RGBA16F layers. The builder solves all nine RGB spherical harmonics. The renderer reconstructs directional luminance with the colour measured at the surface normal. This is an approximation. It loses hue changes with direction, particularly at grazing angles. [Alternatives on the same transport](scalable_lighting/FORMAT.md#why-use-the-surface-normal-for-colour) quantify the trade.

The additional mips in the failed 237 MiB experiment applied to only 302 of 405,198 tested camera hits. The selected map spends the space on spatial support at L0. Aligned, uninterrupted charts can use signed L1 and L2 in other allocations. Crossing a wall is never a reason to average both sides. At a detected cut, the shader selects a compatible edge or corner. Near thin or multiply intersecting solids, a valid sample may still be missing. A single cut cannot describe arbitrary geometry.

Across newly solved sites I kept the 2,048-direction, six-bounce Cycles policy. Exceptional global and isolated estimates receive four independent checks each. The [additional checks](scalable_lighting/isolated-check.json) of 344 isolated estimates added 2,818,048 directions, or 0.067% of the solve including the base. No blanket clamp, exposure change, artificial fill, object gain or reference colour enters the solution. The [resolved component tests](scalable_lighting/resident-sums.json) account for direct, diffuse plus emission, reflected and background energy to within 0.000835 linear luminance at 74 controls. The Resident process took 3,091 s with a verified base, plus 54 s for incremental confirmation and encoding. The [offline costs](scalable_lighting/COSTS.md) separate verified reuse from the amount of work in a cold bake.

## Coverage and native images

[Coverage survey](scalable_lighting/resident-support.json) · [Final replay](scalable_lighting/footprint-limit.json) · [All errors, gains and losses](scalable_lighting/MEASUREMENTS.md#which-good-pixels-changed)

The builder assigned 3,738,846 front and 310 back sides across 401 draws. Each occupied four-metre cube in the survey has at least one clear sample. Of 131 cubes seen by the cameras, only 41 had **all** samples clear. The two reserved views have 73,139 clear hits out of 73,437. Surface-area sampling, including occluded geometry, has 14,797 out of 15,087 across 377 cubes. There were no zero map responses at the camera test points. Three area samples returned zero on stone surrounds where [independent measurements](scalable_lighting/resident-remaining.json) found very weak finite bounce (0.000007 to 0.000119 E/π). These counts measure support at the sampled points. They do not certify every playable position.

For each complete 1920 × 1080 frame I measured mean absolute display luminance error in 8-bit codes against matched Cycles. Lower is better. A dash means no matching Local observation.

| View | Recovery | Local | Selected |
| --- | ---: | ---: | ---: |
| [Window](scalable_lighting/compare.html#camera=owner) | 13.158 | 13.158 | 7.017 |
| [Stairs](scalable_lighting/compare.html#camera=stairs) | 4.775 | 4.775 | 2.200 |
| [Atrium](scalable_lighting/compare.html#camera=sponza) | 5.811 | 5.812 | 5.490 |
| [Doorway](scalable_lighting/compare.html#camera=portal) | 5.391 | — | 3.305 |
| [Fountain](scalable_lighting/compare.html#camera=arcade) | 35.611 | 17.808 | 6.012 |
| [Offset](scalable_lighting/compare.html#camera=fresh) | 36.138 | 17.898 | 5.759 |
| [PhysCamera004](scalable_lighting/compare.html#camera=gallery) | 90.530 | 20.425 | 3.432 |
| [Entry](scalable_lighting/compare.html#camera=entry) | 4.768 | 4.768 | 4.484 |
| [Aisle](scalable_lighting/compare.html#camera=aisle) | 12.654 | 12.650 | 12.248 |
| [Balcony, reserved](scalable_lighting/compare.html#camera=balcony) | 25.703 | — | 7.720 |
| [Upper, reserved](scalable_lighting/compare.html#camera=upper) | 15.309 | — | 5.971 |
| [Bistro Terrace](scalable_lighting/compare.html#camera=terrace) | 11.400 | 11.400 | 11.400 |
| [Bistro Frontage](scalable_lighting/compare.html#camera=frontage) | 10.972 | 10.972 | 10.972 |
| [Bistro Walk](scalable_lighting/compare.html#camera=walk) | 12.599 | 12.599 | 12.599 |

The [linear measurements](scalable_lighting/MEASUREMENTS.md) show a reversal in Aisle. Its mean absolute linear luminance error rose from 0.029408 to 0.029576. Individual surfaces and patches can regress even in frames where both averages improve. The full images and scores retain the Editor grid, real openings and all subpixel edges.

## What changed and what is still visible

* **Below the cross.** Stone, metal and glass were present. A coarse exterior visibility test suppressed the glossy response of black-base glass. A sharper geometric visibility test reduced the black pixels in the measured inset from 242 to one. Mean absolute error fell from 87.37 to 16.47 codes. The inset is still too dark. At Balcony the reflected ray actually hits a floor at 7.517 m. The missing detailed reflection from that floor cannot be supplied by diffuse illumination or by showing sky through the floor.
* **The two Owner views.** I inspected [both original screenshots](scalable_lighting/feedback.json) with the local image viewer. Window uses the saved pose. Stairs uses nine landmarks and a reconstructed pose with a 7.03-pixel median reprojection error at 2,048 wide. Engine and reference use that same reconstruction. The bright rectangle on the wall came from mixing sites behind the floor into the visible wall. After correcting origins and splitting interpolation at solids, errors over 40 codes too bright fell from 9,301 to 137 in that rectangle, 528 to one at the floor joint and 137 to zero in the inside corner. Smaller leaks remain by the sill, trim and right-hand treads. The thin blue diagonal in the foreground is the Editor grid.
* **Shade and sunlight.** Coarse coverage replaces missing bounce and incorrect exterior light on the lion, frame, arches and pier. The warm vault in PhysCamera004 reads well again. A narrow bright line remains at the parapet. The large white strips around the Doorway follow genuine openings. The [finite-sun filter](scalable_lighting/DIAGNOSIS.md#separating-shadow-aliasing-from-indirect-light) reduces jagged edges at separated blockers while keeping near-contact tests. It has local losses. In Aisle most large jumps along the near pier coincide with the mapped normal crossing the direct-light horizon. I kept the authored texture and material response.
* **The square on the plaster.** The same estimate produced a bright patch in Atrium and Entry. One path supplied 71.6% of its energy. A [camera-independent check](scalable_lighting/DIAGNOSIS.md#the-vault-in-two-views) corrected the centre from 149.77 to 84.56 against 84.56 in Atrium and from 149.70 to 83.77 against 82.77 in Entry. Independent measurements confirmed a net benefit. Eight Entry pixels elsewhere worsened by over ten codes. The guard keeps a nonzero response if all four repeats miss a rare light path.
* **Bistro.** Terrace, Frontage and Walk match Recovery byte for byte in HDR and display. This preserves the stone, shop-window reflections, awning and café shadow. Over-bright foliage, hard outlines and some dark trim remain visible against Cycles. These are compatibility results with retained Bistro lighting.

**The representation still leaks at difficult contacts.** At PhysCamera004 (450, 865) the centre has plausible brick lighting, but the pixel also includes a much brighter underlying floor. The result is 106.03 codes against 2.14. The [component measurements and obstruction tests](scalable_lighting/DIAGNOSIS.md#contacts-that-remain-wrong) show that some buried origins see open sky through one-sided geometry. At 193 of the 1,548 unsupported camera hits, even a perfect choice among the existing taps cannot find a clear site. Widening to 4 × 4 on the same sheet leaves 152. Another [stricter partition](scalable_lighting/constrained-score.json) fixed two stair peaks but lost 304 clear sightlines to gain 32. I rejected it. Resolving intersecting or multiply covered fragments needs better separation of surfaces within a footprint. Neither higher density alone nor another threshold has demonstrated that result.

### Continuous movement

I inspected [Entry](scalable_lighting/compare.html#camera=entry&turn=confirmedentrymotion) with the final map and [Fountain](scalable_lighting/compare.html#camera=arcade&turn=residentarcademotion) and [Stairs](scalable_lighting/compare.html#camera=stairs&turn=residentstairsmotion) with Resident. Those two parked images match the final display. Each turn spans about nine degrees and 32 recorded samples. The corrected vault stayed stable. In Entry, flat tracked directions had a 1.58-code P99 change between samples and zero steps over 16 among 530,968 transitions. A final sample repeated. The grille stayed dark and small streaks followed the masonry. In the other turns I saw specks under the columns and slivers around the steps. [Motion measurements](scalable_lighting/MEASUREMENTS.md#moving-camera) include edges and the earlier controls. These short turns do not establish flicker-free traversal.

## Submission performance and residency

[All eight windows and costs](scalable_lighting/MEASUREMENTS.md#ordinary-release-submission-cost) · [Selected sessions](scalable_lighting/selected.json) · [Tail investigation](scalable_lighting/INDEX.md#moving-frontage-in-the-64-mib-build)

The ordinary Release executable used the existing parked and moving 2,000-interval windows. Both Atrium windows pass. Parked gave 127.38 FPS, 8.919 ms P95 and 9.248 ms P99. Moving gave 126.69 FPS, 9.057 ms and 9.496 ms. The measured map change affected only Atrium. The same executable, shader, scenes and resources retain the other six windows and their outcomes.

**Moving Frontage fails P99.** Recovery gave 10.5666 ms. The limit is 11.09493 ms. I measured 12.1631 ms, a miss of 1.06817 ms. There were 29 over-limit intervals, at most two together. Most of the extra time preceded the first measured submission event. The trace cannot separate CPU work, GPU waits or scheduling. The earlier Detail visit passed this window. No repeat or substitution was used to clear the miss. All eight windows meet the preferred absolute targets. These measurements cover frame submission. Presentation and scanout remain unqualified.

The selected Atrium required **65,915,596 resident lighting bytes**, including keyed exterior visibility. Its CPU staging buffer was 58,704,840 bytes. Ordinary preparation took 1.926 s and upload submission 50 ms within a 59.31 s opening, against 69.59 s for Recovery. These are individual observations. WDDM process use peaked at 6,410.84 MiB with 838.16 MiB minimum simultaneous budget margin. Board occupancy peaked at 6,934 MiB, 234 MiB below the 7,168 MiB working limit. The accounts overlap. Managed peak across eleven paired captures was 6,086.44 MiB. All eleven closed with zero live managed bytes.

The [device policy](scalable_lighting/FORMAT.md#admission-and-retirement) accepts `GENGINE_STATIC_LIGHTING_MIB=auto` or a tier. If either pressure or capacity data is unavailable, the ceiling is 32 MiB. With telemetry, 2, 4 and 8 GiB devices can admit up to 64, 128 and 256 MiB respectively. Auto allowed up to 256 here. Paired visits enforced the 64 MiB ceiling. Above the legacy envelope, admission checks managed and measured space for the final store, one transient upload and a one-eighth reserve. Pending and retiring generations count until release. Even sharing visibility, two of these maps require 118.72 MiB together. Full replacement at a hard 64 MiB ceiling requires releasing the prior allocation first. The final retirement drain can block. No general hot-swap latency or cross-device qualification is claimed.

The [first incremental link](scalable_lighting/FORMAT.md#build-compatibility) crashed on a stale caller after a resource-layout change. The delivered clean build recompiled the consumers, matched the offsets, opened the same fixture and completed the actual visits. Keep that failure and use the clean binary only.

## Complexity and generalization

The [ordinary lighting command](scalable_lighting/GENERALIZATION.md) accepts an imported project and scene. With `--spatial` it automatically assigns receivers, builds the map and writes a companion scene that references it. No model names, image colours, hand-placed light assignments or review cameras drive it. The [private overlay](scalable_lighting/source/) changes 11 C++ files, one fragment shader and four existing offline modules and adds nine builder modules. The shader has one extra layout, giving 90 possible resource keys. Programs still link on demand. The depth prepass, per-submission uniform reuse, existing material model and older GELM0001/2/3 assets remain in place. There is no GELM0004 branch or second spatial provider in this release. The [maintenance assessment](scalable_lighting/GENERALIZATION.md#maintenance-cost) counts 2,054 lines for the new offline implementation. The shader adds 202 lines and removes five relative to Local. Most placement and compatibility decisions happen offline. The remaining complexity is concentrated in the partition decoder, exterior visibility and sun silhouettes.

I expect the same command to handle [supported imports](scalable_lighting/GENERALIZATION.md#limits-on-unseen-content) within the storage limits without engine edits. The evidence is an imported architectural scene and a small fixture with an instanced asset, including geometry behind the starting camera. The isolated fixture's resident lighting and draw records were byte-identical after moving only the camera. This does not establish fidelity or performance on another complex scene. Import limits, metre-scale tolerances, high draw counts, layered contacts, strong directional colour, dynamic surfaces and all-resident storage constrain transfer. Automatic assignment runs on the normal offline build command. There is no automatic bake on import. Bistro and Warehouse retain their existing lighting. I did not import or bake another large scene. UE4 Sun Temple and San Miguel remain reserved.

## Preservation and disk recovery

I [verified](scalable_lighting/RECOVERY.md) the 5,304 private Recovery inputs, Index and Local archives and 488 supporting evidence files after cleanup. The [Resident manifest](scalable_lighting/candidate.json) identifies the clean release and its earlier 64 MiB map. The [Confirmed manifest](scalable_lighting/confirmed.json) binds that parent to the corrected solver, map, scene variants and results. No changes to the historical checkpoints are needed to switch versions.

The [storage ledger](scalable_lighting/SPACE.md) records why the bake stopped, the verified restart at 1,048,576 completed sites, the four worktrees, physical allocation, deleted and compressed files and remaining protected dependencies. The emergency cleanup recovered 94.48 GiB before the campaign resumed. Free space remained above 82 GiB throughout the monitored work after cleanup. The [final inventory](scalable_lighting/SPACE.md#allocation-at-owner-review) showed a net gain of 86.73 GiB over the emergency reading.

## What stays open

The [frozen controls](scalable_lighting/entry.json), historical gates, timing misses and prior exceptions keep their original scope. Recovery's results stand at 8/8 against Reflection, 2/8 against Published and 4/8 against Stage 3A. The [Integrated misses](bistro_closeout/performance.md), [Stage 3E results](PHASE_42_STAGE_3E_OWNER_INSPECTION.md), 17 daylight misses, both GI-2 rejections and [pilot exceptions](PHASE_42_ROOM_IRRADIANCE_PILOT_CLOSURE.md) are unchanged. This exercise does not qualify the four frozen 32-light workloads, six independent shadow owners or 3.5/5.0 ms dirty-shadow limits. D0, PERF65-04, OD-11 and Milestone D exit retain their prior dispositions. Phase 43 remains rejected and unpublished. There was no phase transition, promotion, commit, tag, push or publication.
