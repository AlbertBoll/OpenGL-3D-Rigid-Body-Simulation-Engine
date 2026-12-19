# Thin surfaces and small contact details

[Owner review](../STATIC_LIGHTING_VISIBILITY_OWNER_REVIEW.md) · [Primary construction](SAMPLING.md) · [Multisample diagnosis](EDGES.md) · [Full comparisons](COMPARISONS.md)

A renderer can light a whole room plausibly and still produce a bright seam on the edge of a step. The extra tests below start from two kinds of omission that survived the first full render. Both preserve the submitted meshes. They share the original path tracer and material pipeline but use different kinds of geometric evidence.

## Sponza · Intersections on small primitives

I returned to the [old failure coordinates](../scalable_lighting/DIAGNOSIS.md). The [camera reconstruction](historical.py) checks the prior scene and lighting description and restores only a camera in isolated project copies. The current control uses the later **Atrium contact map**. It already corrected some defects found in that older study. For example the center of Stairs (741,707) starts at 2.21 display codes here. It would be incorrect to attribute its historical repair to these trials.

The [first replay](../../../logs/pre_editor/static-lighting-visibility/sCases/results.json) includes 11 × 11 neighborhoods, the precise center, peak codes and linear values. The [individual-sample ray replay](../../../logs/pre_editor/static-lighting-visibility/sWhere/result.json) checks which primitive actually supplied each location. Changing the sample address alone fixes some points. Another group is still bright even with per-sample addressing. No new panel covered them.

### From missing support to separate regions

1. [Bind the old bake](defects.py) to the approved GELM, its actual raster, per-texel site index, cut codes, site coordinates and nine-direction obstruction survey. The [input record](../../../logs/pre_editor/static-lighting-visibility/sOrigins/input.json) pins those files. Inferring an old tap’s position from its nearest atlas neighbor could misclassify embedded or shared samples.
2. [Replay the old weights](defects.cpp) at each centroid and three inset corners for the **3,639,939** mapped sides outside the new surface directory. Measure weight from behind the receiving plane, across a barrier, or with a back-facing first hit in the prior survey. A back hit indicates risk and can also occur on a legitimate thin surface. This is a reason to sample again, never an instruction to change the sign of the light or darken the old value. A score is quantized to 1/255. [615,756 sides](../../../logs/pre_editor/static-lighting-visibility/sRisk1/build.log) registered risk, including 243,005 with a blocked or behind-plane link and 457,139 with a suspect first hit. The sets overlap. No view, color histogram or failure coordinates enter selection.
3. [Split each side independently](regions.cpp). Intersect the surface offset by 0.75 mm with nearby scene triangles, including conservative bounds for cutouts. Clip each intersection segment to the source triangle. Use the supporting line of an actual crossing to split convex regions. This can subdivide too far at the end of a short segment, but cannot create a link through the segment. Bisect the longest span until each piece fits within 8 cm. Place one point at the area centroid of each accepted piece. Keep the two sides separate.
4. Check position rounding, clear links to inset corners, area conservation and the traversal depth. Refuse ambiguous leaves. Each accepted region gets a fresh directional solve. At lookup, walk the signed plane tests at the covered MSAA sample, declining a narrow numerical uncertainty band around physical cuts. No averaging crosses a partition. A miss goes to the existing provider. Constant values on each piece can themselves leave steps.

[Construction](../../../logs/pre_editor/static-lighting-visibility/sPieces1/build.log) accepted 615,568 sides, 912,852 branch nodes and 1,383,997 sites on approximately 321.46 of 322.19 m². There were 188 whole-side refusals under the recursion or complexity guard. The 149,468 refused leaves include very small or ambiguous pieces and work inside rejected trees. Counts of sides, nodes, leaves and visible pixels are different.

The [independent checker](region_check.cpp) visits three random points and one near a vertex on every selected side, plus [6,144 held-out points](region_hold.py). It uses the packed FP32 decisions, an independent traversal and actual 3D segment tests. [Of 2,469,168 queries](../../../logs/pre_editor/static-lighting-visibility/sLeafHold/check.log), 2,463,628 returned a site, 4,788 encountered the numerical guard, 752 had no answer, and none of the returned links hit a blocker or failed the plane check. Only 845,832 distinct sites were exercised. This is finite sampling evidence. The three 2,048-point strata are uniform by active side, area-weighted and restricted to sides with cut lines. They had 2, 4 and 8 misses respectively.

### Keeping directional color under actual memory pressure

The [binary partition reader](region_reader.py) uses an additional side mask, rank, root table, FP32 cuts and coefficient array. [Packing](region_pack.py) checks disjoint ownership, address ranges, finite data, unique nodes and unique samples. [Submission](region_store.inl) also verifies pre-order traversal, limits and the original map. All three stores must be ready before use.

| Coefficients | Indexed planes | Extra regions | Decoder |
| --- | --- | --- | --- |
| Full RGB and compact | 56 B | 24 B | Three half-float color channels for each SH9 term on planes. The region uses tint and nine luminance terms. |
| Compact and full RGB | 24 B | 56 B | Reverses where directional color is retained |
| Scaled RGB | 40 B | 40 B | Three half-float DC values, one half-float scale, eight words with three signed 10-bit coefficients each |

The [scaled encoding](scaled_rgb.py) preserves the three original half DC values exactly. The largest absolute nonconstant component sets a per-site scale. Each component rounds to the nearest signed integer from −511 through 511. Zero blocks stay zero. It uses no fitted color or per-scene multiplier. [The transcoder](scaled_pack.py) checks the original hashes, all relocated addresses, unchanged geometry and a second encoding of every record. The [GLSL reader](scaled_reader.py) decodes signed terms before interpolation and clamps only after evaluating the direction.

As a first check, compare the normal response of the input FP16 RGB with the decoded result. For any other unit direction a per-channel absolute error bound is the length of the eight coefficient errors times √(8/4π), by Cauchy–Schwarz and the SH addition theorem. The same bound holds after a nonnegative clamp. Convex mixtures inherit the weighted bound. This bounds this conversion only. It says nothing about signal quality or whether the original samples were correctly placed.

| Indexed field | Sites | Mean absolute ΔY | P99 | Worst | Mean absolute ΔY for Y ≤ .01 |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Sponza](../../../logs/pre_editor/static-lighting-visibility/sQuantEffect/result.json) | 1,386,512 | .000184 | .001574 | .003301 | .00000155 |
| [Bistro](../../../logs/pre_editor/static-lighting-visibility/bQuantEffect/result.json) | 2,267,856 | .000162 | .001190 | .003488 | .00000236 |

### Evidence from other points on those triangles

The 1,383,997-site [additional solve](../../../logs/pre_editor/static-lighting-visibility/sLeafSolve/done.json) took 5,236 s including setup and used about 2.83 billion paths. The [paired estimates](../../../logs/pre_editor/static-lighting-visibility/sLeafFit/result.json) use an independent 2,048 paths per query. They include uncertainty in the reference. The old comparator is the original GELM footprint at that site. The RGB and compact columns use the same site and direction, here the geometric normal. Values are absolute linear Y errors.

| Queried subset | Paired | GELM mean / P95 | Region RGB mean / P95 | Compact mean / P95 |
| --- | ---: | ---: | ---: | ---: |
| All | 6,130 | .047765 / .228971 | .018995 / .095078 | .018996 / .095007 |
| Obstruction risk | 3,176 | .052085 / .254376 | .016190 / .076612 | .016188 / .076611 |
| Dark | 1,319 | .005338 / .010660 | .001487 / .004835 | .001487 / .004836 |

The [40-byte conversion](../../../logs/pre_editor/static-lighting-visibility/sScaled/checked.json) changes mean absolute normal-response Y by .000184 on 1,386,512 indexed sites and .000115 on the pieces. All 6,720 and 6,355 zero responses stayed zero. The maximum norm bound is .0061 on the indexed set and .307 on pieces. That large tail prompted a separate check on the source samples.

### Rare high contributions

For each independent set of support sites, the [tail check](tails.py) selected the 64 largest **single-path** contributions and 64 random controls, then evaluated 32 fresh 2,048-path estimates at every selected location. The original direction and point were held fixed. This is a diagnostic of the source solve, before quantization, interpolation or material evaluation.

- [Sponza](../../../logs/pre_editor/static-lighting-visibility/sRareResult/result.json) had four region sites where one path contributed over 1 in Y and over 90% of the total. At site 1,370,573 on an upper window molding, a single 206.49 contribution lifted the total to 208.44. Independent estimates ranged from 1.75 to 2.04, averaging 1.87. At site 130,232 on a column, a 12.76 total recurred as values from .57 to 6.29. Across the 64 region controls the initial and repeated means were .31353 and .31291.
- [Bistro](../../../logs/pre_editor/static-lighting-visibility/bRareResult/result.json) had zero such sites across the panel, facet, cutout and closed-object sets. Its 64 cutout controls averaged .15614 then .15604.

Large first estimates need their own uncertainty record. No radiance ceiling, ambient offset or selective replacement enters these packages. The [earlier resampling experiment](SAMPLING.md) shows why selected replacements can introduce bias.

## Bistro · Alpha-tested material

[The original draw survey](../../../logs/pre_editor/static-lighting-visibility/bGeo/meta.json) and [coverage dispatch](mask_geometry.py) found a gap outside the opaque map. Pure masked pixels in the frozen plants box averaged **.08957** in the GPU image against **.02199** in Cycles. The baseline [material taps](../../../logs/pre_editor/static-lighting-visibility/bCutBaseline/field.json) measured .05542 diffuse, .03415 other indirect and zero direct for these 11,286 pixels. Cycles total gloss there averaged .00705. Even setting diffuse to zero would leave excess light and erase real indirect response.

- [Bind actual meshes](mask_binding.py), geometry digests, indexed UVs, winding, material images and cutoffs. A private [dispatch table](cutout_map.inl) requires a unique draw, a matching primitive and verified geometry. This version deliberately handles only the 146 uniquely bound, double-sided, positive-determinant masked draws with one primitive per owner. They cover 75,050 of 287,194 masked triangles. Owners with multiple draws stay on the prior path. These include tree canopies and several flower, glass, lantern and label primitives.
- [Use both sides](cutouts.cpp). Generate barycentric candidates at an area-dependent rate. Reject points failing wrapped bilinear coverage at the original 2048 × 2048 alpha textures and cutoff .5. Form the intersection segments on each offset plane. Ambiguous contacts receive no candidate. Greedily keep a point when no existing same-side point within 16 cm can reach it without crossing a segment. The candidate test uses base-level alpha. Actual optical coverage in Cycles and the MSAA rasterizer still uses the original materials. Mip filtering can expose a point absent in the approximate placement test.
- [Accumulate only visible links](cutouts.glsl) inside the owner triangle and within 24 cm of the covered centroid. The weight is the square of one minus squared distance divided by squared radius. Test each segment before accumulation. Normalize the signed RGB SH9, then evaluate it at the oriented material normal. Compare to nearest accepted support and the oriented plane normal. This supplements only mapped static surfaces with a valid geometry proof. It cannot model transmission or supply a missing sharp reflection.
- In a [separate experiment](cutout_wide.py), feed the same supported RGB terms to the existing rough reflection crossover. The shader evaluates the reflected direction above roughness .17 and reaches full weight at .4, only on the compatible path without a local specular capture. It leaves the narrow response, original material and unlinked surfaces in place. Irradiance at the reflected direction is a broad approximation. It is not a solution to finite reflected radiance. Keep Reflection Architecture separate.

| Placement | Sites | Covered / 325,297 independent opaque points | Tested links | Contradictions |
| --- | ---: | ---: | ---: | ---: |
| [7.4 cm proposal spacing](../../../logs/pre_editor/static-lighting-visibility/bCover1/stats.csv) | 661,189 | 287,938 | 412,270 | 0 |
| [3.5 cm proposal spacing](../../../logs/pre_editor/static-lighting-visibility/bCover2/stats.csv) | 896,927 | 306,100 | 484,171 | 0 |

Both trials use the same 598,400 random coverage probes. For ivy the number of covered points increased from 56,394 to 62,695 out of 75,851. A masked glass source contributed no eligible sites. I solved only the second construction. A separately selected group of [7,171 receivers](../../../logs/pre_editor/static-lighting-visibility/bMaskHold/plan.json) includes misses. Zero contradictions means the 3D check agreed for the links actually used in those point tests. It does not prove the opacity of every alpha-tested texel, the visibility of an arbitrary multiple-scattering path or the correct appearance of every subsample.

### What the foliage tests separated

![Native crop of the Bistro plants and pot across the material tests](../../../logs/pre_editor/static-lighting-visibility/bPlantFinal/details.png)

*From left to right, approved, masked diffuse, rough crossover, per-sample masked coverage with the crossover, and Cycles. Compare the mottling in the leaves, their silhouette, the rim of the pot and the adjacent wall. The pot still stands out. [Crop record](../../../logs/pre_editor/static-lighting-visibility/bPlantFinal/layout.json) · [Inspect the whole view at native size](index.html#Bistro/plants).*

The [independent solves](../../../logs/pre_editor/static-lighting-visibility/bLeafFit/results.json) returned a usable link at 6,773 of the 7,171 test points. Weighted incident Y MAE was .025118, versus .027848 for nearest visible support. Keep the other 398 in the coverage record. These errors compare only sites at which reconstruction could be tested. The rendered tests below include the misses.

| Bistro, same framing and exposure | Full Y MAE | Plants Y MAE | Full display RGB MAE in codes |
| --- | ---: | ---: | ---: |
| Approved | .030500 | .060172 | 11.067 |
| Opaque panels and facets per sample | .028814 | .058995 | 9.575 |
| Also per-sample alpha and addressing, masked support switched off | .028757 | .058814 | 9.572 |
| Masked diffuse at centroid | .027369 | .033766 | 9.007 |
| Plus rough reflection with curvature protection | .027215 | .023276 | 8.834 |
| Remove curvature protection, exploratory | .027191 | .020923 | 8.807 |
| Keep protection and evaluate masked coverage per sample | .027133 | .021787 | 8.770 |

[Image records](../../../logs/pre_editor/static-lighting-visibility/atlasBFinal/metrics.json) · [Control shader](cutout_wide.py) · [Finite capture](cutout_finite.py) · [Sample addressing](cutout_samples.py) · [Transactions and HDR identities](../../../logs/pre_editor/static-lighting-visibility/bSampleAudit/results.json)

The first rough-lobe test left the image unchanged. A local specular capture was active. The [second test](../../../logs/pre_editor/static-lighting-visibility/bFiniteStats/result.json) uses the existing finite-capture crossover at .4 to .7 roughness and its derivative test for high curvature. In the 11,016 fully supported plant pixels, median roughness was .737. Absolute error of the measured specular term against the sum of the Cycles glossy passes fell from .02646 to .00857. Across all 59,316 supported masked pixels the total post-material error went from .06398 to .01696 with diffuse and then .01178 with that crossover. P95 went from .2053 to .0556 and .0366. This is evidence for the broad component only. Removing curvature protection happened to help the plant box but discarded a physical distinction needed at bent surfaces. Keep that experiment available.

The coverage control is essential. Even without a new masked lighting value, the sample-dependent alpha decision changes which surface reaches the resolve. The raw masked-program control differs from the approved image at 83,105 pixels. Most of the gain remains after accounting for coverage alone. A mask-dependent material lookup also has consequences for derivatives, silhouette stability and the match between shadow and color coverage.

The [Terrace](index.html#Terrace/full) and [Walk](index.html#Walk/full) comparisons use the guarded centroid version. Full Y MAE moved from .025854 to .022922 and .026344 to .023858 respectively. They provide independent camera evidence for that earlier program. They cannot establish that the last sample-frequency version helps every masked surface or every view.

## Bistro · Opaque objects outside the old map

The left entrance pot stayed much brighter than its surroundings when the plant above it got darker. The scene contains 2,832,120 triangles. Only 260,277 belong to the prior GELM. Of the rest, 287,194 are masked and 2,284,649 are uncharted opaque geometry. Adding more texels inside the old map cannot describe an object which has no address there.

[Closure survey](solids.py) considered uncharted ordinary opaque objects with an unambiguous single draw. Weld positions, require exactly two opposed half edges per edge and check the sign of the volume of every connected component. Across 884 source candidates, 49 had closed oriented topology. Keep positive components and restrict maximum edge length to eight times the 16 cm construction interval. This proof determines a geometric outside. It does not certify solid angles, eliminate intersections between distinct objects or authorize caster changes. The [36 accepted owners](../../../logs/pre_editor/static-lighting-visibility/bSolidDomains/report.json) include nine pots and contain 18,498 triangles.

The first attempt reused the plane builder's .001 m² floor and omitted too many small faces. [Using the triangle rule](solid_faces.py) on the supplemental set with a 10⁻⁷ m² cutoff yielded 21,776 sites. [Construction checks](../../../logs/pre_editor/static-lighting-visibility/bSolidComplete/stats.csv) covered 73,815 of 73,992 surface points with zero contradictions. A [fresh solve](../../../logs/pre_editor/static-lighting-visibility/bSolidSolve/done.json) took 142 s. [Independent weighted error](../../../logs/pre_editor/static-lighting-visibility/bSolidFit/results.json) was .015004 on 10,182 of 10,240 points, compared with .015351 for nearest support. The important change is getting verified local illumination onto previously uncharted objects.

The [separate directory](solid_pack.py) reuses the cutout reader with explicit opaque ownership and winding checks. It contributes 4,728,848 additional GPU bytes and 36 directory records. No material name, screen rectangle or point brightness selects an object. The trial leaves most of the uncharted geometry outside its scope.

### The two additional domains in the Editor

![Three rows of Bistro at native scale. Each strip compares approved, masked, additional opaque owners and Cycles. ](../../../logs/pre_editor/static-lighting-visibility/bPots/details.png)

*Left to right, approved, high-quality masked only with the indexed opaque field, also the verified closed objects, and Cycles. The plant and the pot improve at different steps. The hanging basket in the third strip remains too bright. [Exact crop positions](../../../logs/pre_editor/static-lighting-visibility/bPots/layout.json).*

[Post-material measurements](../../../logs/pre_editor/static-lighting-visibility/atlasBistro/metrics.json) · [Executed transaction](../../../logs/pre_editor/static-lighting-visibility/qAuditB/audit.json) · [Replacement package](../../../logs/pre_editor/static-lighting-visibility/bComplete/companion.json)

| First Editor run | Full Y MAE | Plant | Pot | Chairs | Scooter | Display MAE |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Standard | .030500 | .060172 | .05743 | .00794 | .04301 | 11.067 |
| Add the indexed field and uniquely bound masks | .027146 | .021787 | .04411 | .00630 | .04177 | 8.770 |
| Extend to 36 more closed objects | .026679 | .011365 | .01033 | .00391 | .03916 | 8.605 |

The supplement changed 8,338 resolved pixels. These are separate paths in the same Editor process. Both high-quality packages retained the first sampling planes. [Later contact tests](CONTACTS.md) found an important error in the resulting visibility guarantee. The zero in the initial opaque construction test describes links on its own plane and its original blocker set.

### Why equal mask data yielded different images

![Original mask coverage, sample-frequency coverage control, masked prototype, Editor and Cycles at the canopy](../../../logs/pre_editor/static-lighting-visibility/bUnbound/details.png)

*From left, per-sample opaque only, also per-sample alpha with masked lookup bypassed, the masked prototype with that lookup enabled, the first Editor integration and Cycles. [Source images](../../../logs/pre_editor/static-lighting-visibility/bUnbound/layout.json).*

The early diagnostic changed the alpha sample point on every coverage-wrapped typed program. The Editor compiled that path only for assigned draws. Of [12,724 different pixels](../../../logs/pre_editor/static-lighting-visibility/bDelta/result.json), 12,162 were identical in **two independent pairs**. The diagnostic agreed with the same diagnostic without the masked substitution. The Editor agreed with opaque-only support. None of the 12,162 had an assigned mask flag in the diagnostic. There are 562 other differences, including mixed pixels, which this check does not resolve. [Code and thresholds](mask_delta.py).

On the 12,162 isolated pixels the all-coverage control changes linear Y MAE from .15269 to .15052 and display RGB MAE from 43.14 to 43.23. Neither observation explains the conspicuously bright tree. Coverage alone changes silhouette detail without supplying the missing local illumination.

## Resolving owners with multiple primitives

The remaining masked inventory has 43 draws on 42 model instances, comprising 212,144 triangles. [The binding test](submesh_binding.py) reproduced each node, mesh, primitive, resolved material, indexed geometry digest and tiled coordinates from the saved source inputs. This permits distinguishing two primitives even when their model owner is the same. The Editor still requires exactly one match. The remaining opaque submeshes on the same owner retain their existing lighting.

The [initial geometry pass](../../../logs/pre_editor/static-lighting-visibility/bMulti1/stats.csv) swept the actual thickness between surface and sample against the entire scene, then tested links at independent barycentric points. The work was extremely uneven. Of 61.44 million surviving line segments, 60.58 million came from a single material on seven dense trees. A texture-based [split](submesh_select.py) separates populations in which most independent tests find support from those where they do not. This uses the geometry trial alone. It excludes 23 draws with no positive coverage at the tested full-resolution alpha threshold. It says nothing about coarser mips or other thresholds.

For [13 less tangled draws](../../../logs/pre_editor/static-lighting-visibility/bSparse/bindings.json), including lanterns, flowers, ivy and the broad canopy, a deterministic second pass reproduced the geometry counts and independent trials. **189,407 of 193,294** covered test positions reached a site. Of 293,926 admitted links, none intersected the full blocker set in either test. The [additional store](../../../logs/pre_editor/static-lighting-visibility/bGrove/record.json) costs 37,083,016 bytes for 54,041 triangles, 235,255 sites and 863,279 segments. It omits 7,468 coincident sides. Coincident geometry, failed placement and an empty lookup are recorded separately. The [independent reference set](../../../logs/pre_editor/static-lighting-visibility/bGrovePlan/plan.json) has 10,240 points and a shuffled repeat.

### Can the dense leaf masks eliminate unnecessary barriers?

Counting every triangle as solid risks splitting a support wherever its segment crosses empty texture space. I [clipped each obstacle](thicket.cpp) to the actual sample lift and receiver triangle. At its clipped vertices, barycentric coordinates give the blocker UV interval. An integral image tests if **any** texel under the expanded bilinear footprint can reach the threshold. Only an entirely empty region is removable. Mixed regions can be split recursively, collapsing siblings if no exclusion is possible. Keep all other scene geometry as solid. Test new links independently at the triangle hit with the original alpha texture, both from the surface and just above it. The calculation uses full-resolution bilinear coverage with no mip selection. It is not a guarantee for anisotropic filtering.

| Clipping test | Test points reached | Retained segments | Links through triangles | Alpha-blocked links | Projected additional bytes |
| --- | ---: | ---: | ---: | ---: | ---: |
| All solid | 5,417 | 1,451,673 | 0 | 0 | 1.19 billion |
| Single bound | 6,732 | 839,901 | 2,162 | 0 | .76 billion |
| Three splits | 9,158 | 1,602,736 | 7,215 | 0 | 1.23 billion |
| Six splits | 10,219 | 5,354,239 | 10,641 | 0 | 3.69 billion |

[Same 3,808 triangles, 13,566 points and 656,517 intersections](../../../logs/pre_editor/static-lighting-visibility/bFoliageProjection/result.json). The last column scales the measured store per sampled triangle to the complete material population. No such allocation was attempted. Increasing subdivision leaves fewer false blockers, but greatly increases the number of partial edges. The six-split case would also exceed this adapter's single storage block capacity.

### Directional distance in place of line segments

A sample can store a [conservative distance bound](fan.h) for each tangent-plane direction range. I use equal intervals on a diamond perimeter, split each obstacle by the bounding rays, expand the wedge by 30 µm and round the distance down to an unsigned byte. A shorter allowed distance discards support. A longer one could admit an invisible sample. The [test](forest.cpp) compares this rule with exact segment traversal on the same sites, checks both independent rays and counts the lost links. The numbers below use 1,126 camera-independent triangles and 11,890 distinct queries. The new site proposal depends on whether the preceding supports already reach it, so the selected sites differ between rows.

| Clip depth, proposal pitch | Directions | Coverage | Full cut test | Projected sites | Projected additional MB |
| --- | ---: | ---: | ---: | ---: | ---: |
| [3, 35 mm](../../../logs/pre_editor/static-lighting-visibility/bRadial3/result.json) | 64 | 61.81% | 69.66% | 2.34 million | 324 |
| [6, 35 mm](../../../logs/pre_editor/static-lighting-visibility/bRadial6/result.json) | 64 | 68.62% | 78.16% | 2.08 million | 291 |
| [8, 24 mm](../../../logs/pre_editor/static-lighting-visibility/bRadial8/result.json) | 16 | 70.37% | 89.96% | 3.70 million | 320 |
| Same | 32 | 76.13% | 89.36% | 3.27 million | 338 |
| Same | 64 | 79.68% | 88.50% | 2.96 million | 403 |

The last row admits 16,144 links. None crossed a retained barrier or an opaque texel in the independent replay. 12,030 of them would cross a triangle without the alpha test. The result illustrates the importance of reproducing the correct test at every step. It also makes this alternative sensitive to mip policy. The byte estimate includes the original full RGB SH9 tap cost, the radial data and the triangle descriptors.

### Dense coverage trial

I tightened the proposal spacing on the basis of the **independent visibility test** above. With a [16 mm proposal](../../../logs/pre_editor/static-lighting-visibility/bRadial16/result.json) the 64-sector design covered 86.96%, compared with 94.62% using every retained segment. Its projection was 4.38 million sites and 585 MB. With [11 mm](../../../logs/pre_editor/static-lighting-visibility/bRadial11/result.json) the numbers were 91.43% and 97.63%, 6.21 million sites and 819 MB. Of 27,332 accepted links, 20,642 would fail if the triangle were solid. None failed the separate opacity check. This cost is driven by intervening geometry and sheet count. The nearest admissible support can be much less than one radius away.

There is a real image consequence to leaving this set untreated. [The projection audit](mask_view.py) casts from the native sample positions through the projected bounds, intersects the original solids and applies base-level alpha to the possible masked owners. The [initial screen test](../../../logs/pre_editor/static-lighting-visibility/bBefore/result.json) found **13,605 pixels** with at least one sample in the dense set in Terrace, including 12,408 with all four. It found none in Frontage or Walk. This assignment is an estimate, since mip-zero bilinear coverage need not agree with the hardware LOD. The images and differences use the actual resolved pixels. The mean absolute post-material Y error of the 13,605 pixels was .15550 with the approved renderer and .15415 after the earlier masked experiment. The corresponding display RGB errors were 61.59 and 61.07 codes. A single Frontage comparison would have missed this defect.

[Native Terrace detail, approved / first masked intervention / matched Cycles](../../../logs/pre_editor/static-lighting-visibility/bTallStart/details.png)

[Construct all sides](foliage.cpp) with the same alpha, near clip and distance rules. Recheck the actual byte-packed thresholds, then test a four-bit alternative on the **same placements**. [The calibration](leaf_study.py) estimates transport noise at a random sample of construction points and an equal number of independent, certified surface positions. Every site has a second observation with its ordering shuffled. The assessment separates re-evaluation noise, response on tilted normals and the spatial interpolation error of the [packed field](fan_hold.py). No image coordinates or reference radiance enter proposal generation or the field.

[All seven trees](../../../logs/pre_editor/static-lighting-visibility/bFans/plan.json) took 1,944.1 seconds of geometry work. Across 315,770 triangle sides, the layout has **6,349,839** sites, up to 107 on one side, and needs 836,777,912 bytes. The wider check has 88,308 independent texture-covered points, with 80,311 supported (90.94%). The four-bit test loses 9,159 of these points. The solid-triangle test would reject 151,209 of the 200,658 accepted links. Neither the retained full-segment test nor either true alpha-aware visibility query rejected any of those links. This finite replay cannot prove the absence of every violation. Mean nearest distance on a hit was 25.1 mm. Of the separate 88,000 cases with a clear independent path origin, 80,168 were supported. The 308 unavailable origins are excluded only from the independent **radiance** check. The descriptor count includes both sides even if a side lacks support.

### Traversal depth and sampling error

Solid angle, transparent depth and genuine occlusion can all produce a black measurement. I used the same 2,048 directions and random seed at **16,384 positions**, including 8,192 independent of the layout, with the same six energy-changing bounces. The only change was how many transparent surfaces a Cycles path could continue through.

| Maximum transparent crossings | Mean measured Y | Newly positive vs preceding row | Mean absolute change | Largest change |
| --- | ---: | ---: | ---: | ---: |
| 16 | .0344031 | — | — | — |
| 64 | .0367354 | 1,655 | .0023323 | .15602 |
| 128 | .0367355 | 0 | .000000079 | .000364 |

[Paired test](clear_alpha.py) · [All strata](../../../logs/pre_editor/static-lighting-visibility/bTransResults/result.json) · [Independent direction counts](../../../logs/pre_editor/static-lighting-visibility/bLightCounts/results.json)

**16 crossings caused false darkness.** Of 9,078 positions that received zero, 1,655 received light with more traversal. At 64 there were still 7,423 zeros. None changed sign at 128. This supports 64 for this dense-sheet trial. It does not justify filling the remaining dark points or interpreting every zero as proof of complete occlusion. The matched references and previous solves retain their original settings. Residual differences in dense foliage include possible reference truncation.

Reducing the sensor to 256, 512 or 1,024 directions increased the mean absolute difference between two evaluations to approximately .0080, .0056 and .0039 respectively, from .0027 at 2,048. I tested [a separate pilot](optical_probe.py) of 128 directions per site. A positive pilot uses 2,048 **fresh** directions. All others still receive 1,024. The pilot contributes no radiance. [Reassembly](optical_choice.py) checks group membership, order, independent seeds and complete site counts before consuming a block.

### Choosing how many paths to trace

On [the disjoint pilot test](../../../logs/pre_editor/static-lighting-visibility/bCostTest/result.json) 5,874 of 16,384 positions were promoted to the larger solve. Repeating the entire rule with the points in a different order changed 1,624 decisions. The mean absolute difference between repeats changed from .003033 with 2,048 directions at every site to .003095 with the pilot rule. For the independent 8,192 points it went from .004015 to .003995. The very dim group was noisier, .000104 to .000174. The pilot can miss a small opening. The count of fresh directions prevents a negative pilot from zeroing the stored value by construction.

The geometry generator's own sites consumed 1,429.8 directions on average including the pilot, versus 2,048 for a uniform solve. All values use the deeper transparent traversal here. These are estimates of repeat variability under the chosen sampling process. They cannot measure the separate errors due to placement, interpolation, viewport alpha mip selection or diffuse versus specular response.

### Independent checks on the less tangled draws

The [appended companion](../../../logs/pre_editor/static-lighting-visibility/bCrown/companion.json) occupies 419,045,136 GPU bytes, including the revised opaque supports and the previous masked subset. [The append check](submesh_append.py) first verifies the earlier volume reconstruction at its original directory, then verifies the recovery directory, old draw table and full existing masked payload before appending. The [reader test](../../../logs/pre_editor/static-lighting-visibility/qCheckCrown/control.log) checks the resulting 195 additional draw records and their ranges.

I [decoded the actual file](submesh_reference.py) at [10,240 independent points](../../../logs/pre_editor/static-lighting-visibility/bCrownHeld/score.json). Of those, 10,098 found an answer. Against the mean of the two evaluations, Y MAE was .03730 versus .01114 disagreement between evaluations. P95 was .15325 and the maximum was 2.217. The overall signed error of −.00033 hides this dispersion. On 1,389 supported points whose reference was at most .01, the mean estimate was .00979 against .00343. The largest positive error approached one. These errors are too large to infer visual success from coverage or average energy. The trial still leaves 30 dense draws with their original lighting.
