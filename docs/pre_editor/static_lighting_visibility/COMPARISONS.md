# Paired comparisons

[Owner review](../STATIC_LIGHTING_VISIBILITY_OWNER_REVIEW.md) · [Native images](index.html) · [Method](SAMPLING.md) · [Measurement conventions](README.md#measurement-conventions)

## After materials

Every entry uses the same 2,073,600 physical pixels as its matched Cycles frame. The right member is the comparison selected in the viewer for that camera. Open the camera name for the measurement record and all its alternatives. The full-frame mean, upper tail and darkest tenth can move in different directions. Repeated cameras in one scene are correlated.

| View | Y MAE | RGB MAE | Chroma MAE | Y P95 | Display RGB codes |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Fountain](../../../logs/pre_editor/static-lighting-visibility/atlasFountainNew/metrics.json) | .011698 → .011345 | .011528 → .011219 | .001365 → .001341 | .067448 → .066080 | 4.34 → 4.15 |
| [Aisle](../../../logs/pre_editor/static-lighting-visibility/atlasAisleNew/metrics.json) | .013138 → .013016 | .012929 → .012824 | .002014 → .001946 | .069287 → .069225 | 6.34 → 6.16 |
| [Stairs](../../../logs/pre_editor/static-lighting-visibility/atlasStairNew/metrics.json) | .000410 → .000356 | .000421 → .000372 | .000066 → .000066 | .001784 → .001690 | 1.79 → 1.50 |
| [Gallery](../../../logs/pre_editor/static-lighting-visibility/atlasGalleryNew/metrics.json) | .003522 → .003350 | .003490 → .003323 | .000429 → .000388 | .005088 → .004989 | 3.11 → 2.69 |
| [Doorway](../../../logs/pre_editor/static-lighting-visibility/atlasPortalNew/metrics.json) | .000959 → .000876 | .000969 → .000893 | .000149 → .000146 | .003155 → .003044 | 2.71 → 2.45 |
| [Frontage](../../../logs/pre_editor/static-lighting-visibility/atlasBistro/metrics.json) | .030500 → .026679 | .030623 → .026901 | .006984 → .005518 | .112651 → .108162 | 11.07 → 8.60 |
| [Terrace](../../../logs/pre_editor/static-lighting-visibility/atlasTerrace/metrics.json) | .025854 → .022922 | .025386 → .022596 | .004785 → .004229 | .145889 → .136150 | 11.15 → 8.76 |
| [Walk](../../../logs/pre_editor/static-lighting-visibility/atlasWalk/metrics.json) | .026344 → .023858 | .026181 → .023840 | .004173 → .003665 | .147573 → .139784 | 12.38 → 10.48 |
| [Source](../../../logs/pre_editor/static-lighting-visibility/atlasSource/metrics.json) | .013763 → .012964 | .014279 → .013450 | .010177 → .009561 | .034454 → .033038 | 6.50 → 6.03 |
| [Contact](../../../logs/pre_editor/static-lighting-visibility/atlasContact/metrics.json) | .031643 → .025915 | .031125 → .025671 | .017047 → .014582 | .092685 → .087050 | 10.01 → 8.70 |
| [Grazing](../../../logs/pre_editor/static-lighting-visibility/atlasGrazing/metrics.json) | .052595 → .052118 | .052043 → .051662 | .029626 → .029645 | .227836 → .226022 | 9.55 → 9.51 |


Y is linear luminance. Chroma subtracts each pixel’s signed luminance error before taking absolute RGB error. Display uses the same exposure and AgX conversion on the pair. The next table uses the darkest tenth of the reference and the P95 absolute signed mean error within 32 × 32 blocks. Its edge counts include horizontal and vertical pairs. Gain and loss count pixels whose absolute Y error changed by more than .001 against the matching control in the same comparison. Tiny cross-run rounding differences are retained.

| View | Dark Y MAE | Block P95 | False edges | Lost edges | Gain / loss |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Fountain](index.html#Sponza/full) | .000387 → .000318 | .036034 → .036040 | 33185 → 32425 | 11135 → 10034 | 374442 / 338940 |
| [Aisle](index.html#Aisle/full) | .000573 → .000496 | .044475 → .044124 | 58884 → 56948 | 24586 → 23871 | 391620 / 335099 |
| [Stairs](index.html#Stairs/full) | .000138 → .000058 | .000730 → .000567 | 15595 → 13951 | 700 → 708 | 15411 / 9314 |
| [Gallery](index.html#Gallery/full) | .000314 → .000150 | .007826 → .007823 | 11394 → 10111 | 6306 → 5753 | 146129 / 114729 |
| [Doorway](index.html#Portal/full) | .000193 → .000095 | .001338 → .001110 | 22433 → 19924 | 2892 → 2883 | 124440 / 85873 |
| [Frontage](index.html#Bistro/full) | .018397 → .009950 | .084286 → .083155 | 71752 → 60737 | 35605 → 31239 | 740158 / 496040 |
| [Terrace](index.html#Terrace/full) | .007446 → .004634 | .097053 → .090256 | 63162 → 49244 | 39948 → 37145 | 450420 / 146662 |
| [Walk](index.html#Walk/full) | .009212 → .006933 | .085979 → .082940 | 70121 → 60356 | 49315 → 46673 | 449566 / 181850 |
| [Source](index.html#Source/full) | .008436 → .004171 | .032560 → .030128 | 9678 → 8570 | 5663 → 5606 | 163035 / 99464 |
| [Contact](index.html#Contact/full) | .012014 → .011912 | .078050 → .073040 | 25668 → 26062 | 40165 → 40331 | 586344 / 247622 |
| [Grazing](index.html#Grazing/full) | .000726 → .000726 | .196340 → .196340 | 28413 → 28627 | 36306 → 36137 | 86984 / 45330 |


### Selected details

Each row uses the initial inspection region in the viewer when the view has one. These regions deliberately include known problems and do not estimate defect frequency. The target is the mean reference luminance. The remaining columns keep the same approved and candidate order as above.

| View and region | Pixels | Target | Y | Y MAE | RGB MAE | Y P95 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [Fountain · Fountain base](index.html#Sponza/recess) | 47940 | .004559 | .004171 → .004155 | .000709 → .000652 | .000729 → .000681 | .002198 → .002076 |
| [Aisle · Wall and floor](index.html#Aisle/recess) | 86800 | .014308 | .013607 → .013556 | .001613 → .001459 | .001690 → .001557 | .005215 → .004821 |
| [Stairs · Steps](index.html#Stairs/steps) | 188139 | .001371 | .001343 → .001362 | .000207 → .000162 | .000215 → .000169 | .000562 → .000502 |
| [Gallery · Pillar foot](index.html#Gallery/foot) | 102612 | .001370 | .001493 → .001356 | .000299 → .000204 | .000306 → .000212 | .000640 → .000528 |
| [Doorway · Door jamb](index.html#Portal/jamb) | 57216 | .000394 | .000467 → .000359 | .000216 → .000075 | .000222 → .000076 | .000355 → .000243 |
| [Frontage · Plants](index.html#Bistro/plants) | 16638 | .028849 | .086377 → .034925 | .060172 → .011365 | .055377 → .010784 | .158202 → .037067 |
| [Terrace · Middle](index.html#Terrace/11) | 172800 | .184862 | .223630 → .217815 | .067888 → .061047 | .064503 → .058501 | .282967 → .280530 |
| [Source · Behind the pillar](index.html#Source/rear) | 3886 | .032414 | .010343 → .032204 | .022071 → .002857 | .022230 → .002914 | .026252 → .007848 |
| [Contact · Ground contact](index.html#Contact/foot) | 13464 | .097553 | .067730 → .067730 | .030967 → .030967 | .030506 → .030506 | .074271 → .074271 |
| [Grazing · Pavement](index.html#Grazing/pavement) | 74880 | .607701 | .526880 → .526880 | .106004 → .106004 | .105705 → .105705 | .253636 → .253636 |


### Which change moved the result

Lower full-frame Y MAE is better. A dot means no separate measurement. Projection retains the old map. Raw, compact and filtered refer to panels. Shared uses panels plus facets at the MSAA centroid. New changes just the new lookup to sample addresses. Both changes the new and legacy lookups. Diffuse changes the diffuse input using the new sample address and preserves the old decisions for the other lobes. Cutouts adds the supplementary thin-surface stream. The named variants and the original HDR file digests are in each linked record.

Micro adds partitioned support where the older Sponza mapping shows geometric risk. Rough evaluates the existing broad directional response on eligible masked materials. Each additional column is a measured variant, even when it regresses.

Scaled retains RGB terms on both surfaces and detail regions with a shared per-site scale. Mask uses the actual MSAA slot for both cutout coverage and reconstruction. The first table shows the individual research variants. The second shows separate Editor runs with attachment readback.

| View | Prior | Projection | Raw | Compact | Filtered | Shared | New | Both | Diffuse | Micro | Scaled | Cutouts | Rough | Mask |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Fountain | .011698 | · | .011620 | .011526 | .011524 | .011507 | .011499 | .011500 | .011463 | · | · | · | · | · |
| Aisle | .013138 | · | · | · | .013052 | .013050 | .013039 | .013038 | .013022 | · | · | · | · | · |
| Stairs | .000410 | · | · | · | · | .000377 | .000362 | .000362 | .000363 | .000354 | .000354 | · | · | · |
| Gallery | .003522 | · | · | · | · | .003406 | .003395 | .003394 | .003376 | · | · | · | · | · |
| Doorway | .000959 | · | · | · | · | .000886 | .000859 | .000858 | .000853 | · | · | · | · | · |
| Frontage | .030500 | · | .028730 | .028745 | .028745 | .028837 | .028814 | .028814 | .029016 | · | · | .027369 | .027215 | .027133 |
| Terrace | .025854 | · | · | · | · | · | · | .023881 | · | · | · | .022976 | .022922 | · |
| Walk | .026344 | · | · | · | · | · | · | .024429 | · | · | · | .023893 | .023858 | · |
| Source | .013763 | .013228 | .013054 | .012964 | .012964 | · | · | · | · | · | · | · | · | · |
| Contact | .031643 | .031643 | .026150 | .025915 | .025915 | · | · | · | · | · | · | · | · | · |
| Grazing | .052595 | .052595 | .052115 | .052118 | .052118 | · | · | · | · | · | · | · | · | · |


The selected Editor results are the five Sponza views. Frontage uses a separate earlier Editor with bComplete. Terrace, Walk and the three Temple views are research controls. Sparse was never rendered. Dots denote an unmeasured combination.

| View | Earlier Editor Y MAE | Sparse | Selected |
| --- | ---: | ---: | ---: |
| Fountain | .011345 | · | .011345 |
| Aisle | .013016 | · | .013016 |
| Stairs | .000356 | · | .000356 |
| Gallery | .003351 | · | .003350 |
| Doorway | .000875 | · | .000876 |
| Frontage | · | · | .026679 |


## Before materials

Errors here use incident diffuse response Q = E/π, without receiver albedo or AO. Each family has 6,144 independent query positions. The three strata target area, a uniform choice among faces, and contact separately. Prior and trial columns compare only positions with valid answers from all listed methods, excluding legacy fallback blends. A new answer or a loss of support is counted separately.

| Held out | Paired | Y MAE | Area | Face | Contact | Y P95 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza panels](../../../logs/pre_editor/static-lighting-visibility/sModel/result.json) | 6143 | .032988 → .010892 | .013913 → .008210 | .025503 → .008972 | .059560 → .015497 | .140240 → .041193 |
| [Sponza facets](../../../logs/pre_editor/static-lighting-visibility/sFacetModel/result.json) | 6143 | .035471 → .017026 | .028834 → .017892 | .028043 → .019477 | .049532 → .013712 | .113938 → .065780 |
| [Bistro panels](../../../logs/pre_editor/static-lighting-visibility/bModel/result.json) | 1781 | .081726 → .010052 | .058787 → .009513 | .076997 → .008735 | .107677 → .011809 | .347379 → .035639 |
| [Bistro facets](../../../logs/pre_editor/static-lighting-visibility/bFacetModel/result.json) | 3884 | .094464 → .015075 | .048682 → .009330 | .074245 → .013035 | .174390 → .024549 | .415704 → .050967 |
| [Temple panels](../../../logs/pre_editor/static-lighting-visibility/tModel/result.json) | 6142 | .100993 → .019195 | .072024 → .016355 | .093556 → .018528 | .137412 → .022703 | .467315 → .072863 |
| [Temple facets](../../../logs/pre_editor/static-lighting-visibility/tFacetModel/result.json) | 6144 | .039247 → .025520 | .010420 → .008643 | .059099 → .050431 | .048222 → .017487 | .130344 → .070742 |


| Held out | Prior served | Trial served | New | Lost | New Y MAE |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Sponza panels](../../../logs/pre_editor/static-lighting-visibility/sModel/result.json) | 6144 | 6143 | 0 | 1 | · |
| [Sponza facets](../../../logs/pre_editor/static-lighting-visibility/sFacetModel/result.json) | 6144 | 6143 | 0 | 1 | · |
| [Bistro panels](../../../logs/pre_editor/static-lighting-visibility/bModel/result.json) | 1783 | 6137 | 4356 | 2 | .011299 |
| [Bistro facets](../../../logs/pre_editor/static-lighting-visibility/bFacetModel/result.json) | 3886 | 6142 | 2258 | 2 | .016669 |
| [Temple panels](../../../logs/pre_editor/static-lighting-visibility/tModel/result.json) | 6143 | 6142 | 0 | 1 | · |
| [Temple facets](../../../logs/pre_editor/static-lighting-visibility/tFacetModel/result.json) | 6144 | 6144 | 0 | 0 | · |


### Estimator uncertainty

Split compares one seed with the mean of two others at the same 6,144 test points. Repeat compares original site values against independent draws on 2,048 repeated solve sites. The two squared difference columns compare observations with a path dispersion proxy. The final two columns average products of errors to different independent estimates of the same target on common support. Their expectation discounts independent zero-mean reference noise. The original bake and the estimate being tested still contain noise. These are diagnostics for correlated surface samples. Neither a confidence interval nor a percentage attribution follows.

| Held out | Split MAE | Repeat MAE | Observed Δ² | Proxy Δ² | Prior product | Trial product |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza panels](../../../logs/pre_editor/static-lighting-visibility/sModel/result.json) | .009904 | .010717 | .000661 | .002871 | .016445 | .001982 |
| [Sponza facets](../../../logs/pre_editor/static-lighting-visibility/sFacetModel/result.json) | .021043 | .031491 | .002720 | .012696 | .010380 | .000907 |
| [Bistro panels](../../../logs/pre_editor/static-lighting-visibility/bModel/result.json) | .008735 | .010206 | .000216 | .001934 | .026274 | .000401 |
| [Bistro facets](../../../logs/pre_editor/static-lighting-visibility/bFacetModel/result.json) | .011028 | .012096 | .000303 | .003053 | .039807 | .001382 |
| [Temple panels](../../../logs/pre_editor/static-lighting-visibility/tModel/result.json) | .018714 | .021202 | .003011 | .004061 | .115060 | .003542 |
| [Temple facets](../../../logs/pre_editor/static-lighting-visibility/tFacetModel/result.json) | .036539 | .024068 | .006031 | .006896 | .009058 | .001067 |


### Regular lightmap comparisons

Only fully supported squares can answer. The paired column is the intersection with valid adaptive lookups. Contacts counts supported grid queries of 2,048. Each row compares Y MAE on the same points within that row. Temple uses the pilot’s query positions, as described in [the placement study](SAMPLING.md).

| Scene | Pitch per m | Grid hits | Paired | Contacts | Grid | Raw subdivision | Filtered |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza](../../../logs/pre_editor/static-lighting-visibility/sDensity/result.json) | 4 | 2223 | 2223 | 24 | .010112 | .009490 | .007052 |
| [Sponza](../../../logs/pre_editor/static-lighting-visibility/sDensity/result.json) | 8 | 2544 | 2544 | 69 | .009763 | .009648 | .007321 |
| [Sponza](../../../logs/pre_editor/static-lighting-visibility/sDensity/result.json) | 16 | 3078 | 3078 | 259 | .009373 | .011323 | .009240 |
| [Sponza](../../../logs/pre_editor/static-lighting-visibility/sDensity/result.json) | 32 | 3762 | 3762 | 561 | .008569 | .011939 | .010173 |
| [Bistro](../../../logs/pre_editor/static-lighting-visibility/bDensity/result.json) | 4 | 1516 | 1516 | 18 | .010245 | .008581 | .007920 |
| [Bistro](../../../logs/pre_editor/static-lighting-visibility/bDensity/result.json) | 8 | 1953 | 1953 | 68 | .010121 | .009076 | .008796 |
| [Bistro](../../../logs/pre_editor/static-lighting-visibility/bDensity/result.json) | 16 | 2586 | 2586 | 240 | .008522 | .009736 | .009536 |
| [Bistro](../../../logs/pre_editor/static-lighting-visibility/bDensity/result.json) | 32 | 3423 | 3423 | 617 | .007509 | .010061 | .009817 |
| [Temple](../../../logs/pre_editor/static-lighting-visibility/tDensity/result.json) | 4 | 1858 | 1858 | 122 | .018476 | .015510 | .013741 |
| [Temple](../../../logs/pre_editor/static-lighting-visibility/tDensity/result.json) | 8 | 2594 | 2592 | 279 | .016667 | .017299 | .016016 |
| [Temple](../../../logs/pre_editor/static-lighting-visibility/tDensity/result.json) | 16 | 3501 | 3497 | 642 | .015171 | .017134 | .015948 |
| [Temple](../../../logs/pre_editor/static-lighting-visibility/tDensity/result.json) | 32 | 4394 | 4390 | 1094 | .014967 | .017287 | .016227 |


### Direction and color

Average absolute error per RGB channel. The first five estimates and the numerical cosine integral share incident paths on the geometric hemisphere. Tilt moves the shading axis, with both signs averaged away from the normal. The compact record uses a shared tint and nine luminance coefficients. SH9 and the next nonzero band use RGB. Half isolates signed half precision. Split compares different seeds. Field includes spatial reconstruction with filtered RGB samples and independent rays. The angular comparisons do not evaluate a glossy BRDF.

| Scene | Tilt | Normal only | Compact | SH9 | Half | Add band 4 | Split | Field |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza](../../../logs/pre_editor/static-lighting-visibility/sAngles/result.json) | 0° | .000000 | .000073 | .000000 | .000048 | .000000 | .010016 | .011637 |
| [Sponza](../../../logs/pre_editor/static-lighting-visibility/sAngles/result.json) | 20° | .043321 | .012107 | .004268 | .004268 | .001967 | .010229 | .012934 |
| [Sponza](../../../logs/pre_editor/static-lighting-visibility/sAngles/result.json) | 45° | .100208 | .020991 | .006178 | .006177 | .001766 | .010081 | .013308 |
| [Sponza](../../../logs/pre_editor/static-lighting-visibility/sAngles/result.json) | 75° | .182109 | .022790 | .004506 | .004506 | .001744 | .008440 | .010284 |
| [Bistro](../../../logs/pre_editor/static-lighting-visibility/bAngles/result.json) | 0° | .000000 | .000073 | .000000 | .000048 | .000000 | .008952 | .011296 |
| [Bistro](../../../logs/pre_editor/static-lighting-visibility/bAngles/result.json) | 20° | .062182 | .010939 | .007130 | .007131 | .002925 | .009189 | .014460 |
| [Bistro](../../../logs/pre_editor/static-lighting-visibility/bAngles/result.json) | 45° | .130896 | .018514 | .010346 | .010346 | .003073 | .009322 | .015922 |
| [Bistro](../../../logs/pre_editor/static-lighting-visibility/bAngles/result.json) | 75° | .205611 | .018688 | .007849 | .007849 | .002908 | .008419 | .012399 |
| [Temple](../../../logs/pre_editor/static-lighting-visibility/tAngles/result.json) | 0° | .000000 | .000038 | .000000 | .000028 | .000000 | .018569 | .018918 |
| [Temple](../../../logs/pre_editor/static-lighting-visibility/tAngles/result.json) | 20° | .036813 | .004385 | .003958 | .003958 | .001732 | .018712 | .019604 |
| [Temple](../../../logs/pre_editor/static-lighting-visibility/tAngles/result.json) | 45° | .073655 | .006071 | .005003 | .005004 | .001576 | .018442 | .018888 |
| [Temple](../../../logs/pre_editor/static-lighting-visibility/tAngles/result.json) | 75° | .110034 | .005577 | .004015 | .004015 | .001555 | .015896 | .015686 |


### Hierarchical sharing

Each entry gives distinct coefficient vectors needed by the queries, then Y MAE. The [hierarchy](hierarchy.py) walks one-metre dyadic cells down to 1/64 m within each plane. A parent must contain mutually compatible taps for their full interpolation footprints and preserve zero-energy boundaries. Geometry shares all such groups. Noise also requires normal Y agreement within twice the estimated dispersion of the difference from the mean. Bound instead limits the worst possible directional RGB deviation, per channel, to .025 times each member’s normal Y. It uses the SH addition theorem and the coefficient norm. No change in geometric lookup or support is allowed. Filtered uses the one-pass directed estimator at fine resolution. Untouched cells, address storage, index traffic and runtime savings are outside this comparison.

| Scene | Queries | Fine | Geometry | Noise | Bound | Filtered |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza](../../../logs/pre_editor/static-lighting-visibility/sTree/result.json) | 6143 | 18229 / .012026 | 15161 / .012524 | 15521 / .011460 | 17501 / .011967 | 18229 / .010892 |
| [Bistro](../../../logs/pre_editor/static-lighting-visibility/bTree/result.json) | 6137 | 18266 / .010895 | 15013 / .012898 | 15502 / .010880 | 18057 / .010868 | 18266 / .010937 |
| [Temple](../../../logs/pre_editor/static-lighting-visibility/tTree/result.json) | 6142 | 18343 / .020963 | 15475 / .022179 | 16006 / .020244 | 18338 / .020963 | 18343 / .019195 |
