# Where the light goes after the lookup

[Owner review](../STATIC_LIGHTING_VISIBILITY_OWNER_REVIEW.md) · [Spatial support](SAMPLING.md) · [Sampling frequency](EDGES.md) · [Mask and detail experiments](DETAILS.md)

![Two rows comparing actual floor lighting at native scale](../../../logs/pre_editor/static-lighting-visibility/observedFloor/details.png)

*Left to right, approved, filtered panels, panels and independent facets, matched Cycles. Sponza shade is above Bistro paving. [Coordinates and source images](../../../logs/pre_editor/static-lighting-visibility/observedFloor/layout.json). Look at the dark inlays on the upper floor and the stone faces on the lower one. The remaining difference in the shaded inlay is especially visible. The added support in these rows has much less impact than at the masonry contacts or in the plants.*

## A test of the actual diffuse term

The same shaded point can have a good diffuse solve and a large whole-material error. Forcing the diffuse solve to cancel the latter would mislight different materials or angles. The following observations locate that boundary.

1. Use [GPU diagnostic draws](channels.py) at the camera used for the panel and facet comparison. Read the actual final triangle side, shading axis, incident lighting divided by π, RGB material multiplier and delivered indirect diffuse term. Exclude unresolved or mixed fragments. Require a fully supported center and the same encoded triangle over a 3 × 3 footprint. These tests precede the later fine-detail, masked and UI trials. They deliberately exclude the difficult edges treated [separately](EDGES.md).
2. [Reconstruct the camera ray](witness.py) from recorded position, rotation, vertical field of view and physical viewport. Intersect it with that exact triangle. Require a forward intersection, valid barycentric weights, the correct oriented side, a successful support lookup, agreement with the half-float GPU value and agreement of incident lighting times multiplier with the recorded diffuse term. In [Sponza](../../../logs/pre_editor/static-lighting-visibility/sLooks/plan.json) 3,782 of 3,782 selected pixels passed. In [Bistro](../../../logs/pre_editor/static-lighting-visibility/bLooks/plan.json) 3,832 of 3,832 passed.
3. At each point [trace twice](witness_rays.py), 2,048 directions per solve, shuffling order for the second solve. The geometric normal defines the outgoing hemisphere and offset. Integrate the same incident paths directly against the recorded material normal and through SH9. Compare the difference between those two predictions with the difference between independent integrations. The latter indicates the scale of sampling noise. It is not a confidence interval.
4. Multiply the average direct cosine integral by the recorded material factor. The absolute difference from the recorded diffuse term measures the error that this particular local substitution could remove. The last column is the remaining **algebraic** whole-material error after that substitution. No submitted pixel or review image uses the substitution.

Values below are mean absolute linear Y differences. The first three numerical columns are in incident-light units divided by π. The remaining columns include material response. The main sample is uniform within the eligibility mask. Region groups overlap it. The “worse” group samples locations where the actual whole-material error rose by more than .001. It tests a failure hypothesis and cannot estimate prevalence. All of these are after-the-fact observations. The separate [geometric holdouts](validation.py) were selected without a camera or rendered output.

| Set | n | Same paths, SH9 vs cosine | Two cosine solves | GPU lookup vs cosine | Diffuse contribution error | Approved → tested beauty error | Remaining error |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza](../../../logs/pre_editor/static-lighting-visibility/sLookStats/result.json) | 1,024 | .000887 | .020573 | .013591 | .001966 | .008333 → .008263 | .008407 |
| Wall | 128 | .000080 | .003605 | .002260 | .000460 | .000745 → .000546 | .000605 |
| Shade | 128 | .000389 | .030981 | .015951 | .001763 | .002598 → .002301 | .002807 |
| Pillar | 76 | .007646 | .031981 | .031714 | .006117 | .053497 → .055764 | .058727 |
| Worse | 512 | .001147 | .032934 | .021807 | .003167 | .015014 → .018255 | .017425 |
| [Bistro](../../../logs/pre_editor/static-lighting-visibility/bLookStats/result.json) | 1,024 | .005246 | .020021 | .017593 | .001701 | .028618 → .027106 | .027025 |
| Door | 128 | .000079 | .017836 | .027589 | .000841 | .008146 → .007612 | .006964 |
| Paving | 128 | .007230 | .023846 | .013968 | .001322 | .051622 → .057918 | .058014 |
| Worse | 512 | .005952 | .020986 | .017572 | .001640 | .033956 → .041958 | .041751 |

### A specific regression

In the [full paving box](index.html#Bistro/paving), Y MAE rises from .053739 to .059875 with per-sample panels and facets. Mean Y drops from .53420 to .52686 against .58215. [The diagnostic pass](../../../logs/pre_editor/static-lighting-visibility/bPrimaryMaterial/components.json) on 96,540 stable supported centers found .11406 diffuse indirect light, .04840 remaining indirect light and .37015 in the balance of the rendered result. Mean AO was 1, metallic 0 and roughness .737. The corresponding Cycles beauty mean was .58821, of which .21385 was total gloss. Total Cycles gloss cannot be compared directly to the engine’s indirect specular component alone. The trial regresses an already dim result.

The 128 independent checks on this material found a mean signed post-material diffuse discrepancy below .000001 in magnitude. The signed whole-material discrepancy at the same points was −.05546. These results argue against spending another full bake on a diffuse correction for this residual. They do not uniquely identify its cause. Direct shading, visibility, the reflected field, normal filtering, reference material adaptation and how the two renderers divide energy between lobes all remain relevant. Repeating a diffuse solve cannot isolate them.

In the [Sponza pillar box](index.html#Sponza/pillar), only 457 of 22,032 centers passed the [stable diagnostic](../../../logs/pre_editor/static-lighting-visibility/sFull2Material/components.json). A good result at those points could not establish quality on the other 21,575. Keep unsampled detail visible in the full-frame comparison. Preserve the approved tangent and AO handling. Keep Reflection Architecture and Surface Detail & PBR as separate mandatory work.
