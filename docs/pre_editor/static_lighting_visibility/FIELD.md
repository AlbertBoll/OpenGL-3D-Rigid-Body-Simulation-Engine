# Independent checks at actual surfaces

[Owner review](../STATIC_LIGHTING_VISIBILITY_OWNER_REVIEW.md) · [Sampling](SAMPLING.md) · [Geometry](CONTACTS.md) · [Rendered results](COMPARISONS.md)

Final in the first tables means the first volume-checked field, before the additional [obstruction and recovery experiments](CONTACTS.md). The recovery tables below identify the revised field separately. Bistro’s added owners have [separate tests](DETAILS.md).

## Position and clip distance

Every row uses 2,048 sites at a common seed and direction sequence. Small selects the tightest gaps that need new sites. Random selects from the rest of the moved positions. Unchanged uses clear positions. Gaps are medians in µm. The three Y means correspond to the original origin, moved origin and moved origin with a 1 µm near clip. Absolute changes in the same order isolate displacement, clipping and their combination. Large counts combined changes above .05. These measure sensitivity before shading, with no reference in the comparison.

| Set | Gap | Original | Moved | Near | Move MAE | Clip MAE | Combined | Large |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza small](../../../logs/pre_editor/static-lighting-visibility/sDifferences/paired.json) | 180.887390 | .335735 | .181102 | .138351 | .160963 | .045853 | .204017 | 685 |
| [Sponza random](../../../logs/pre_editor/static-lighting-visibility/sDifferences/paired.json) | 762.856781 | .230101 | .143384 | .141453 | .094502 | .003067 | .096946 | 413 |
| [Sponza unchanged](../../../logs/pre_editor/static-lighting-visibility/sDifferences/paired.json) | — | .682953 | .682953 | .682864 | .000000 | .000630 | .000630 | 1 |
| [Bistro small](../../../logs/pre_editor/static-lighting-visibility/bDifferences/paired.json) | 51.420980 | .313086 | .303147 | .156842 | .016670 | .147655 | .157661 | 1083 |
| [Bistro random](../../../logs/pre_editor/static-lighting-visibility/bDifferences/paired.json) | 666.085022 | .317029 | .185899 | .130481 | .135319 | .057199 | .191052 | 1026 |
| [Bistro unchanged](../../../logs/pre_editor/static-lighting-visibility/bDifferences/paired.json) | — | .556062 | .556062 | .555825 | .000000 | .001418 | .001418 | 1 |
| [Temple small](../../../logs/pre_editor/static-lighting-visibility/tDifferences/paired.json) | 60.527027 | .180604 | .172292 | .099625 | .016338 | .092661 | .104017 | 824 |
| [Temple random](../../../logs/pre_editor/static-lighting-visibility/tDifferences/paired.json) | 669.850311 | .178310 | .142352 | .109331 | .059707 | .041085 | .098354 | 755 |
| [Temple unchanged](../../../logs/pre_editor/static-lighting-visibility/tDifferences/paired.json) | — | .168685 | .168685 | .168554 | .000000 | .001567 | .001567 | 5 |


## Coverage and common points

Project the original [held receivers](evaluation_points.cpp) to their triangles and check the shorter ray origin. Outside means the projection landed outside its triangle. Unsafe includes a blocked short lift or failed numerical clearance. Missing had no face. Among the rest, joint, lost, new and neither compare the prior subdivision with the later packed generation. A trial that discards difficult points can change the mean. The columns below keep the denominators explicit.

| Surface | Requested | Outside | Unsafe | Missing | Usable | Joint | Lost | New | Neither |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza Panels](../../../logs/pre_editor/static-lighting-visibility/sHeldFinal/score.json) | 6144 | 1 | 6 | 0 | 6137 | 5820 | 316 | 1 | 0 |
| [Sponza Facets](../../../logs/pre_editor/static-lighting-visibility/sHeldFinal/score.json) | 6144 | 2 | 0 | 0 | 6142 | 5829 | 312 | 0 | 1 |
| [Sponza Partitions](../../../logs/pre_editor/static-lighting-visibility/sHeldFinal/score.json) | 6144 | 0 | 3 | 0 | 6141 | 5924 | 203 | 0 | 14 |
| [Bistro Panels](../../../logs/pre_editor/static-lighting-visibility/bHeldFinal/score.json) | 6144 | 18 | 40 | 0 | 6086 | 5856 | 229 | 0 | 1 |
| [Bistro Facets](../../../logs/pre_editor/static-lighting-visibility/bHeldFinal/score.json) | 6144 | 2 | 5 | 0 | 6137 | 5825 | 312 | 0 | 0 |
| [Bistro Cutouts](../../../logs/pre_editor/static-lighting-visibility/bHeldFinal/score.json) | 7171 | 0 | 203 | 0 | 6968 | 6532 | 39 | 169 | 228 |
| [Bistro Solids](../../../logs/pre_editor/static-lighting-visibility/bHeldFinal/score.json) | 10240 | 0 | 0 | 0 | 10240 | 10128 | 53 | 29 | 30 |
| [Temple Panels](../../../logs/pre_editor/static-lighting-visibility/tHeldFinal/score.json) | 6144 | 13 | 114 | 1 | 6016 | 5787 | 225 | 0 | 4 |
| [Temple Facets](../../../logs/pre_editor/static-lighting-visibility/tHeldFinal/score.json) | 6144 | 0 | 5 | 0 | 6139 | 5892 | 246 | 0 | 1 |


Compare Q = E/π along the geometric normal. All errors below use linear Y, with lower absolute errors preferred. Base and Final use only complete answers shared by GELM, the earlier trial and the final field. The second comparison needs only the two new fields. The last comparison restricts those to positions where the original lift crossed a surface. Repeat measures absolute disagreement over independent paths at all old crossings plus 2,048 random clear controls per scene. A dash means no comparable answer. The [reader](packed_test.py) decodes the actual payload. The final rows here exclude later Bistro extensions which have separate tests in [Details](DETAILS.md).

| Surface | All three | Base | Final | Both | Earlier | Final | Crossed | Earlier | Final | Repeat |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza Panels](../../../logs/pre_editor/static-lighting-visibility/sHeldFinal/score.json) | 5820 | .030154 | .012990 | 5820 | .013261 | .012990 | 28 | .074262 | .010222 | .010337 |
| [Sponza Facets](../../../logs/pre_editor/static-lighting-visibility/sHeldFinal/score.json) | 5829 | .039629 | .022205 | 5829 | .022335 | .022205 | 30 | .110661 | .010422 | .020595 |
| [Sponza Partitions](../../../logs/pre_editor/static-lighting-visibility/sHeldFinal/score.json) | 5924 | .047251 | .018565 | 5924 | .019476 | .018565 | 88 | .077002 | .011133 | .011392 |
| [Bistro Panels](../../../logs/pre_editor/static-lighting-visibility/bHeldFinal/score.json) | 1699 | .080085 | .011799 | 5856 | .015466 | .012960 | 73 | .214121 | .006044 | .008766 |
| [Bistro Facets](../../../logs/pre_editor/static-lighting-visibility/bHeldFinal/score.json) | 3753 | .094278 | .017651 | 5825 | .020923 | .017895 | 73 | .240626 | .024807 | .010059 |
| [Bistro Cutouts](../../../logs/pre_editor/static-lighting-visibility/bHeldFinal/score.json) | — | — | — | 6532 | .025563 | .025380 | 13 | .037631 | .000668 | .006491 |
| [Bistro Solids](../../../logs/pre_editor/static-lighting-visibility/bHeldFinal/score.json) | — | — | — | 10128 | .018436 | .014238 | 308 | .127600 | .002392 | .004976 |
| [Temple Panels](../../../logs/pre_editor/static-lighting-visibility/tHeldFinal/score.json) | 5787 | .103253 | .022990 | 5787 | .022879 | .022990 | 38 | .087494 | .052238 | .021262 |
| [Temple Facets](../../../logs/pre_editor/static-lighting-visibility/tHeldFinal/score.json) | 5892 | .029071 | .018109 | 5892 | .020294 | .018109 | 146 | .107455 | .016287 | .020789 |


Dark restricts to held mean Y ≤.01. This conditioning itself depends on the noisy reference. The final four columns use all joint answers and include every extreme path.

| Surface | Dark | Earlier | Final | Earlier P95 | Final P95 | Earlier max | Final max |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza Panels](../../../logs/pre_editor/static-lighting-visibility/sHeldFinal/score.json) | 1518 | .002957 | .002136 | .056995 | .056601 | 1.358284 | 1.358492 |
| [Sponza Facets](../../../logs/pre_editor/static-lighting-visibility/sHeldFinal/score.json) | 902 | .001720 | .001501 | .089190 | .091222 | 1.021676 | 1.021243 |
| [Sponza Partitions](../../../logs/pre_editor/static-lighting-visibility/sHeldFinal/score.json) | 1270 | .002505 | .001354 | .094428 | .092020 | 1.119012 | .840092 |
| [Bistro Panels](../../../logs/pre_editor/static-lighting-visibility/bHeldFinal/score.json) | 285 | .024740 | .002547 | .046660 | .042371 | 2.129938 | 1.125977 |
| [Bistro Facets](../../../logs/pre_editor/static-lighting-visibility/bHeldFinal/score.json) | 145 | .017134 | .003531 | .061450 | .056561 | 1.931798 | .865544 |
| [Bistro Cutouts](../../../logs/pre_editor/static-lighting-visibility/bHeldFinal/score.json) | 1819 | .004680 | .004158 | .111420 | .109115 | 1.353094 | 1.353094 |
| [Bistro Solids](../../../logs/pre_editor/static-lighting-visibility/bHeldFinal/score.json) | 1272 | .031816 | .001699 | .074628 | .050201 | .739187 | .594832 |
| [Temple Panels](../../../logs/pre_editor/static-lighting-visibility/tHeldFinal/score.json) | 520 | .004286 | .003295 | .085415 | .085808 | 1.143571 | 1.568398 |
| [Temple Facets](../../../logs/pre_editor/static-lighting-visibility/tHeldFinal/score.json) | 382 | .007899 | .001920 | .102851 | .086538 | .934547 | .920305 |


## Recovery on independent surfaces

Among usable positions, count how many had a complete base GELM answer, an initial checked answer and a revised answer. New counts recovered sites. Starting with the base-only column, each MAE uses **every complete base** position and retains that answer on a miss. Early uses the first subdivision. Checked additionally certifies the lifted footprint and revises the solver origin. Revised adds independent support on rejected triangles and splits Sponza partitions. This tests the base level before material response, filtering or other providers. It does not model an unsupported back side as black.

| Surface | Usable | Base | Checked | New | Revised | Base MAE | Early | Checked | Revised |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza Panels](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | 6137 | 6137 | 5821 | 142 | 5963 | .034455 | .015001 | .018178 | .016577 |
| [Sponza Facets](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | 6142 | 6142 | 5829 | 130 | 5959 | .041300 | .024487 | .024764 | .024022 |
| [Sponza Partitions](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | 6141 | 6141 | 5924 | 0 | 5924 | .047539 | .020203 | .019866 | .019464 |
| [Bistro Panels](../../../logs/pre_editor/static-lighting-visibility/bGapTest/result.json) | 6086 | 1774 | 5856 | 92 | 5948 | .084019 | .014364 | .018620 | .016866 |
| [Bistro Facets](../../../logs/pre_editor/static-lighting-visibility/bGapTest/result.json) | 6137 | 3882 | 5825 | 104 | 5929 | .096284 | .019386 | .022203 | .020839 |
| [Temple Panels](../../../logs/pre_editor/static-lighting-visibility/tGapTest/result.json) | 6016 | 6016 | 5787 | 86 | 5873 | .103972 | .023673 | .026764 | .025780 |
| [Temple Facets](../../../logs/pre_editor/static-lighting-visibility/tGapTest/result.json) | 6139 | 6139 | 5892 | 102 | 5994 | .029332 | .020909 | .018811 | .018579 |


This comparison includes recoveries **without** a complete base. It measures recovered panel and facet positions directly against the early estimate where both have a value. No base means the GELM probe was incomplete. Counts can overlap. Gains and losses ignore absolute error changes of .0001 or less.

| Surface | New | Count | Paired | Early | Revised | Early max | Revised max | Gain | Loss |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza Panels](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | all | 142 | 142 | .030558 | .016014 | 1.730127 | .171549 | 63 | 72 |
| [Sponza Panels](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | crossed | 22 | 22 | .124894 | .013480 | 1.730127 | .121678 | 11 | 11 |
| [Sponza Facets](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | all | 130 | 130 | .041343 | .016766 | 1.688330 | .179598 | 67 | 62 |
| [Sponza Facets](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | crossed | 22 | 22 | .136105 | .013688 | 1.688330 | .128699 | 17 | 5 |
| [Bistro Panels](../../../logs/pre_editor/static-lighting-visibility/bGapTest/result.json) | all | 92 | 92 | .068146 | .007158 | 1.214617 | .067180 | 51 | 36 |
| [Bistro Panels](../../../logs/pre_editor/static-lighting-visibility/bGapTest/result.json) | crossed | 26 | 26 | .216549 | .002420 | 1.214617 | .012802 | 23 | 1 |
| [Bistro Panels](../../../logs/pre_editor/static-lighting-visibility/bGapTest/result.json) | no base | 65 | 65 | .083206 | .007272 | 1.214617 | .067180 | 37 | 25 |
| [Bistro Facets](../../../logs/pre_editor/static-lighting-visibility/bGapTest/result.json) | all | 104 | 104 | .076327 | .012337 | 2.310827 | .073937 | 48 | 54 |
| [Bistro Facets](../../../logs/pre_editor/static-lighting-visibility/bGapTest/result.json) | crossed | 15 | 15 | .418957 | .009849 | 2.310827 | .041930 | 11 | 3 |
| [Bistro Facets](../../../logs/pre_editor/static-lighting-visibility/bGapTest/result.json) | no base | 61 | 61 | .100235 | .011143 | 2.310827 | .073937 | 35 | 25 |
| [Temple Panels](../../../logs/pre_editor/static-lighting-visibility/tGapTest/result.json) | all | 86 | 85 | .033596 | .013136 | .833336 | .097366 | 42 | 39 |
| [Temple Panels](../../../logs/pre_editor/static-lighting-visibility/tGapTest/result.json) | crossed | 20 | 20 | .052917 | .008995 | .261523 | .026554 | 13 | 7 |
| [Temple Facets](../../../logs/pre_editor/static-lighting-visibility/tGapTest/result.json) | all | 102 | 102 | .045022 | .016255 | 1.097794 | .241420 | 62 | 37 |
| [Temple Facets](../../../logs/pre_editor/static-lighting-visibility/tGapTest/result.json) | crossed | 33 | 33 | .093664 | .019282 | 1.097794 | .201308 | 29 | 3 |


On complete base positions where the answer changed, crossed restricts to an original lift crossing. Dim restricts to reference Y ≤ .01. These subsets may overlap. Gains and losses need a change in absolute error above .0001. The [comparator](gaps.py) also checks that the revision preserved all previously supported answers outside the split partition domain.

| Surface | Changed | Count | Gain | Loss | Checked | Revised | Checked P95 | Revised P95 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza Panels](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | all | 142 | 85 | 51 | .085180 | .016014 | .399759 | .084335 |
| [Sponza Panels](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | crossed | 22 | 10 | 12 | .093375 | .013480 | .174054 | .065304 |
| [Sponza Panels](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | dim | 59 | 31 | 23 | .003347 | .001839 | .015833 | .004887 |
| [Sponza Facets](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | all | 130 | 83 | 44 | .051832 | .016766 | .163149 | .056054 |
| [Sponza Facets](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | crossed | 22 | 19 | 2 | .133669 | .013688 | .596857 | .041049 |
| [Sponza Facets](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | dim | 9 | 4 | 5 | .185330 | .001151 | .982799 | .003451 |
| [Sponza Partitions](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | all | 191 | 99 | 86 | .029015 | .016074 | .102975 | .084045 |
| [Sponza Partitions](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | crossed | 1 | 1 | 0 | .023735 | .018369 | .023735 | .018369 |
| [Sponza Partitions](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | dim | 51 | 23 | 23 | .001885 | .001585 | .004574 | .005483 |
| [Bistro Panels](../../../logs/pre_editor/static-lighting-visibility/bGapTest/result.json) | all | 27 | 24 | 3 | .122128 | .006883 | .452755 | .025460 |
| [Bistro Panels](../../../logs/pre_editor/static-lighting-visibility/bGapTest/result.json) | crossed | 10 | 10 | 0 | .262112 | .001965 | .626609 | .005877 |
| [Bistro Panels](../../../logs/pre_editor/static-lighting-visibility/bGapTest/result.json) | dim | 9 | 9 | 0 | .246147 | .000716 | .640528 | .002402 |
| [Bistro Facets](../../../logs/pre_editor/static-lighting-visibility/bGapTest/result.json) | all | 43 | 33 | 10 | .137210 | .014031 | .500159 | .039355 |
| [Bistro Facets](../../../logs/pre_editor/static-lighting-visibility/bGapTest/result.json) | crossed | 6 | 6 | 0 | .254384 | .000557 | .706307 | .001534 |
| [Bistro Facets](../../../logs/pre_editor/static-lighting-visibility/bGapTest/result.json) | dim | 5 | 5 | 0 | .130930 | .000374 | .204637 | .001290 |
| [Temple Panels](../../../logs/pre_editor/static-lighting-visibility/tGapTest/result.json) | all | 86 | 50 | 35 | .090017 | .021187 | .271436 | .047046 |
| [Temple Panels](../../../logs/pre_editor/static-lighting-visibility/tGapTest/result.json) | crossed | 20 | 13 | 7 | .122434 | .008995 | .290324 | .021957 |
| [Temple Panels](../../../logs/pre_editor/static-lighting-visibility/tGapTest/result.json) | dim | 7 | 5 | 1 | .268377 | .000816 | 1.225329 | .003842 |
| [Temple Facets](../../../logs/pre_editor/static-lighting-visibility/tGapTest/result.json) | all | 102 | 65 | 33 | .030198 | .016255 | .078733 | .058408 |
| [Temple Facets](../../../logs/pre_editor/static-lighting-visibility/tGapTest/result.json) | crossed | 33 | 21 | 11 | .026955 | .019282 | .093837 | .122861 |
| [Temple Facets](../../../logs/pre_editor/static-lighting-visibility/tGapTest/result.json) | dim | 6 | 4 | 2 | .007398 | .003024 | .026416 | .011513 |


Tails use every complete base position. Hot counts Y above .1 where the reference is below .01. Black counts the converse. Treat small counts and maxima as observations sensitive to reference noise.

| Surface | Checked P95 | Revised P95 | Checked max | Revised max | Hot | Revised | Black | Revised |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza Panels](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | .065651 | .064430 | 1.629120 | 1.629120 | 6 | 6 | 0 | 0 |
| [Sponza Facets](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | .094749 | .093321 | 1.643862 | 1.643862 | 8 | 7 | 0 | 0 |
| [Sponza Partitions](../../../logs/pre_editor/static-lighting-visibility/sGapTest/result.json) | .096671 | .095796 | 1.525373 | 1.525373 | 1 | 1 | 1 | 1 |
| [Bistro Panels](../../../logs/pre_editor/static-lighting-visibility/bGapTest/result.json) | .053710 | .047597 | 1.310222 | 1.310222 | 19 | 13 | 0 | 0 |
| [Bistro Facets](../../../logs/pre_editor/static-lighting-visibility/bGapTest/result.json) | .067277 | .062555 | 1.123210 | 1.123210 | 4 | 2 | 1 | 0 |
| [Temple Panels](../../../logs/pre_editor/static-lighting-visibility/tGapTest/result.json) | .094910 | .091456 | 3.020758 | 3.020758 | 5 | 4 | 0 | 0 |
| [Temple Facets](../../../logs/pre_editor/static-lighting-visibility/tGapTest/result.json) | .090315 | .090315 | .920305 | .920305 | 0 | 0 | 3 | 3 |


## Sensitivity to the Temple reference

All usable Temple points get the same eight additional sets of 2,048 paths. No sample from these sets contributes to a bake. Each row uses the intersection for the two named estimates. These rows use the revised field including recovery. Δ is revised MAE minus comparison MAE. Median replaces the reference mean by the median for this diagnostic only. Low and High are the extreme differences using a single repeat. Bound is the largest possible change in the paired difference from changing any one reference. Noise is the absolute disagreement between the two four-repeat means.

| Surface | Compare | Both | Compare MAE | Revised | Δ | Median | Low | High | Bound | Noise |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Panels](../../../logs/pre_editor/static-lighting-visibility/tStability2/results.json) | earlier | 5872 | .017711 | .017876 | .000165 | .000125 | -0.000255 | .000113 | .000363 | .010617 |
| [Panels](../../../logs/pre_editor/static-lighting-visibility/tStability2/results.json) | base | 5873 | .100043 | .017992 | -0.082051 | -0.081802 | -0.079808 | -0.078580 | .001442 | .010620 |
| [Facets](../../../logs/pre_editor/static-lighting-visibility/tStability2/results.json) | earlier | 5994 | .014061 | .011703 | -0.002357 | -0.002414 | -0.002589 | -0.002219 | .000368 | .011378 |
| [Facets](../../../logs/pre_editor/static-lighting-visibility/tStability2/results.json) | base | 5994 | .024794 | .011703 | -0.013091 | -0.012269 | -0.011553 | -0.010729 | .000853 | .011378 |


## Identical data and changes

Replaced counts new positions requiring rays. Extra counts re-evaluations for rare paths, including every use of a shared origin. Stable identifies rows proven equal to prior signed RGB half values before any additional coding. Changed counts rows with at least one different coefficient. Mean change is absolute Y difference at the geometric normal. Alone counts effective sample count at or below 1.00001. Leaf addresses use individual samples, with no old value for new sites.

| Surface | Points | Replaced | Extra | Stable | Changed | Mean change | Alone |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza Panels](../../../logs/pre_editor/static-lighting-visibility/sRelit/companion.json) | 1028733 | 17785 | 1 | 544085 | 469681 | .003215 | 97443 |
| [Sponza Facets](../../../logs/pre_editor/static-lighting-visibility/sRelit/companion.json) | 306434 | 1152 | 0 | 104623 | 191391 | .004970 | 35839 |
| [Sponza Partitions](../../../logs/pre_editor/static-lighting-visibility/sRelit/companion.json) | 1630738 | 391326 | 3 | 1239409 | — | — | — |
| [Bistro Panels](../../../logs/pre_editor/static-lighting-visibility/bRelit/companion.json) | 1724900 | 39504 | 0 | 591494 | 1101439 | .007643 | 256649 |
| [Bistro Facets](../../../logs/pre_editor/static-lighting-visibility/bRelit/companion.json) | 431880 | 7723 | 0 | 275065 | 137682 | .004411 | 12092 |
| [Temple Panels](../../../logs/pre_editor/static-lighting-visibility/tRelit/companion.json) | 2636148 | 36435 | 21 | 739553 | 1787864 | .007287 | 415376 |
| [Temple Facets](../../../logs/pre_editor/static-lighting-visibility/tRelit/companion.json) | 2589691 | 31984 | 315 | 1338937 | 1210170 | .004937 | 133627 |


## Additional samples

The [rare path trial](SAMPLING.md#when-one-incident-path-dominates) separates the broad pilot from the narrower rule. Extra counts additional batches of 2,048 rays used for the estimate. Before and after compare only selected sites with 64 independent batches. Shift averages the signed change across the entire group. The last columns compare the next 32 highest peaks and 32 random controls against independent batches. Band names the separate [second selection](SAMPLING.md#testing-the-next-band-without-clamping-a-highlight), which keeps the first updates and excludes them from its own selection. Only groups with applied changes appear.

| Group | Candidates | Pilot | Selected | Extra | Before | After | Shift | Next | Random |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza reuse panels](../../../logs/pre_editor/static-lighting-visibility/sRefined/results.json) | 1010948 | 2 | 1 | 191 | 4.578956 | .000566 | -0.000005 | .435954 | .006746 |
| [Sponza reuse partitions](../../../logs/pre_editor/static-lighting-visibility/sRefined/results.json) | 1214476 | 5 | 3 | 9149 | 75.671722 | .393738 | -0.000186 | .711733 | .016956 |
| [Temple reuse panels](../../../logs/pre_editor/static-lighting-visibility/tRefined/results.json) | 2599713 | 143 | 12 | 49844 | 72.943336 | .585456 | -0.000335 | 2.849060 | .009052 |
| [Temple reuse facets](../../../logs/pre_editor/static-lighting-visibility/tRefined/results.json) | 2557707 | 14432 | 31 | 232609 | 43.401246 | .033717 | -0.000526 | 2.389147 | .012122 |
| [Temple near panels](../../../logs/pre_editor/static-lighting-visibility/tNewRefined/results.json) | 36435 | 5 | 1 | 21247 | 154.140514 | .122143 | -0.004227 | .304769 | .007874 |
| [Temple near facets](../../../logs/pre_editor/static-lighting-visibility/tNewRefined/results.json) | 31984 | 117 | 1 | 5055 | 22.051722 | .057647 | -0.000691 | .668122 | .015480 |
| [Temple band reuse panels](../../../logs/pre_editor/static-lighting-visibility/tBand/results.json) | 2599713 | 143 | 7 | 2425 | 4.942232 | .681274 | -0.000012 | 2.320046 | .030079 |
| [Temple band reuse facets](../../../logs/pre_editor/static-lighting-visibility/tBand/results.json) | 2557707 | 14432 | 275 | 75885 | 1.345603 | .023410 | -0.000144 | 1.131653 | .018420 |
| [Temple band near panels](../../../logs/pre_editor/static-lighting-visibility/tNearBand/results.json) | 36435 | 5 | 1 | 447 | 2.889709 | .005568 | -0.000079 | .300356 | .012135 |
| [Temple band near facets](../../../logs/pre_editor/static-lighting-visibility/tNearBand/results.json) | 31984 | 117 | 8 | 2104 | .946437 | .019704 | -0.000235 | .548374 | .016345 |
| [Temple band recovered](../../../logs/pre_editor/static-lighting-visibility/tIsleBand/results.json) | 135884 | 46 | 2 | 1470 | 8.345827 | .011319 | -0.000123 | 1.057435 | .028626 |


## Additional directional encoding error

Compare the smaller representation directly against signed half RGB SH9 at every stored point. Use the incident normal and a separately seeded 55° tilt. Dark RGB is evaluated where the half representation gives Y ≤.01. Lit zeros counts exact black results that now exceed .00001. These are field diagnostics. Shading and spatial errors enter the rendered results separately.

| Domain | Axis | Points | RGB MAE | Y MAE | Y bias | Max Y error | Dark RGB | Lit zeros |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza Panels](../../../logs/pre_editor/static-lighting-visibility/sRelit/companion.json) | incident | 1028733 | .000915 | .000191 | -0.000009 | .004245 | .000005 | 0 |
| [Sponza Panels](../../../logs/pre_editor/static-lighting-visibility/sRelit/companion.json) | tilted | 1028733 | .001589 | .000465 | .000021 | .012878 | .000018 | 24 |
| [Sponza Facets](../../../logs/pre_editor/static-lighting-visibility/sRelit/companion.json) | incident | 306434 | .001893 | .000442 | .000002 | .003811 | .000007 | 0 |
| [Sponza Facets](../../../logs/pre_editor/static-lighting-visibility/sRelit/companion.json) | tilted | 306434 | .006198 | .001330 | .000016 | .010189 | .000025 | 0 |
| [Sponza Partitions](../../../logs/pre_editor/static-lighting-visibility/sRelit/companion.json) | incident | 1630738 | .000567 | .000144 | .000001 | .008090 | .000005 | 0 |
| [Sponza Partitions](../../../logs/pre_editor/static-lighting-visibility/sRelit/companion.json) | tilted | 1630738 | .001688 | .000408 | .000003 | .017872 | .000025 | 111 |
