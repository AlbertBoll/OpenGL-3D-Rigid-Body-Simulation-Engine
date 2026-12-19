# Bistro visual qualification supplement

**Owner observation, open.** Bistro looks convincing at the showcased viewpoint. Other viewpoints and regions exhibit washed-out lighting, flat architectural textures and insufficient surface depth. Preserve the convincing view while qualifying the wider scene. The current memory work must introduce no further degradation. Agreement with a previous frame measures regression only. It cannot establish that the original appearance was correct.

This is a companion to the [existing mandatory open visual acceptance criteria](../proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md#mandatory-open-visual-acceptance-criteria). The prior decisions, requirements and unresolved items remain in force. No lighting, reflection, material redesign, new scene qualification or phase work starts here.

## Repeatable comparisons

These are representative locations selected for the symptoms. The Owner did not supply exact coordinates. The [camera definitions](../../../logs/pre_editor/gpu-residency/views.py) and [review project hashes](../../../logs/pre_editor/gpu-residency/fixtures.json) fix the comparisons. Use [Open-Review.cmd](Open-Review.cmd) with the argument in the first column. Append `accepted` to open the verified pre-integration Editor at the same pose. The historical `baseline` requires the exact original installed binary and shader. The current solution build has changed that installation. The preview links are small orientation aids. Inspect the full-resolution view for quality.

| Argument | Region to inspect | What to compare |
| --- | --- | --- |
| [bistro](../../../logs/pre_editor/gpu-residency/runs/obsBaseFinalB/show.png) | Scooter, café, awnings and cobbles | Keep the showcased balance, contacts and fine paving detail. |
| [upper](../../../logs/pre_editor/gpu-residency/runs/obsBaseFinalB/upper.png) | Brick façade, arched opening and yellow plaster | Check mortar, window surrounds, modeling of recesses and stone-to-brick transitions. |
| [left](../../../logs/pre_editor/gpu-residency/runs/obsBaseFinalB/left.png) | Pale side street and sunlit walls | Check washed-out areas, wall relief and separation of long oblique surfaces. |
| [ground](../../../logs/pre_editor/gpu-residency/runs/obsBaseFinalB/ground.png) | Bright apartments behind flowers and a dark canopy | Check bright trim, contact depth and the transition between shade and sun. |
| [across](../../../logs/pre_editor/gpu-residency/runs/obsBaseFinalB/across.png) | Chairs and dark storefront glazing | Check reflected building scale, pane boundaries, occlusion and depth under motion. |

The route also includes [the lamp and arch](../../../logs/pre_editor/gpu-residency/runs/obsBaseFinalB/right.png), [close glazing](../../../logs/pre_editor/gpu-residency/runs/obsBaseFinalB/reverse.png), Terrace and Walk poses, small camera motions, cuts and a return to the starting pose. The pose tests keep showcase optics and exposure fixed. No per-camera grading or changes to the lighting package were used.

## Current regression evidence

Paired, instrumented Release observers captured resolved 1920 × 1080 HDR frames in memory. These preserve the 4× MSAA render, 16× anisotropic filtering, High shadows, full texture and geometry settings, AgX and +0.5 EV in Bistro. Ordinary Release runs independently checked startup, UI and switching. [Paired summaries](../../../logs/pre_editor/gpu-residency/controlStudy.json) · [Integrated route](../../../logs/pre_editor/gpu-residency/obsBaseFinalB.json) · [Candidate route](../../../logs/pre_editor/gpu-residency/obsCandidateFinalB.json)

| Lighting tier | Exact Bistro frames | Peak HDR and displayed difference |
| --- | ---: | ---: |
| Standard | 14 / 14 | 0 |
| Balanced | 14 / 14 | 0 |
| High Fidelity | 14 / 14 | 0 |

The concern is visible in the integrated control, including generally pale upper masonry and relatively flat bright surfaces behind the planter. Those sampled regions did not change with the memory optimization. This comparison assigns no cause to exposure, transport, material data or reflections. The observations persist and still require Owner evaluation.

The High Fidelity showcase and its four small steps and return also matched the recent [renderer campaign sequence](../../../logs/pre_editor/renderer-perf/rowsBistro.json) exactly. Its own comparison to the [pre-optimization reference](../../../logs/pre_editor/renderer-perf/rowsRefB.json) differed by up to three HDR pixels per image and at most 0.029 display steps. The sequence used matching camera, lighting, scene and project identities. This historical comparison alone does not cover the off-axis cameras.

### Did the recent renderer introduce the problem?

The [four-camera comparison](../../../logs/pre_editor/gpu-residency/finalChecks.json) also ran the [frozen pre-optimization observer](../../../logs/pre_editor/renderer-perf/ramF/build.json), the integrated control observer and the memory candidate observer with identical camera, scene, project and lighting identities for each pose. The [runner](../../../logs/pre_editor/gpu-residency/history.py) used the earlier executable and shader without rebuilding either. These are separate High Fidelity openings, independent of the moving route.

| Camera | Earlier vs integrated, differing HDR pixels | Integrated vs candidate | Largest earlier display difference, 8-bit steps |
| --- | ---: | ---: | ---: |
| Upper masonry | 0 | 0 | 0 |
| Bright apartments | 1 | 0 | 0.02974 |
| Side street | 0 | 0 | 0 |
| Across the terrace | 0 | 0 | 0 |

The one differing pixel at (1797, 871) rounded to the same displayed code. This places the sampled appearance before the recent renderer optimization. It leaves open the cause, the quality of other regions, temporal behavior outside the route and actual screen presentation.

## Carry-forward requirements

| Existing qualification | Evidence still required |
| --- | --- |
| Static Lighting & Visibility Fidelity | Include the side street, upper floors, arch and bright façades behind shade. Compare the direction and occlusion of light, contact depth, washed-out regions, leaks and discontinuities at fixed exposure against matched references. Require architectural form across sun and shade. |
| Reflection Architecture | Check the café glazing from the street, under the canopy, across the terrace and from near the panes. Compare reflected location, scale, occlusion, roughness response and continuity under camera motion, including transitions through bright and dark regions. |
| Surface Detail & PBR | Inspect mortar joints, stone courses, trim, plaster, paving and wood near and oblique. Verify authored normal orientation, tangent basis, roughness, directional response and fine detail. Reject artificial contrast, excessive occlusion or arbitrary material-specific amplification used to hide missing depth. |
| Scene Rendering Generalization | Require the convincing frame and representative weak regions in the same configuration, free-camera movement, cuts and return views. Carry the same criteria into the already specified independent Sun Temple assessment with initial evidence before correction and matched Cycles references. Preserve the general Editor workflow and existing performance, memory and temporal requirements. |

All four remain open. Keep motion and view-dependent stability checks across them. These comparisons establish no scene-wide visual acceptance, no matched-Cycles qualification and no permission to begin the deferred work.
