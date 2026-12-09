# Sponza diffuse bounds correction

The Owner approved the Sponza Day paving probe with a minimum world X of −0.75 m and its existing 0.38 m blend distance. The only scene edit moves the minimum from −1.50 m. The published authoring data and bake recipe reproduce the reviewed scene. The checkpoint archive includes that scene, the original Owner review, the comparison plate and the two-pose measurements. [Authoring data](stage_4c/sponza-irradiance.json) · [Checkpoint](../../pre-editor-checkpoints/phase-42-remediation-stage-4c-sponza-bounds.json) · [Reviewed scene and evidence](../../pre-editor-checkpoints/phase-42-remediation-stage-4c-sponza-bounds/reviewed-bounds.zip)

| Saved-camera result against the six-bounce reference | Stage 4C | Approved correction |
|---|---:|---:|
| Mean absolute RGB error at the original 24 occluded samples | 12.06 | 7.36 |
| Maximum channel error at those samples | 45 | 19 |
| Mean absolute RGB error across the full crop | 9.99 | 9.86 |
| Shaded paving / right vault mean absolute RGB error | 12.74 / 5.53 | 12.74 / 5.53 |

The shaded paving, sunlit paving and vault matched the unedited control pixel-for-pixel at both poses. Every original outside-volume sample also matched that control (13,840 saved and 13,563 translated). Against the historical global image, both saved-pose runs differed by one code at one pixel. The translated pose matched exactly. Static bounds still give local light to 22 occluded samples at the saved pose and 42 at the translated pose. The handoff compared 397 showcase files. Closure reused those observations and checked the corrected scene, recipe and evidence identities.

Bistro retains its 9.54 near-floor error, three occluded probe sightlines, and limited coverage at the bowl and ice bucket. All four authored Stage 4C absolute timing windows and the fixed Stage 3A comparisons passed at that checkpoint. The Owner accepted three relative Bistro P95/P99 misses there, parked against Stage 4B visit C and moving against visits B and C. Those exceptions, the unmeasured Sponza overlap, physical scanout and the remaining stress-workload limitations keep their published scope. [Stage 4C disposition](PHASE_42_STAGE_4C_CLOSURE.md) · [Qualification](PHASE_42_STAGE_4C_QUALIFICATION.md)

## XeGTAO decision

**Defer XeGTAO.** In Sponza the remaining leak concerns visibility between a surface and a probe across masonry. Screen-space ambient occlusion can darken a nearby contact, but camera depth cannot establish that probe sightline through hidden geometry. The vault also needs bounced light. In Bistro, the remaining bowl error is dominated by missing glossy indirect light, and the floor benefit follows the room capture's coverage. Ambient occlusion cannot supply the missing reflection. [Sponza and Bistro reference comparisons](PHASE_42_STAGE_4A_OWNER_REVIEW.md) · [Local diffuse coverage](PHASE_42_STAGE_4C_OWNER_INSPECTION.md) · [Intel XeGTAO method](https://github.com/GameTechDev/XeGTAO)

The archived 0.35 m horizon study measured median obscurance of 0.0021 and P95 of 0.1976. It establishes neither a post-correction contact defect visible through motion nor the frame-time cost and edge stability of XeGTAO on the target laptop at 4× MSAA. Reconsider a bounded pilot only if a specific contact, such as a Sponza column base or a Bistro chair foot, visibly disagrees with the reference and stays objectionable through camera motion. [Stage 4A admission criteria](PHASE_42_STAGE_4A_OWNER_REVIEW.md)

The next Owner decision is whether to close the visual investigation and authorize Stage 4D qualification on this baseline. Phase 43 requalification follows the remediation decision. **Animation System + Animation Editor** remains the next major campaign after Phase 43 requalification.
