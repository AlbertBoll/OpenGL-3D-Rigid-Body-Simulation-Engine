# Where a clear sampling plane crossed a wall

[Owner review](../STATIC_LIGHTING_VISIBILITY_OWNER_REVIEW.md) · [Initial support and SH9](SAMPLING.md) · [Fine detail and masks](DETAILS.md) · [Costs and limits](COSTS.md)

The first spatial reconstruction substantially improved some edges and left a fine dotted line on the steps. A ray between two points 0.75 mm above the receiver can be perfectly clear **after both points have passed through another surface**. More samples on that plane can converge to a very precise answer to the wrong question. This affects incident transport and where it may be reused. It is separate from the [point-shadow projection](DIRECT.md) and the [pixel-frequency shading error](EDGES.md).

## Reconstruct the failing paths

![Sponza contact edges before the surface check](../../../logs/pre_editor/static-lighting-visibility/sStepsClose/details.png)

[Crop coordinates and order](../../../logs/pre_editor/static-lighting-visibility/sStepsClose/layout.json) · [Selection](contact_probe.py) · [Per-sample observations](../../../logs/pre_editor/static-lighting-visibility/sLineTest/measurements.json) · [Segment replay](corridor.cpp) · [Results](../../../logs/pre_editor/static-lighting-visibility/sPaths/result.json)

1. Search the whole Stairs resolve. At 79 pixels the 40-byte trial was over 20 display luminance codes above **each** of the reference, approved image and old provider with sample-frequency evaluation. The preceding full RGB trial was also over 20 above the reference. These are selected failures, unsuitable for measuring how often a random screen pixel improves.
2. Cast four rays using the observed sample positions. Check the independently predicted primitive, side and routing against the GPU trace after resolve. Retain the 61 agreeing pixels with a valid indexed answer at the brightest predicted sample. The other 18 remain unassigned. The selected samples lie on 56 floor and five wall primitives counted with repeats. No image coordinate or owner name enters any construction decision.
3. Of 180 taps carrying more than 1% weight, 144 had an obstruction between a point 20 µm above the receiver and the tap. **Zero** showed an obstruction starting 750 µm above the receiver. The short lift itself crossed geometry at 49 of 61 receivers and at one or more contributing taps for 50 of 61.
4. Replay the same 1,024 cosine-weighted directions from the two origins. The median fraction clear to 25 cm rose from .261 near the surface to .737 at the original height. This is a visibility diagnostic only. It does not measure transport along those rays or identify a physically correct brightness.

## Moving the origin and certifying the entire footprint

The [lift check](lift.cpp) finds the original owner along each normal and the nearest competing opaque surface. An unknown owner, a touch, a crossing and a gap within the original solver camera’s near distance are distinct. For a narrow gap try 37.5% of the distance to the obstruction, with a position-dependent FP32 rounding margin. This places the proposal in the nearer portion of the gap with room on both sides. It does not authorize a value. A position which cannot be certified gets no new support.

The [convex volume test](ground.inl) takes each candidate tap and the **whole** part of the receiver which could use it. The footprint includes the range of real sheet heights, the true face and an additional 0.1 µm grazing check. Intersect the convex hull with nearby geometry, including conservative mask envelopes. Exclude the receiving sheet itself. For triangular support try smaller barycentric interiors in order, up to an inset of .05 per edge. A hit outside the retained domain cannot read the new tap. Independent checks then fire actual segments near a corner and at the center, starting both on the face and slightly above it.

| Domain | Opaque crossings on lift | Kept / initial sites | Moved | Previous → checked m² | Test segments |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Sponza panels](../../../logs/pre_editor/static-lighting-visibility/sVolume/result.json) | [34,590](../../../logs/pre_editor/static-lighting-visibility/sLift/summary.json) | 1,028,733 / 1,076,033 | 17,785 | 7,973.60 → 7,947.76 | 16,835,616 |
| [Sponza facets](../../../logs/pre_editor/static-lighting-visibility/sVolumeFacet/result.json) | [2,782](../../../logs/pre_editor/static-lighting-visibility/sLiftFacet/summary.json) | 306,434 / 310,479 | 1,152 | 472.21 → 469.10 | 3,922,728 |
| [Bistro panels](../../../logs/pre_editor/static-lighting-visibility/bVolume/result.json) | [71,208](../../../logs/pre_editor/static-lighting-visibility/bLift/summary.json) | 1,724,900 / 1,821,229 | 39,504 | 9,714.10 → 9,623.58 | 27,809,568 |
| [Bistro facets](../../../logs/pre_editor/static-lighting-visibility/bVolumeFacet/result.json) | [14,141](../../../logs/pre_editor/static-lighting-visibility/bLiftFacet/summary.json) | 431,880 / 446,627 | 7,723 | 1,683.99 → 1,672.98 | 6,417,084 |
| [Temple panels](../../../logs/pre_editor/static-lighting-visibility/tVolume/result.json) | [68,103](../../../logs/pre_editor/static-lighting-visibility/tLift/summary.json) | 2,636,148 / 2,797,930 | 36,435 | 20,281.95 → 19,493.90 | 39,752,592 |
| [Temple facets](../../../logs/pre_editor/static-lighting-visibility/tVolumeFacet/result.json) | [42,487](../../../logs/pre_editor/static-lighting-visibility/tLiftFacet/summary.json) | 2,589,691 / 2,635,564 | 31,984 | 88,297.52 → 88,228.12 | 40,822,992 |

There were no contradictions in those retained segment tests. Areas are summed across oriented construction domains. They can overlap, and large outdoor surfaces can dominate. The numbers neither certify complete visible coverage nor count every dropped level as lost illumination. A receiver outside the independent domain still exposes the original provider, including its defects.

### The filter has a visibility footprint too

A clear triangle can still contain a value mixed with a sample from the other side of an obstacle. [Test every candidate filter donor](contact_stencil.cpp) against every retained footprint which can interpolate its recipient. Exclude a donor if one such test fails. [Recompute widths and noise weights](contact_signal.py) on the reduced graph and use the same path records at unchanged sites. Assert byte identity with the archived FP16 RGB when neither a site nor its neighborhood changed. This can increase noise where only a few independent donors survive.

| Site graph | Panel links retained / original | Facet links retained / original |
| --- | ---: | ---: |
| Sponza | [9,031,558 / 12,953,103](../../../logs/pre_editor/static-lighting-visibility/sEdges/results.json) | [1,249,782 / 2,569,099](../../../logs/pre_editor/static-lighting-visibility/sEdgesFacet/results.json) |
| Bistro | [10,910,580 / 20,838,504](../../../logs/pre_editor/static-lighting-visibility/bEdges/results.json) | [3,488,383 / 4,477,142](../../../logs/pre_editor/static-lighting-visibility/bEdgesFacet/results.json) |
| Temple | [13,399,545 / 29,784,567](../../../logs/pre_editor/static-lighting-visibility/tEdges/results.json) | [17,479,646 / 27,317,036](../../../logs/pre_editor/static-lighting-visibility/tEdgesFacet/results.json) |

Across these six sets, the independent segment test checked 1,354,849 retained donor links with no obstruction. This is a deterministic subsample. Directional response, material evaluation and dark-region appearance still require separate checks.

## Rebuilding Sponza’s partitions

The detail domain had [96,107 additional lift crossings](../../../logs/pre_editor/static-lighting-visibility/sLiftLeaf/summary.json). Counting every shared endpoint as a closed blocker kept only [67.51 of 321.46 m²](../../../logs/pre_editor/static-lighting-visibility/sGroundLeaf/build.log). Opening the ray origin without accounting for grazing paths retained [277.67 m²](../../../logs/pre_editor/static-lighting-visibility/sOpenLeaf/build.log) but failed 35 independent checks. [All 35](../../../logs/pre_editor/static-lighting-visibility/sVolumeLeaf/disagreements.csv) were raised-origin paths. Including the raised interval retained [271.80 m²](../../../logs/pre_editor/static-lighting-visibility/sVolumeLeaf/result.json) with no violations in 4,136,784 segments.

[Reclip the partitions](rescue.cpp) inside the existing physical cut guards. Retest the clipped polygon, then try a centroid at successively smaller heights down to a local rounding limit. If still obstructed, add up to three new cuts along actual obstructions, with maximum tree depth 30. Keep unsupported parts explicit. A retained polygon can have only one visible site. No new bilinear, cross-edge or screen-space blending is involved.

- [Construction](../../../logs/pre_editor/static-lighting-visibility/sRepaired/build.log) recovered 42.27 m², reaching **314.07 m²** before the remaining runtime guard. There are 612,048 active sides and 1,185,548 branch nodes. Of 1,630,738 sites, 1,239,412 retained the old position, 103,708 moved and 287,618 were new. None of 6,034,512 additional test segments hit a blocker.
- The [first independent replay](../../../logs/pre_editor/static-lighting-visibility/sRechecked/build.log) reported 2,603 obstructions. It rounded the ray origin for the segment test as well as for traversal. [Repeating the test](reach_check.cpp) reproduced all 2,603 crossings of the receiver itself with that rounded origin. Use the original barycentric surface point for the segment and keep the FP32 tree decisions for addressing.
- [Second replay](../../../logs/pre_editor/static-lighting-visibility/sReplay2/build.log) returned 2,403,795 results from 2,469,168 queries, exercised 833,786 sites, found no obstruction or wrong plane, and had 7,498 guarded and 57,875 absent results. On the [6,144 held receivers](../../../logs/pre_editor/static-lighting-visibility/sReplay2/result.json), 5,925 returned a result, down from 6,130. Report all 205 losses. The tighter criterion cannot be judged by coverage alone.

## Bistro’s masks and uncharted solids

The flat support test has two blind spots here. It can start on the far side of an intervening surface. The first opaque check also excluded other alpha-tested triangles as potential blockers. A cutout triangle need not block at the exact UV. The conservative test treats its whole footprint as a **possible** obstruction. The actual hemisphere solver retains the alpha texture. These counts are potential link errors, with a separate lower count for definite opaque intersections.

| Independent optical tests | Previous links | Blocked on old plane | Blocked from true surface | With opaque hit | Original covered | With slab only | After new placement |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Masked](../../../logs/pre_editor/static-lighting-visibility/bOptical/summary.json) | 484,171 | 0 | 7,784 | 161 | 306,100 / 325,297 | [300,023](../../../logs/pre_editor/static-lighting-visibility/bHullCut/summary.json) | 310,808 |
| [Solids](../../../logs/pre_editor/static-lighting-visibility/bShape/summary.json) | 77,462 | 3,326 | 4,823 | 1,503 | 73,815 / 73,992 | [69,597](../../../logs/pre_editor/static-lighting-visibility/bHullClosed/summary.json) | 73,542 |

[Clip each obstruction](coverage_volume.cpp) between the receiving face and the outermost effective lift, then project its convex footprint to the local triangle plane. Keep the visible boundary edges within reach of the taps. Starting and ending points must remain on the same clear side of those boundaries. The stored segments use the existing 12 µm overlap test. This projection can reject a genuinely visible edge, including one under a transparent region.

[Repair placement](coverage_repair.cpp) on a side when any earlier position fails the swept test including the original 100 µm camera near range. Use at least 8 µm and six single-precision epsilons times coordinate scale, with an additional placement margin covering the new 1 µm clip. Generate independent optical proposals from the original texture at the original cutoff, using area divided by the squared proposal interval plus twelve. Add a new site when no clear tap reaches the candidate within 24 cm. [Keep exact prior values](coverage_merge.py) only with matching positions and addresses.

| Set | Reused | Moved | Additional | Projected cuts | Verified links | Blocked from true / raised face |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [Masks](../../../logs/pre_editor/static-lighting-visibility/bOptical/results.csv) | 680,320 | 202,735 | 145,939 | 6,045,811 | 493,743 | 0 / 0 |
| [Solids](../../../logs/pre_editor/static-lighting-visibility/bShape/results.csv) | 20,679 | 1,043 | 2,673 | 163,062 | 77,803 | 0 / 0 |

The coverage result is mixed even among masks. The curtains drop from 10,052 to 9,048 covered. Ivy improves from 62,695 to 66,503 and hedges from 232,332 to 234,241. These are independent texture-space eligibility tests on sampled surface points. They do not describe the projected area in any particular camera.

## Two different gaps in a geometrically safe transfer

The first checked package, [sRelit](../../../logs/pre_editor/static-lighting-visibility/sRelit/companion.json), reduced bright contacts substantially. It still had a conspicuous dotted seam. The [complete image test](spikes.py) calls a pixel a bright ridge when it is at least 12 display luma codes brighter than both neighbors on one axis and at least 12 above the reference, with the reference ridge less than three. A strong ridge has at least 36 codes of local contrast. Dark counts use the opposite sign. Borders are excluded. This detects isolated points and narrow lines, including some true registration and sampling differences. It misses broad errors.

| 1920 × 1080 view | Strong ridges, approved → first checked | Bright, all | Dark, all |
| --- | ---: | ---: | ---: |
| [Fountain](../../../logs/pre_editor/static-lighting-visibility/sFinalPeaks/result.json) | 544 → 386 | 2,957 → 2,772 | 9,437 → 9,048 |
| [Aisle](../../../logs/pre_editor/static-lighting-visibility/sAisleFinal/result.json) | 1,335 → 1,167 | 8,320 → 7,971 | 13,779 → 13,788 |
| [Stairs](../../../logs/pre_editor/static-lighting-visibility/sStepsFinal/result.json) | 148 → 39 | 1,077 → 881 | 970 → 1,039 |
| [Gallery](../../../logs/pre_editor/static-lighting-visibility/sGalleryFinal/result.json) | 368 → 235 | 1,559 → 1,336 | 2,444 → 2,308 |
| [Portal](../../../logs/pre_editor/static-lighting-visibility/sPortalFinal/result.json) | 552 → 77 | 2,280 → 1,477 | 1,411 → 1,542 |

![Small dark contacts at the original display transform](../../../logs/pre_editor/static-lighting-visibility/sFocusCases/details.png)

*From left, approved, shared address, first checked High Fidelity and Cycles. Two stair contacts, the Gallery wall joint and the Portal opening. The shared address is an adverse control. The third row shows the seam remaining after the initial visibility repair.*

[Image order and rectangles](../../../logs/pre_editor/static-lighting-visibility/sFocusCases/layout.json) · [Fountain, floor and sun edge](../../../logs/pre_editor/static-lighting-visibility/fountainFinal/details.png) · [Fountain legend](../../../logs/pre_editor/static-lighting-visibility/fountainFinal/layout.json)

### Visibility between samples does not imply similar angular lighting

[Projecting the observed four positions](residual.py) gave consistent final triangle and side evidence at 24 of 39 strong ridges on Stairs, 148 of 235 in Gallery and 55 of 77 in Portal. There are both mixed and missing receivers. Of those 55 in Portal, 36 include at least one unsupported sample and none selects a partition. [The remaining causes](../../../logs/pre_editor/static-lighting-visibility/sRemaining/analysis.json) cannot all be ascribed to a single faulty cell.

At the [selected failures and control points](residual_light.py), I integrated incoming light at the true face with eight sets of 2,048 directions. Across 944 sample positions, [410 had both a valid reference and a checked supplemental answer](../../../logs/pre_editor/static-lighting-visibility/sControlReplay/result.json). On 66, predicted geometric Q exceeded .1 while measured Q was below .01. Of those, 57 came from 14 Gallery partitions. The measured sample is for diagnosis. It is never a placement instruction, a texel or a brightness correction.

A [separate geometric test](../../../logs/pre_editor/static-lighting-visibility/sOpenness/results.json) used 1,024 common cosine directions at both points. The median distance between the old lifted origin and the stored site in these 57 cases is 26.5 mm. No link from 20 µm above the actual point to its site hit an opaque blocker. Yet within **5 mm**, an average 76.86% of the receiver's directions were blocked, against 3.61% at its stored site. In 45 of the cases, the share clear to 25 cm differed by over 25 percentage points in favor of the stored site. Even exact line-of-sight interpolation can transport light too far around a corner.

The [next partitioner](angular_cells.inl) tests 16 deterministic cosine directions within 5 mm at existing sites and at the interior centroid, inset corners and long edge midpoints. It selects an angular change of at least seven counts, bisects the transition and tries a local dividing plane aligned with the evidence. [The first](../../../logs/pre_editor/static-lighting-visibility/sCellEstimate/build.log) and [second](../../../logs/pre_editor/static-lighting-visibility/sCellEstimate2/build.log) strided trials estimated the cost and split depth. The final rule allows four new levels within the existing traversal bound. Require overlap across a new shading cut, a certified incoming footprint and fresh segment checks. Keep old guard bits and vacant branches. The diagnostic rays never scale radiance.

- [Full construction](../../../logs/pre_editor/static-lighting-visibility/sCells/build.log) added 282,619 sites and nodes in 120.45 s. Of 341,899 proposed changes, 3,005 failed the visibility checks. Others failed tests such as geometric extent and separation. [The topology check](angular_check.py) preserves every original split and site in order. The [independent replay](../../../logs/pre_editor/static-lighting-visibility/sCellCheck/build.log) found no blocked or off-plane accepted segment over 2,469,168 queries. The same 5,925 of 6,144 independent positions had support, 191 from a new site.
- [Fifty-one of the 57 diagnostic outliers](../../../logs/pre_editor/static-lighting-visibility/sCellTargets/results.json) now select a new site. In the [second geometric check](../../../logs/pre_editor/static-lighting-visibility/sCellAngles/result.json) the mean absolute difference in 5 mm obstruction fell from .7366 to .1086 in that group and .1912 to .1230 for the other 101 comparable partition samples. These are angular measurements. They cannot predict the intensity of the surviving directions.
- [Repacking](angular_pack.py) preserves every earlier packed directional row, allows the child planes to share exact bit patterns and reindexes the original side directory. It adds 12,635,544 bytes. The reference set remains independent of the full geometry solve.

### What a rejected triangle actually costs

Positions without a new answer are deliberately identified. For a complete original GELM, the primary shader can still use the original chart. [An explicit accounting](gaps.py) uses its full base-level answer wherever applicable. This CPU comparison uses the geometric normal, omits material response and cannot reproduce a hardware footprint or a blended provider. The rendered comparison remains decisive.

| Sponza | Earlier answer lost | Earlier MAE on those | GELM MAE on those | All usable, GELM | Earlier with misses | First checked with misses |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Panels | 316 | .04709 | .11377 | .03446 | .01500 | .01818 |
| Facets | 312 | .06466 | .07256 | .04130 | .02449 | .02476 |
| Partitions | 203 | .03718 | .05357 | .04754 | .02020 | .01987 |

[Replay data](../../../logs/pre_editor/static-lighting-visibility/sGapBaseline/result.json) · [Held answers and per-domain flags](../../../logs/pre_editor/static-lighting-visibility/sHeldFinal/score.json). All three sets had complete base values on this test. The common-answer comparisons alone understated the cost of retiring the old interpolation.

[An alternate construction](islands.cpp) looks only at interpolation triangles discarded by the volume test. It tries an independent close sample at the centroid. Test the complete triangle, the near clip and the original barycentric guard, then try four interior children if necessary. Reject a single constant spanning over 12 cm from the center. Round child coordinates to their file precision **before** testing all boundaries. The [writer](island_layout.py) retains every certified entry, bin and weight, places new entries last in the parent's existing fine mask, and uses three private vertices with the same solved value. This costs extra space and can leave a visible step between cells. A fully absent sheet stays absent.

| Scene | Panel proposals kept | Recovered m² | Facet proposals kept | Recovered m² |
| --- | ---: | ---: | ---: | ---: |
| Sponza | [46,828](../../../logs/pre_editor/static-lighting-visibility/sIsles/results.json) | 14.283 | [4,959](../../../logs/pre_editor/static-lighting-visibility/sIslesFacet/results.json) | 2.299 |
| Bistro | [69,016](../../../logs/pre_editor/static-lighting-visibility/bIsles/results.json) | 53.457 | [18,568](../../../logs/pre_editor/static-lighting-visibility/bIslesFacet/results.json) | 6.087 |
| Temple | [106,545](../../../logs/pre_editor/static-lighting-visibility/tIsles/results.json) | 142.803 | [29,339](../../../logs/pre_editor/static-lighting-visibility/tIslesFacet/results.json) | 25.401 |

These are proposals before the last directory test. [The Sponza reindex](../../../logs/pre_editor/static-lighting-visibility/sInset2/result.json) dropped 77 of 51,787 and tested the remainder at 12,279 valid independent positions. All previous answers retained their triplet and weights. Another 142 panel and 130 facet positions became answerable. Even a perfect estimate on these new cells would leave 174 and 183 positions dependent on their older provider. The [independent rays](../../../logs/pre_editor/static-lighting-visibility/sIslandRays/build.log) tested all 272 newly served positions. Both the actual and slightly lifted face point could see both the proposed site and its 1 µm near endpoint in all 1,088 tests. These tests use the placement scene and its full obstacle set.

## What reached the actual Sponza image

The [same selected samples](../../../logs/pre_editor/static-lighting-visibility/sCombined/result.json) separate the two changes. Splitting on nearby obstruction reduced the 66 excessive answers to 15 and mean absolute error on the 410 previously supported positions from .03310 to .00974. Error on the 344 remaining control positions fell from .00606 to .00490. Filling the certified gaps added **one** answer in this particular sample. It did not fix the worst residual of .251. Measure recovery on independent surfaces, where newly served regions are better represented, and retain the difficult examples below.

![Detail at native scale, approved, first checked, refined and matched reference](../../../logs/pre_editor/static-lighting-visibility/sRidgeReport/details.png)

[Two locations and input hashes](../../../logs/pre_editor/static-lighting-visibility/sRidgeReport/layout.json). Left to right, approved Standard, High Fidelity before splitting and recovering, both changes in High Fidelity, Cycles. Look near the pillar base. The second change moves individual bright fragments and improves the horizontal join. It does very little to the frame average.

| 1920 × 1080 | HDR MAE, approved → first → revised | Strong bright features | Strong dark features | Revised gains / losses vs first |
| --- | --- | --- | --- | ---: |
| [Fountain](../../../logs/pre_editor/static-lighting-visibility/atlasFountainNew/metrics.json) | .011698 → .011345 → .011345 | 544 → 386 → 386 | 1,624 → 1,258 → 1,254 | [62 / 33](../../../logs/pre_editor/static-lighting-visibility/sPairedFountain/result.json) |
| [Aisle](../../../logs/pre_editor/static-lighting-visibility/atlasAisleNew/metrics.json) | .013138 → .013016 → .013016 | 1,335 → 1,167 → 1,166 | 1,597 → 1,593 → 1,591 | [15 / 7](../../../logs/pre_editor/static-lighting-visibility/sPairedAisle/result.json) |
| [Gallery](../../../logs/pre_editor/static-lighting-visibility/atlasGalleryNew/metrics.json) | .003522 → .003351 → .003350 | 368 → 235 → 201 | 535 → 404 → 401 | [102 / 51](../../../logs/pre_editor/static-lighting-visibility/sPairedGallery/result.json) |
| [Stairs](../../../logs/pre_editor/static-lighting-visibility/atlasStairNew/metrics.json) | .000410 → .000356 → .000356 | 148 → 39 → 39 | 0 → 0 → 0 | [1 / 0](../../../logs/pre_editor/static-lighting-visibility/sPairedStair/result.json) |
| [Portal](../../../logs/pre_editor/static-lighting-visibility/atlasPortalNew/metrics.json) | .000959 → .000875 → .000876 | 552 → 77 → 76 | 10 → 10 → 10 | [7 / 1](../../../logs/pre_editor/static-lighting-visibility/sPairedPortal/result.json) |

The [screen test](ridge_pairs.py) counts pixels, including real fine material or visibility differences. It asks for a peak or trough of at least 36 display Y codes above or below **both** immediate neighbors on one axis, a response below three in Cycles and an error of at least 12 in that direction. Gains and losses count absolute display Y error changes over 12 anywhere. In Gallery the revised result removed 34 strong bright peaks without creating another. At the more sensitive 12-code threshold Stairs dark troughs **increased** from 970 to 1,038. A view with strong contact improvement can still lose ground elsewhere. At Portal the earlier per-sample trial scored .000858 overall but .000131 along the jamb versus .000075 now. The changes do not establish uniformly better lighting.

### Recovery outside the old map

The [field tables](FIELD.md#recovery-on-independent-surfaces) compare all complete GELM probes **and** measure all recoveries separately. The first surface subdivision could answer the latter positions but often crossed a wall. The first volume check rejected them.

| Newly addressed positions | Count | Early → revised MAE | Early → revised worst | Improved / worse by >.0001 |
| --- | ---: | --- | --- | ---: |
| Sponza panels | 142 | .03056 → .01601 | 1.730 → .172 | 63 / 72 |
| Sponza facets | 130 | .04134 → .01677 | 1.688 → .180 | 67 / 62 |
| Bistro panels | 92 | .06815 → .00716 | 1.215 → .067 | 51 / 36 |
| Bistro facets | 104 | .07633 → .01234 | 2.311 → .074 | 48 / 54 |
| Temple panels | 85 paired of 86 | .03360 → .01314 | .833 → .097 | 42 / 39 |
| Temple facets | 102 | .04502 → .01626 | 1.098 → .241 | 62 / 37 |

These data favor recovery for its effect on high errors. On two groups, **more positions lost than gained** at the small threshold. A single estimate across a narrow region cannot match every gradient. The early estimate still wins on some whole sets if the revised method must use the old map on misses. For example, on the 1,774 complete Bistro panel probes the early Y error is .01436 versus .01687 with recovery. This is why I kept the other variants and measured the complete rendered results as well.

[Bistro directory test](../../../logs/pre_editor/static-lighting-visibility/bInset/result.json) · [Independent visibility replay](../../../logs/pre_editor/static-lighting-visibility/bIslandRays/proof.json) · [Bistro recovered answers](../../../logs/pre_editor/static-lighting-visibility/bGapTest/result.json)

The new Bistro directory retained 87,581 of 87,584 proposals. It added 17,977,416 bytes. The 196 newly served positions passed all 784 ray checks. Of these, 126 lack a complete base value. In the 41 positions where the original lift crossed another surface, error fell from .21655 to .00242 on 26 panel points and .41896 to .00985 on 15 facet points. The held paths are finite samples. These are strong local gains, with no assumption that the image improves by the same percentage.

[Temple directory test](../../../logs/pre_editor/static-lighting-visibility/tInset/result.json) · [Independent visibility replay](../../../logs/pre_editor/static-lighting-visibility/tIslandRays/proof.json) · [Temple recovered answers](../../../logs/pre_editor/static-lighting-visibility/tGapTest/result.json)

Sun Temple retained 133,243 of 135,884 proposals and added 27,434,076 bytes. I checked 188 new answers with 752 rays. At the 20 newly addressed panel points with a surface between the face and the old lift, the error of the earlier reconstruction fell from .05292 to .00900. On the 33 such facets it fell from .09366 to .01928. The 95th percentile on that last subset is still worse than falling back to GELM there, .12286 versus .09384.

The [eight additional independent repeats](FIELD.md#sensitivity-to-the-temple-reference) help separate reconstruction changes from noise. On comparable Temple facets the revised estimate beats the first adaptive one on every repeat. Its error against the combined reference falls from .01406 to .01170. Panel results are mixed, .01771 before and .01788 after, and the advantage changes sign across repeats. Relative to GELM both domains improve on every repeat. This leaves open which estimate a particular visible panel needs.

[Back to the review](../STATIC_LIGHTING_VISIBILITY_OWNER_REVIEW.md)
