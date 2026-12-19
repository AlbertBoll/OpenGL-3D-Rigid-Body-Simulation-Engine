# Point shadows at close range

[Owner review](../STATIC_LIGHTING_VISIBILITY_OWNER_REVIEW.md) · [Inspect Source](index.html#Source/floor) · [Passage floor, lower row](../../../logs/pre_editor/static-lighting-visibility/points2/details.png)

**The shadow disappears before it reaches the receiver shader.** A point shadow face clipped the light-facing surface of the bowl. The opposite surface was correctly culled for this opaque single-sided caster. Several filtered rays could reach the floor through the resulting hole. Better indirect illumination alone cannot restore this shadow.

![Two rows of floor detail comparing the original, adjusted clipping and matched Cycles](../../../logs/pre_editor/static-lighting-visibility/points2/details.png)

*Source above, Passage below. From left to right, approved delivery, the point projection change alone and the existing Cycles reference. [Crop coordinates and hashes](../../../logs/pre_editor/static-lighting-visibility/points2/layout.json). The far edge and the extent of the pool are the useful evidence. The coals, surface response and remaining indirect error have separate causes.*

## What the caster is

I used the [previous ray diagnosis](../lighting_transport/EVIDENCE.md) to identify the failure, then [checked all twelve points](clearance.py) against the scene geometry. Only two own shadow cubes. Their nearest surfaces belong to the fire fixtures themselves. Both point sources are **outside the closed solid**. A light above an open bowl can lie inside its bounding box. That does not put it inside the material.

| Observation | pointLight3 | pointLight6 |
| --- | ---: | ---: |
| Nearest actual surface, m | 0.04663 | 0.05424 |
| Directions hitting the fixture, of 8,192 | 3,459 | 3,193 |
| Back first / odd intersections | 0 / 0 | 0 / 0 |
| First fronts lost by the 0.10 m clip | 2,076 | 1,704 |
| Lowest major-axis clearance bound among all triangle boxes, m | 0.0360484 | 0.0491147 |
| Plane actually submitted, m | 0.0358233 | 0.00012419 |
| Triangle boxes potentially cut before / after | 9 / 0 | 22 / 0 |

[Fixture winding, welded edges, materials and rays](../../../logs/pre_editor/static-lighting-visibility/clearance1.json) · [All 606,376 scene triangles, analytic cases and random sweep](../../../logs/pre_editor/static-lighting-visibility/projectionTests2/results.json) · [Runtime planes](../../../logs/pre_editor/static-lighting-visibility/cubeSource/face-planes.csv)

The distance to the surface uses Euclidean length. Projection clipping uses the dominant absolute axis. The submitted lower bound comes from the existing world-space **caster** bounds, which are coarser than the per-triangle boxes used for the independent test. The second projection takes the numerical floor because of a loose bound. No camera, mesh name, material identity or review image enters this decision.

### Semantics to carry forward

| Case | Required behavior |
| --- | --- |
| Emission and fixture | Keep authored light position, intensity, attenuation, range, source size, shadow ownership and layer masks. An emissive material does not exempt the supporting mesh from shadowing. A deliberate non-caster must be explicit. |
| Thin sheet | The authored front casts on a single-sided sheet. A reverse hit casts only when two-sided coverage is authored. Preserve the actual alpha mask, cutoff and sampler. A hole must expose the next valid intersection. |
| Opaque closed geometry | For a source in free space, keep the first valid entry. A solid interior is opaque. Replacing that entry with the exit changes blocker depth and contact hardening. |
| Embedded or coincident source | Require a source placement or caster-intent decision. Diagnose an emitter inside opaque material, ambiguous self-intersections and unresolved numerical contact before accepting its shadow. This prototype distinguishes the cases offline. It does not implement a general Editor diagnostic or guarantee a correct result for these placements. |
| Missing support | An absent cube, a receiver outside a light, an intentionally invisible caster and an unrepresented static receiver have different meanings. Do not supply substitute ambient energy for any of them. |

In the [small ray controls](caster_cases.py), an opaque body occupies 0.04–0.14 m along the test direction. The old rule loses both useful intersections. Disabling culling returns the exit at 0.14 m. The proposed rule finds the 0.04 m entry. A reverse single-sided sheet stays clear. The two-sided version casts. A masked hole at 0.02 m preserves the next blocker at 0.25 m. These are analytic controls. The measured scene tests below use real OpenGL draws.

## Implementation and scope

[Private insertion](point.inl) · [Build and diff generator](build.py) · [Approved submission](../../../logs/pre_editor/static-lighting-visibility/beforeQuality/GEngine/src/Renderer/FrameSubmission.cpp) · [High Fidelity submission](../../../GEngine/src/Renderer/FrameSubmission.cpp) · [Shadow pool](../../../GEngine/src/Renderer/ShadowPool.cpp) · [Receiver](../../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag)

For each active project point owner, take the smallest Chebyshev distance from its light to any eligible caster box. Every point in the box has at least that major-axis distance. Subtract a floating-point margin of 32 float epsilons times one plus the maximum of range and absolute position components. Keep the requested plane when already safe and maintain a positive numerical floor. A non-cullable or containing box selects the floor. A per-light result drives all six matrices and the receiver's blocker-search near distance. The existing shadow pool compares actual matrices, uses them for face culling and invalidates affected depth. Keep radial fragment depth divided by range, filtering policy, slope bias, resolution, caster coverage and directional and spot projection rules intact.

In the seeded 100,000-case sweep, 42,749 of 74,551 witnesses above the numerical floor were vulnerable under the old plane. None of those above the floor are cut by the new one. All 25,449 closer cases remain ambiguous and clipped. These counts deliberately stress near placement. They do not estimate scene incidence. The prototype scans eligible caster boxes per active point. A production version should cache or query a conservative caster hierarchy keyed by light position, range, layers and caster generation. Do not take the nearest visible object in the camera.

## Paired full-resolution results

All measurements use resolved, linear RGB after materials. Y uses Rec.709 weights. The two floor boxes and the receiver indices come from the previous study. A hot pixel here exceeds its matched reference by 0.02 in linear Y. Individual layers and floor evidence are available in the [direct record](../../../logs/pre_editor/static-lighting-visibility/direct1/direct.json).

| View | Mean Y in floor box, approved → projection / Cycles | Floor Y MAE | Hot pixels | Full-frame Y MAE |
| --- | --- | --- | --- | --- |
| [Source](../../../logs/pre_editor/static-lighting-visibility/direct1/Source/metrics.json) | .03124 → .01673 / .02181 | .018779 → .005178 | 2,685 → 0 | .013763 → .013228 |
| [Passage](../../../logs/pre_editor/static-lighting-visibility/direct1/Passage/metrics.json) | .04884 → .02192 / .02463 | .029965 → .003638 | 16,348 → 8 | .015764 → .012130 |

The [control resolve](../../../logs/pre_editor/static-lighting-visibility/cubeBase/image/capture.json) matches the original Source resolve byte for byte. Of 890 and 2,396 original floor witnesses, 447 and 1,089 previously received the owned point term. None do after the change. The largest discrepancy between the final Y delta and the isolated owned-light delta is below 4.2 × 10⁻⁸. The sampled pre-light inputs, post-material indirect term and unowned-light term stayed identical. This is a local conclusion about those receivers. The floor still reads too dark on average.

Passage also has one positive full-frame change above .001 at (951, 773), about +.001962. The projection is not asserted to be monotone through filtering and MSAA. Hall changes slightly, with full Y MAE .012564 → .012433. Contact, Grazing and Dome have zero resolved Y changes. The scope is the actual project shadow path. Standalone rendering modes, all possible animated invalidations, authored translucent transmission, and hardware-wide numeric behavior remain outside these observations.

## A separate control for the finite sun

Sponza has one active sun, with an authored diameter of 0.51822°. Its shadow map does not use the point projection. To see whether directional visibility explains bright or dark defects, I isolated the direct term in the [panel and facet capture](../../../logs/pre_editor/static-lighting-visibility/sFull2/sequence.json). I reconstructed the unoccluded direct response from the recorded normal, albedo, roughness, metalness and view direction and divided measured direct Y by this response. Of 778,927 stable centers on non-emitting, supported triangles, 618,248 have unoccluded direct Y above .02. In 618,247 cases a scalar in the admitted interval reproduced the direct RGB to within .002 times the larger of one and the maximum predicted channel. This is a spectral check. It does not independently verify the magnitude.

I [intersected the camera rays](sunlight.py) with those actual triangles at 24,620 distinct pixels and then [traced the sun](solar.cpp) through the scene. Each point has two independently rotated sets of 96 equal-area directions, along with a center ray. The main result uses front entry and authored two-sided blockers. I kept the reverse-caster control separate and excluded directions at or below the geometric horizon from this table. The rotated sets share radial strata. Their difference is a sampling diagnostic.

| Front receivers | Count | Visibility MAE | Two integrations | Observed Y MAE | Substitute finite disk | Substitute center ray |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Random eligible | 12,105 | .00089 | .00014 | .009313 | .009042 | .011862 |
| Partially shadowed in the engine | 6,144 | .05138 | .00977 | .049302 | .032736 | .243911 |
| Excess above .10 Y | 2,048 | .03122 | .00152 | .152231 | .136668 | .161721 |
| Deficit above .10 Y | 2,048 | .03985 | .00046 | .181989 | .175177 | .177614 |

[Observed terms and ray result](../../../logs/pre_editor/static-lighting-visibility/sSolarAnswer/result.json) · [Grouping by incidence](../../../logs/pre_editor/static-lighting-visibility/sSolarAngles/result.json) · [Calculation](solar_check.py)

The last two columns substitute visibility in a calculation, leaving the recorded indirect and estimated material response fixed. They are **not rendered candidates**. Rows can overlap. The second row samples the 7,694 eligible points whose inferred visibility is between .005 and .995. It overrepresents shadow edges by design. The center-ray result shows why retaining angular extent matters. Simply treating reverse faces as blockers changes the finite-disk result in the second row by about .000002 Y.

Within that row, 591 centers have a geometric incidence cosine of .4 or less. They contain 409 of 448 visibility errors above .1, including all 113 errors above .5. Deep projected undersampling is a plausible mechanism at these angles. The controls alone cannot separate raster resolution, plane extrapolation and source integration. In contrast, none of the 512 eligible fountain samples or the 512 shaded-floor samples showed any measurable directional visibility error. This offers no support for changing bias throughout the scene to fix a recess.

### Actual finite-source variants

I changed the sun query alone in a [test shader](sun_probe.py). All three captures keep the older GELM, other lights, surface, exposure, sensor and per-sample shading fixed. The second column changes the finite source's lookup position from a common covered centroid to the covered sample. The final variant also integrates 16 opposite pairs on equal-area annuli in shadow space. All retain the existing blocker search, contour handling, bias, authored angular diameter, cascade resolution and High shadow setting. The visibility readback and the lit RGB output come from separate draws of the same view.

| Measured on the same front-facing points | Centroid · 12 | Sample · 12 | Sample · 32 |
| --- | ---: | ---: | ---: |
| Random eligible, post-material Y MAE | .009478 | .009400 | .009286 |
| Partial, post-material Y MAE | .048573 | .042490 | .031844 |
| Partial, P99 absolute Y error | .27872 | .24708 | .24713 |
| Partial, visibility MAE | .05137 | .05038 | .04140 |
| Partial, signed visibility error | +.01973 | +.01826 | +.00375 |
| Partial, visibility error above .10 | 7.29% | 8.28% | 8.45% |
| Partial, near-normal group Y MAE | .04164 | .03560 | .02373 |
| Partial, oblique group Y MAE | .11371 | .10721 | .10804 |
| Fountain / shaded floor Y MAE | .000764 / .002853 | same | same |

[Measured results](../../../logs/pre_editor/static-lighting-visibility/sSunTest/report.json) · [Comparison code](solar_gpu.py) · [Exact repeat and recovery check](../../../logs/pre_editor/static-lighting-visibility/sSunCheck/results.json) · [Actual 32-direction output](../../../logs/pre_editor/static-lighting-visibility/sSunTrial/balanced/resolved.fp16)

I selected the paired version for High Fidelity on participating receivers. It reduced the systematic excess on the partial set and improved the observed Y error there by 34%. Its visibility differs from the first variant by more than .01 in the right direction at 47.5% of these points and in the wrong direction at 20.2%. **Large visibility errors are more frequent** and oblique surfaces remain difficult. The independent rays use a center point while MSAA averages across a pixel. This test cannot certify a subpixel boundary. Keep the approved Standard shader unchanged. The additional taps address integration of the finite source, leaving the point-caster decision separate.

The study's full-frame bit-for-bit check failed. Changes were confined to 63 pixels on repeat and 64 on return to the original shader, with maximum channel differences .0004883 and .0002441 respectively. The latter also occurs without the new sun path. The [original exact-check script](../../../logs/pre_editor/static-lighting-visibility/sSunExactCheck/solar_gpu.py) is retained. Every one of the 24,620 previously selected points repeated exactly in both comparisons. The table uses all these preselected points with the same front test and makes no full-frame exactness claim.
