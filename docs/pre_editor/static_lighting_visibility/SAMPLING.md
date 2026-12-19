# Surface support, placement and reconstruction

[Owner review](../STATIC_LIGHTING_VISIBILITY_OWNER_REVIEW.md) · [Native comparisons](index.html) · [Point shadows](DIRECT.md) · [Evidence guide](README.md)

**A receiver should interpolate only from places it can see on its own side of the surface.** This study changes the spatial support of the solve while preserving the offline integrator, original model triangles, textures, authored lighting, tangent frame, AO and ordinary material evaluation. It also separates the choice of support from the choice of directional encoding. The original [transport diagnosis](../LIGHTING_REPRESENTATION_TRANSPORT_OWNER_REVIEW.md), [literature](../lighting_transport/LITERATURE.md), [failed trials](../lighting_transport/EVIDENCE.md) and local reference library informed the experiments.

## Why a finer atlas is insufficient by itself

Two points can be close in chart coordinates yet separated by a wall. A lightmap coefficient can be accurately encoded and still be a sample of the wrong side. The earlier diagnosis found 27 consecutive rear-wall witnesses whose chosen support was wholly obstructed. A chart split could choose one edge, but could not create independent samples in each missing compartment.

I tested four regular lattice pitches against the **same held-out points**. For this comparison a bilinear footprint is eligible when the full square stays in the connected receiver and no blocker cuts its interior or boundary on the offset plane. A centered or padded chart, a split-cell lookup or an adaptive layout may cover additional sites. This is a deliberately strict test of a plain four-corner gather. It does not measure a theoretical upper bound on lightmaps.

| Receiver set | 4 / m | 8 / m | 16 / m | 32 / m | Unique new path-traced corners across all four |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Sponza](../../../logs/pre_editor/static-lighting-visibility/sUniform/plan.json) | 2,223 | 2,544 | 3,078 | 3,762 | 38,038 |
| [Bistro](../../../logs/pre_editor/static-lighting-visibility/bUniform/plan.json) | 1,516 | 1,953 | 2,586 | 3,423 | 31,589 |
| [Sun Temple, paired pilot](../../../logs/pre_editor/static-lighting-visibility/tUniform/plan.json) | 1,858 | 2,594 | 3,501 | 4,394 | 40,730 |

Each denominator is 6,144, with equal counts by area, by small triangle and near contacts. These are **test populations**, never whole-scene coverage. The Temple pilot uses the earlier trial surfaces to preserve its original comparison. All four scales share a local integer lattice. Only needed corners are traced. [Lattice construction](uniform.py) and [square visibility](rectangle.cpp) are independent of the prototype's triangle lookup. The grid study is an offline reconstruction comparison. The supplied engine images are actual OpenGL draws of the baseline and the surface prototypes.

## Geometry before radiance

1. **Recover the source.** [Survey](survey.py) exports the evaluated world triangles and identifies each mapped primitive using its original draw record. Reflection in a model transform reverses orientation. The bake input closure, counts and actual GELM must match. [Chart census](charts.py) decodes both sparse generations. The original chart is a control and recovery path.
2. **Separate oriented surfaces.** [Domains](domains.cpp) welds edge positions on a 10 μm grid inside a draw, respects connectivity and side, and checks planarity. A fitted local frame minimizes wasted rectangle area. Intersect geometry with the sampling plane 0.75 mm above the receiver. These cuts partition the domain independently of material UVs and GPU tessellation.
3. **Place samples.** [Panel construction](mesh.py) targets connected sheets with at least two faces, area ≥ .012 m² and sufficient planar fill. A staggered interior lattice, perimeter knots, extra rows on both sides of contacts and constrained Delaunay subdivision resolve corners. Sponza and Bistro use six interior intervals per metre and 8 cm contact spacing. The Temple pilot used four and 10 cm. The general [single-facet extension](facets.py) makes the pitch scale with facet size and places matching border subdivisions by edge length. Neither method changes visible geometry. These are prototype settings for measuring spatial tradeoffs, not production content rules.
4. **Give both sides their own samples.** A constraint splits the fan of incident faces into sectors. Identical interpolation coordinates can refer to different sampling positions in different sectors. [Support construction](support.cpp) keeps boundary samples just inside their own wedges, up to 4 mm, and checks several sight lines. A failure triggers a separate inward tap or removal. Passing these initial witnesses alone proved insufficient.
5. **Test the whole footprint.** [Certification](certify.cpp) clips every potential blocker against the convex region swept by rays from the triangle to each tap. For near-coplanar taps it tests the plane intersection conservatively. It tries progressively smaller interiors at barycentric margins 0, .00001, .0001, .001, .01 and .05 before refusing the triangle. [Visibility envelope](bounds.py) includes masked and transparent triangles as potential barriers for support. The path tracer and rasterizer still use authored opacity. The conservative envelope may leave usable areas out.
6. **Separate filtering from interpolation.** [Directed stencils](stencil.cpp) accept an adjacent site only when it is visible from *every* retained footprint that can use the destination vertex. A one-pass [estimator](reconstruct.py) weights neighbors using local separation and the difference in estimated energy relative to path dispersion. All signed coefficients receive the same weights. A zero-energy sample stays zero. No iteration propagates a neighbor around an occluder.
7. **Resolve in surface space.** A side bit and prefix count select the independent plane. The [fragment lookup](receiver.glsl) projects the covered MSAA centroid, finds the containing small triangle, tests the exact trim level, and interpolates signed coefficients. Clamping happens after reconstruction. The visible-side material normal, broad reflection direction where already used, material weights, AO and direct shading remain on the existing path. Misses retain the prior chart or provider. This can leave prior defects visible.

### Measured coverage of the geometric construction

Both sides of a two-sided receiver count independently. Area refers to solved geometry in metres squared. It is not a fraction of screen pixels or a claim that every surface received lighting. The two check columns count replayed and separately seeded receiver witnesses **after** removal and trimming. All six retained sets recorded zero blocked links in these checks. This finite-precision evidence applies to the represented offset planes. It cannot guarantee visibility for arbitrary topology, sub-tolerance contacts or unrelated reflection rays.

| Set | Built / eligible | Accepted area | Sample sites | Replayed | Fresh |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Sponza panels](../../../logs/pre_editor/static-lighting-visibility/sOuterCert/cert.csv) | 10,117 / 10,119 | 7,973.60 | 1,076,033 | 2,901,877 | 1,452,242 |
| [Bistro panels](../../../logs/pre_editor/static-lighting-visibility/bOuterCert/cert.csv) | 14,658 / 14,661 | 9,714.10 | 1,821,229 | 4,817,912 | 2,411,608 |
| [Temple panels](../../../logs/pre_editor/static-lighting-visibility/tOuterCert/cert.csv) | 36,929 / 36,975 | 20,281.95 | 2,797,930 | 6,986,004 | 3,496,567 |
| [Sponza facets](../../../logs/pre_editor/static-lighting-visibility/sFacetCert/cert.csv) | 16,031 / 16,031 | 472.21 | 310,479 | 663,228 | 331,666 |
| [Bistro facets](../../../logs/pre_editor/static-lighting-visibility/bFacetCert/cert.csv) | 7,696 / 7,699 | 1,683.99 | 446,627 | 1,098,908 | 549,755 |
| [Temple facets](../../../logs/pre_editor/static-lighting-visibility/tFacetCert/cert.csv) | 64,656 / 64,663 | 88,297.52 | 2,635,564 | 6,851,915 | 3,427,799 |

Geometry losses precede these counts. Inversions or area disagreements reject the affected domains. The [Temple panel ledger](../../../logs/pre_editor/static-lighting-visibility/tOuter/rec.json) lists 46 such cases. Thin, tiny, nonplanar groups and missing draw mappings can still fall outside this scheme. One [Temple held-out query](../../../logs/pre_editor/static-lighting-visibility/tOuterHold/plan.json) missed its exact source primitive by approximately 1.28 μm under a 12 μm triangulation tolerance. It is excluded from paired comparisons. The fragment lookup requires the owning primitive.

The solver sees 3,747,018 Sponza triangles, 2,832,120 Bistro triangles and 606,376 Temple triangles. The sidecar can address the existing 401, 127 and 1,040 static draw mappings, respectively. In Bistro that is only 260,277 source triangles. A new valid side on an existing draw is different from adding a previously unbound draw. No missing draw has been counted as coverage. Broad exterior rock surfaces account for most Temple facet area. See [receiver eligibility by view](../../../logs/pre_editor/static-lighting-visibility/templeReach/temple.json).

## A failure visible in the rendered wall

![Approved wall and floor, first placement, revised support and Cycles](../../../logs/pre_editor/static-lighting-visibility/wallC/details.png)

*From left to right, approved baseline, first adaptive layout, perimeter layout, Cycles. Both middle columns use the point-shadow correction. Compare the diagonal stripe in the masonry above the fire. [Native crop record](../../../logs/pre_editor/static-lighting-visibility/wallC/layout.json).*

In the first layout, preserving the mesh triangulation forced a long diagonal through an otherwise continuous plane. There were 55 rear-wall interpolation triangles with an edge over one metre. The longest was 3.456 m. Keeping only the **physical perimeter** and occluder cuts brought that longest edge down to .284 m with no such long faces. This is a topology change. Brightness, albedo, exposure and normals were unchanged. [Edge lengths](../../../logs/pre_editor/static-lighting-visibility/diagonal1/lengths.json) · [Pixel measurements](../../../logs/pre_editor/static-lighting-visibility/tSourceMetricsC/metrics.json)

The initial pilot solved 524,288 sites. Only complete sheets were used. Of the revised pilot's 505,597 sites, 465,559 had matching scene, sheet, position and orientation. Just 40,038 new samples were needed for this comparison. [Reuse map](../../../logs/pre_editor/static-lighting-visibility/tNew/plan.json) and [composition](../../../logs/pre_editor/static-lighting-visibility/tMixC/composition.json) record the work. The revised layout retained 342 of the original 343 sheets, so coverage is measured again.

| Initial Temple comparison | Same-support mean absolute error in incident Y | Source rear post-material Y MAE | Source full Y MAE |
| --- | ---: | ---: | ---: |
| Approved delivery | .108776 | .022071 | .013763 |
| Corrected projection alone | unchanged | .022071 | .013228 |
| First layout with certified filtering | .020617 | .002857 | .012964 |
| Re-solve high-concentration sites | .020311 | .002760 | .012986 |
| Revised perimeter and filtering | .018459 | .002674 | .012967 |

The [paired comparison](../../../logs/pre_editor/static-lighting-visibility/tModelC2/result.json) uses 6,136 common points. Eight misses are retained. The full-frame metric would almost tie the two layouts despite the objectionable diagonal. The first camera test also reduced [Contact](../../../logs/pre_editor/static-lighting-visibility/tContactMetricsB/metrics.json) Y MAE from .031643 to .025915, but changed [Grazing](../../../logs/pre_editor/static-lighting-visibility/tGrazingMetricsB/metrics.json) much less, from .052595 to .052118.

### Separating noise, encoding and physical visibility

- [Offline solve](solve.py) calls the existing [hemisphere camera and projection](../../../tools/directional_lightmap/angular.py), 2,048 directions per site, six bounces. The normal direction is anchored to a direct cosine integral of those same paths. Each solve block records its sample range, seconds, summary and SHA-256. Reusing a block requires source, input closure, site and record checks.
- [Independent tests](validation.py) choose surface points by geometry before looking at rendered results. Each panel or facet set contains 2,048 area-weighted, 2,048 triangle-uniform and 2,048 contact draws, plus 2,048 repeated sites for noise calibration. Three different seeds give the comparison mean. [Error estimates](estimate.py) include bias, tails and cross-seed second moments. The dispersion statistic is a proxy for this stratified camera, not an IID confidence interval.
- [Extra-ray test](../../../logs/pre_editor/static-lighting-visibility/tRep/record.json) resampled 18,085 high-concentration pilot sites with three independent seeds. Selected original mean Y .14959 fell to .10650. Replacing only those selected values moved the [all-points bias](../../../logs/pre_editor/static-lighting-visibility/tModelB/result.json) from −.000525 to −.002181. Selection based on an unusually bright first draw creates bias even when the second sample is independent. Avoid deploying that policy.
- The [angular check](angular_probe.py) records direct cosine sums at 0°, ±20°, ±45° and ±75° on identical incident paths. [Band and precision comparisons](angular_error.py) separate normal-only color, compact SH9, signed RGB SH9, half rounding and the next nonzero cosine band. No angular model can recover radiance that was lost to the wrong spatial side. A cosine-convolved field cannot reproduce narrow reflected structure.
- [Post-material controls](lobes.py) isolate the diffuse substitution while preserving prior chart presence, sky selection, reflection crossover and multi-scatter on the tested local-provider path. The paired beauty frames remain the decision evidence. The raw energy, primitive, material and indirect views are diagnostics only.

## Storage and replacement

[Packed data](pack.py) uses a separate read-only OpenGL storage buffer, retaining both GELM generations. Coefficients cost 56 bytes per RGB SH9 site or 24 per compact site. Positions, faces, per-side routing, bins, the original lighting and transient generation overlap must be added. [Disjoint union](join.py) cannot assign the same side twice.

[Second index](grid.cpp) uses local 16-bit vertex and triangle references and a coarse grid. Each list entry carries a conservative 4 × 4 coverage mask. It skips impossible candidates but keeps the original containment test and three exact coefficient reads. The [optimized shader](grid_shader.py) can omit superseded atlas reads while preserving the original exterior decision. A domain too large for the encoding must use the wide layout or be split without altering support. Do not truncate it. The [paired index test](../../../logs/pre_editor/static-lighting-visibility/tGridProof2/result.json) found identical triangles and weights on all 6,144 queries including the misses. The [range checker](grid_guard.inl) rejected all [16 malformed controls](../../../logs/pre_editor/static-lighting-visibility/caseProof/run.log).

[Private admission and recovery](trial.inl) require known current pressure, managed allocation accounting, sufficient block size and real device headroom for the incoming store and one transient copy above a one-eighth reserve. Existing stores are already counted. Reservation precedes allocation. Failure retains the incumbent. A successful upload is checked by GPU readback, kept provisional for a rendered observation, then accepted or rolled back. Retirement drains actual outstanding reads. This deliberately synchronous diagnostic route is expensive. It does not implement asynchronous production publishing, cancellation, context-loss restoration or regional editing.

## When one incident path dominates

The separate [Sun Temple facet inspection](../../../logs/pre_editor/static-lighting-visibility/tFacetStudy/record.json) gives a warning about interpreting even a three-seed control. Mean Y over exactly 6,144 unseen locations is .09219, .09132 and .12635. At index 2,856 the three estimates are .18571, .20659 and **208.72186**. Of the last total, 208.50813 came from one of 2,048 directions. This is in the held reference itself, before any geometric reuse, compression or carrier evaluation. Keep all three observations. The effect on absolute scores can be large even when the order of two predictions is stable.

[Uniform repeat control](held_precision.py) uses the nearer physical surface, preserving equal repetition counts at every usable held-out location. It randomizes the ordering of eight sets of 2,048 paths. The primary result uses their arithmetic mean. The two halves and median show sensitivity. Regrouping rays cannot guarantee statistical independence within a Cycles sequence. For any scalar reference the change in absolute error between predictions A and B is bounded by |A − B|. The maximum change to a *mean paired difference* from altering any one reference is therefore at most twice the largest prediction gap divided by the number compared. I report this bound with the independent scores.

[The separate site policy](convergence.py) tests a narrower intervention than the unsuccessful general replacement experiment. Group only usable, distinct solved positions by construction domain and solve generation. A broad pilot flags paths contributing more than half the estimated integral and more than the 95th percentile of positive complete estimates. It selected seven sites in [Sponza](../../../logs/pre_editor/static-lighting-visibility/sVariance2/plan.json) and none in [Bistro](../../../logs/pre_editor/static-lighting-visibility/bVariance/plan.json). In a dim, reflective domain a strong but ordinary bounce can meet both conditions. The narrower rule requires the path alone to exceed the largest remainder in the domain after removing the brightest path at **every** position. This subtraction is for selection only.

For peak contribution P and positive percentile Q, solve a total of 64 × ceil(P / Q) batches including the original. This bounds the original observation’s share by Q / 64. It does not cap any radiance or stop in response to a later bright sample. Keep all original and additional paths at equal weight, with separate groups for new positions and the old origins. Compare with 64 further batches reserved for assessment, including controls at the next 32 largest unselected peaks and 32 random points. Carry each estimate to all uses of its identical origin. This still has a selection effect. The signed change in the domain mean and independent control errors matter alongside the selected-site improvement.

### What was actually bright

I [replayed the original 128-site tiles](rare_paths.py), preserving pixel order, generator position, seed and the streamed Cycles camera. Two intervention runs remove each class of light. Another run restores the original inputs. A [multilayer replay](rare_components.py) separates the color-weighted passes, with no emitter edits. All 2,048 RGB values for each of 13 Temple and eight Sponza receivers were identical to the corresponding replay with just Combined enabled. The 30 stored floats per chosen site also matched the original solve exactly.

| Batch and index | One path Q | No sun | Dominant weighted contribution |
| --- | ---: | ---: | --- |
| Temple held 11,048 | 208.50813 | .00001 | Glossy direct 208.50813 |
| Temple panel 1,831,057 | 175.16437 | <.00001 | Glossy direct 175.16437 |
| Temple facet 782,184 | 258.41485 | .00001 | Glossy direct 258.41485 |
| Temple facet 803,370 | 131.81438 | <.00001 | Glossy indirect 112.64611 and diffuse indirect 19.16826 |
| Temple held 306 | .90657 | .90657 | Environment .90657 |
| Sponza panel 891,196 | 4.71192 | .00345 | Glossy direct 4.71192 |
| Sponza original partition 1,240,899 | 136.48508 | <.00001 | Glossy direct 136.48508 |
| Sponza original partition 823,065 | .24007 | .24007 | Environment .24007 |

[Temple interventions](../../../logs/pre_editor/static-lighting-visibility/tReplayed/results.json) · [Temple passes](../../../logs/pre_editor/static-lighting-visibility/tLobes/results.json) · [Sponza interventions](../../../logs/pre_editor/static-lighting-visibility/sReplayed/results.json) · [Sponza passes](../../../logs/pre_editor/static-lighting-visibility/sLobes/results.json)

Glossy direct here refers to sunlight at the **first hit of the hemisphere ray**. It is incident indirect light for the surface being baked. Seven of the eight inspected Temple peaks over 80 were nearly all first-hit glossy. The other required more transport. Removing the twelve points preserved all eight contributions. The retained geometric hit can include a transparent back face. The material passes are better evidence than assuming an ideal mirror based on that geometric normal. Removing a light can also change sampling probabilities.

Index 11,048 is 2,856 in the second 8,192-point group. At this point [32 new batches](../../../logs/pre_editor/static-lighting-visibility/tRareResult/result.json) averaged .20161 with standard deviation .01609 and range .16388–.23395. Other sites **repeat** strong reflections. Panel 1,366,391 reached 155.92 in a repeat. Directly dropping large samples would discard real events.

On the reusable part of the [Temple layout](../../../logs/pre_editor/static-lighting-visibility/tVariance2/plan.json), the broader rule flags 14,432 of 2,557,707 facet sites. Their selected paths account for 3.62% of the entire measured signal. The stricter rule keeps 31 for extra sampling, accounting for .51%. It also selects 12 panel sites. [Sponza](../../../logs/pre_editor/static-lighting-visibility/sVariance3/plan.json) selects one panel and three partition sites. The most extreme original address need not be active in the revised layout. These tests cannot establish convergence in every unselected location.

## Testing the next band without clamping a highlight

The [first Temple refinement](../../../logs/pre_editor/static-lighting-visibility/tRefined/results.json) revisited only the 12 most extreme active panel sites and 31 facet sites. Each estimate improved against its new 64-batch comparison. Mean absolute differences in Y fell from 72.94 to .585 and 43.40 to .034 respectively. The single largest corrected panel estimate is still 7.07. The aggregate estimate over all sites in each domain fell by .145% and .512% respectively. Those percentages weight sites equally. They are neither surface integrals nor predictions of displayed brightness.

I tested the next 32 strongest remaining sites in each group. The mean absolute differences from a fresh evaluation were 2.85 and 2.39, versus .0091 and .0121 at random controls. This indicated residual error, although selecting on the largest observations inevitably gives an upward bias. Some of the re-evaluated panels were genuinely bright.

[The second policy](strata.py) retains the original refinements. In the remainder, test contributions above three times the 95th percentile of positive site estimates in the same population that also supply more than half their site's total. This is an experimental allocation of extra paths, **never** a limit on the resulting light. The multiplier isolates a smaller group than the broad pilot and was chosen after inspecting the preceding disagreement. It has no privileged physical meaning. I used the same number-of-batches rule as before, a separate permutation and fresh independent comparisons. The earlier control draws did not become lighting data.

| Family | Additional sites | Additional batches | Separate test batches |
| --- | ---: | ---: | ---: |
| [Reusable panels and facets](../../../logs/pre_editor/static-lighting-visibility/tBandPlan/plan.json) | 7 + 275 | 78,310 | 26,240 |
| [Repositioned sites](../../../logs/pre_editor/static-lighting-visibility/tNearBandPlan/plan.json) | 1 + 8 | 2,551 | 8,768 |
| [Recovered triangles](../../../logs/pre_editor/static-lighting-visibility/tIsleBandPlan/plan.json) | 2 | 1,470 | 4,224 |

Each batch contains 2,048 paths. The first two rows exclude sites already treated by the stricter original rule. The last population has no previous refinement. The plan pins the separate planner and the shared convergence reader, which computes averages for training and assessment from disjoint indices. [The held receiver tables](FIELD.md) remain independent of this choice.

Against the fresh controls, all 293 second-band sites improved individually in Y. This is a selection on high observed values. The control results and changes in the sums matter as much as the count of improvements.

| Selected sites | Original → updated MAE | Mean of revised estimate / separate reference | Change in domain sum |
| --- | ---: | ---: | ---: |
| [Existing panels](../../../logs/pre_editor/static-lighting-visibility/tBand/results.json) | 4.94223 → .68127 | 2.75834 / 2.11401 | −.005% |
| [Existing facets](../../../logs/pre_editor/static-lighting-visibility/tBand/results.json) | 1.34560 → .02341 | .25468 / .25089 | −.141% |
| [Moved panel](../../../logs/pre_editor/static-lighting-visibility/tNearBand/results.json) | 2.88971 → .00557 | .22587 / .22030 | −.060% |
| [Moved facets](../../../logs/pre_editor/static-lighting-visibility/tNearBand/results.json) | .94644 → .01970 | .21022 / .20278 | −.291% |
| [Recovered](../../../logs/pre_editor/static-lighting-visibility/tIsleBand/results.json) | 8.34583 → .01132 | .60424 / .59292 | −.069% |

On the moved points, the original stricter rule independently [revisited two extremes](../../../logs/pre_editor/static-lighting-visibility/tNewRefined/results.json). On 36,435 moved panel origins, a **single** value just over 154 at 2,048 paths accounts for a 3.21% reduction across that population when updated to .339. Its separate estimate is .217. There is no corresponding global light adjustment. Updating the single selected moved facet reduced the total on the 31,984 moved facets by .858%.

The 32 next highest unselected controls still show MAE 2.32 and 1.13 on the reusable panels and facets, compared with .030 and .018 at random controls. I retained the added batches given their strong agreement with separate estimates. **The trial is still biased and incompletely converged.** This is a practical way of studying sensitivity to rare paths in an existing solve. Before broad deployment, use a separate pilot for deciding where to allocate paths, or reduce variance in the solver itself. Preserve all real energy-changing events.
