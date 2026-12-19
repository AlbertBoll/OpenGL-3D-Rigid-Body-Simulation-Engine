# When a valid surface sample lights the wrong pixel

[Owner review](../STATIC_LIGHTING_VISIBILITY_OWNER_REVIEW.md) · [Surface method](SAMPLING.md) · [Sponza](index.html#Sponza/recess) · [Second view](index.html#Aisle/recess)

![Three narrow strips in Sponza showing the approved lighting, centroid error, sample correction and matched Cycles](../../../logs/pre_editor/static-lighting-visibility/tinyLines/details.png)

*Left to right, approved delivery, the joined lighting at the covered centroid, a lookup at the actual sample and the Cycles reference. The first two strips show the base of the fountain. The last shows the second camera. Look just above the floor for discontinuous yellow lines. [Native coordinates and hashes](../../../logs/pre_editor/static-lighting-visibility/tinyLines/layout.json).*

The geometry checks found no blocked links in the retained validation sets. The first real images nevertheless had **new bright lines**. Per-sector visibility applies at the point where the field is evaluated. A fragment covering several MSAA samples can evaluate the wall on one side of the floor and contribute color only to samples on the other side. Both sides can belong to the very same wall triangle.

## Following the light to individual samples

The [observation shader](sample_probe.py) separately outputs the final primitive, the actual driver sample position and reconstructed diffuse energy on each slot of a four-sample target. Multiplying a single slot by four counters the hardware resolve for this diagnostic. [Geometry replay](sample_edges.py) intersects those rays with the actual final triangles using the captured camera. [Observations](../../../logs/pre_editor/static-lighting-visibility/sEdge1/observations.json) preserve the individual values, depths, interpolation taps and corresponding beauty pixels.

| Pixel, top left origin | Visible slots | Diffuse incident Y at centroid → actual sample | Resolved beauty Y at centroid → sample |
| --- | --- | --- | --- |
| 577, 850 | Floor 0–1 and wall 2–3 | Wall .3123 → .0429, .0429 | .044820 → .006475 |
| 854, 816 | Floor 0–1 and return wall 2–3 | Wall .2096 → .0054, .0051 | .029261 → .000830 |
| 660, 805 | Original lighting only | No new support on any slot | .044362 → .044362 |
| 402, 855 | Same wall on all four | .0429 → .0428–.0430 | .010063 → .010064 |

At the first two pixels, the wall still contains the center in barycentric coordinates. The center is behind the floor along the viewing ray. The visibly bright error is a consequence of the support discontinuity and the use of a shared address. Merely keeping the lookup within the source triangle does not solve it.

## Cheaper alternatives that failed

The [ordinary mask experiment](coverage_probe.py) chooses a covered slot when the primitive does not cover all four. The [post-depth version](post_depth.py) also uses the optional [Khronos ARB_post_depth_coverage extension](https://registry.khronos.org/OpenGL/extensions/ARB/ARB_post_depth_coverage.txt) on the opaque mapped program to get the mask after early tests. [Private assembly](post_interface.py) puts the extension directive before injected declarations. Neither mask guarantees final ownership. A later draw can cover samples after this shader runs. A mask can also span both sides of a discontinuity. The recorded slot channels in these two experiments encode **resolved contributions** and may mix masks. Only the forced per-sample observation isolates a slot.

For diagnosis count a pixel when its display luminance exceeds both neighbors on at least one axis by ≥12 codes, it exceeds matched Cycles by ≥12, and the reference prominence is <3. The stronger subset requires ≥36 prominence in the engine. Evaluate inside fixed strips excluding the frame perimeter. Apply identical exposure and transform to every input. This test can include genuine geometry and denoising differences. The adjacent columns and point replays matter more than the absolute count.

| Sponza strip (310,786)–(874,871) | Ridges | Strong subset |
| --- | ---: | ---: |
| Approved | 24 | 14 |
| New panel and facet support at centroid | 345 | 202 |
| Pixel center | 421 | 279 |
| First available slot on new support, ordinary mask | 345 | 202 |
| Last available slot on new support, ordinary mask | 426 | 288 |
| First available slot on new support, post-depth | 346 | 202 |
| Last available slot on new support, post-depth | 335 | 197 |
| First available slot on both lookups, post-depth | 343 | 199 |
| Actual sample on new support only | 27 | 16 |
| Actual sample on new and legacy lookups | 24 | 13 |

[Detector](spikes.py) · [Coverage](../../../logs/pre_editor/static-lighting-visibility/sPickPeaks/result.json) · [Post-depth](../../../logs/pre_editor/static-lighting-visibility/sPostPeaks/result.json) · [Individual samples](../../../logs/pre_editor/static-lighting-visibility/sRidges/result.json) · [Aisle](../../../logs/pre_editor/static-lighting-visibility/sRidgesA/result.json)

The second camera, (1000,795)–(1700,919), gives 59 → 248 → 57 for approved, centroid and actual samples on both lookups. In the [Release shader](address.py), the explicit sample number requests sample-frequency shading on mapped programs. The address change is confined to the two static-lighting lookups. Real invocation frequency can also affect other shading, derivatives and rounding. The diagnostic switch retains the same invocation frequency when comparing addresses. These are different controls. A future cheaper solution needs an equally convincing test of final sample ownership, including motion and crossed geometry.

## Editor comparison at the fountain

![Approved, High Fidelity and reference at the fountain, stone floor and sunlit pillar](../../../logs/pre_editor/static-lighting-visibility/fountainFinal/details.png)

*Native crops of approved delivery, saved-quality render path and matched Cycles, from left to right. [Locations](../../../logs/pre_editor/static-lighting-visibility/fountainFinal/layout.json) · [Full frame and all controls](index.html#Sponza/full) · [HDR results](../../../logs/pre_editor/static-lighting-visibility/atlasFountain/metrics.json) · [Ridge test](../../../logs/pre_editor/static-lighting-visibility/sFinalPeaks/result.json).*

The [final Editor capture](../../../logs/pre_editor/static-lighting-visibility/qVisits/qS2/editor/resolved.fp16) brings the recess from 24 flagged bright points, 14 intense, to 16 and 8. The initial joint method had 345 and 202. Across the frame the approved 2,957 bright flags fall to 2,772 and the 544 intense ones to 386. **Bright flags in dark areas rise from 868 to 882** at the same time. The upper row still has small isolated points. The inlaid floor looks closer in tone, though the fine texture and relief remain noticeably sharper than in the reference. The pillar's sunlit face remains too bright in places.

| Region | Approved Y MAE | Joint · centroid | Joint · sample | Editor |
| --- | ---: | ---: | ---: | ---: |
| Full | .011698 | .011507 | .011500 | .011345 |
| Fountain | .000486 | .000415 | .000413 | .000412 |
| Recess | .000709 | .000776 | .000649 | .000652 |
| Shaded floor | .002929 | .002386 | .002385 | .002383 |
| Stone wall | .000746 | .000545 | .000546 | .000541 |
| Arch | .002258 | .001866 | .001852 | .001991 |
| Pillar | .065656 | .065177 | .065194 | .064776 |

These changes are modest across the whole image. The largest practical gain from sample evaluation here is preventing severe new defects on a surface split. Static lighting does not explain all the error on sunlit stone. The Editor combines the new layout, contact corrections, directional packing and finite-source change. Its difference from Joint · sample is **not** an isolated measurement of any one change.
