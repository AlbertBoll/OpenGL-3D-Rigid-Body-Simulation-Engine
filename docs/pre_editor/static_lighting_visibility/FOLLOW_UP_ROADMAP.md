# Static lighting follow-up roadmap

**17 December 2026 · Research preserved at Owner stop.** This is a list of opportunities and decision criteria. It opens no phase or work order. The [Owner review](../STATIC_LIGHTING_VISIBILITY_OWNER_REVIEW.md) selects one Sponza package. The [approved roadmap](../proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md) still controls qualification. No entry implies a production decision.

## First reuse the existing evidence

| Evidence to keep | Practical starting point |
| --- | --- |
| The actual reviewed pair | [Release, observer and scene identities](delivery.json), [private project record](../../../logs/pre_editor/static-lighting-visibility/qVisits/SeriesOwner.json), [Sponza high-quality file](../../../logs/pre_editor/static-lighting-visibility/sWhole/companion.json), [quality history](../../../logs/pre_editor/static-lighting-visibility/qAuditS3/audit.json) and [ordinary Editor log](../../../logs/pre_editor/static-lighting-visibility/qVisits/qOwner/GEngine.log). Separate approved and research scenes. Never edit a linked lighting payload in place. |
| Counterexamples | [Native A/B comparisons](index.html#Gallery/foot), [field measurements](FIELD.md), [post-material errors](COMPARISONS.md), [failure ledger](README.md), [previous experiments](../lighting_transport/EVIDENCE.md). Keep worsening cases and zero measurements. |
| Reproducible inputs | [Geometry and sampling](SAMPLING.md), [visibility and recovery](CONTACTS.md), [physical replay](DIRECT.md), [independent reference checks](MATERIAL.md) and [closed records](verify.py). Check geometry, source, solver, sample coordinates, directions, material interpretation and clip distance before any sample reuse. Preserve the reference camera, lighting rig and display transform. |
| Resource limits | [Actual admissions](OBSERVATIONS.md), [refused switch](../../../logs/pre_editor/static-lighting-visibility/qRefused/audit.json), [stale-file recovery](../../../logs/pre_editor/static-lighting-visibility/qAuditB2/audit.json). Keep each observation with its own binary, physical pressure and file generation. |

## Highest-value unanswered questions

### 1. Which residuals still come from crossing a boundary?

**Evidence.** A clear line on a displaced plane can sit beyond the blocker. The covered sample, the geometric face, the oriented side and the visibility of the whole interpolation region all matter. More cells alone cannot repair that. [Gallery](index.html#Gallery/foot) still has 201 strong bright peaks. [Stairs](index.html#Stairs/steps) shows more low-contrast dark troughs. [Remaining witnesses](../../../logs/pre_editor/static-lighting-visibility/sRemaining/analysis.json) include mixed coverage and missing addresses.

**Hypothesis.** Some errors need smaller independently visible regions. Others are dominated by a real illumination gradient, unsupported adjacent detail or the material response. A fully visible interpolation polygon can still straddle a change in incoming radiance.

**Discriminating check if authorized.** Reuse [sample-level evidence](EDGES.md), the [contact replay](CONTACTS.md) and the revised held points. Separate missing, ambiguous, obstructed and valid-but-inaccurate samples. Evaluate a conservative improvement on held surfaces and native HDR crops, including the moving edge. Reject a change that hides dark troughs by lifting genuine recesses or makes previously sound contacts unstable. Keep the cheap failed coverage-only trials as controls.

### 2. How much of the Temple improvement survives the complete material?

**Evidence.** The original 10 cm point projection lost the front intersection on the fixture. Near-plane correction repaired the main floor shadow. [The retained package](../../../logs/pre_editor/static-lighting-visibility/tWhole/companion.json) combines proximity, visibility, directional color and rare-path revisions. It passed [reader checks](../../../logs/pre_editor/static-lighting-visibility/qCheckWholeT/control.log). No final Editor render or frame-time result exists. Eight independent sets favor the revised facets over the first adaptive layout. Panel differences change sign across repeats. [Rare paths](SAMPLING.md#when-one-incident-path-dominates) include genuine first-hit glossy sunlight.

**Hypothesis.** Outliers come from both estimator variance and true concentrated transport. More samples at an unchanged, invalid origin cannot fix a placement error. More samples at an already accurate diffuse point may leave a large post-material discrepancy.

**First decision.** Compare the existing package to the [projection control](index.html#Source/floor) and the [earlier adaptive images](index.html#Contact/foot) before considering any further bake. Preserve the [independent repeats](FIELD.md#sensitivity-to-the-temple-reference) for uncertainty, and keep those samples out of construction. Examine grazing relief, chamber depth, the rear wall and the floor under the bowl at fixed exposure. Record unsupported faces and temporal behavior separately.

### 3. Which Bistro errors come from cutout visibility?

**Evidence.** The [earlier Editor](index.html#Bistro/plants) improved the entrance. [Terrace flecks](../../../logs/pre_editor/static-lighting-visibility/bTallStart/details.png) remain. The later [bCrown file](../../../logs/pre_editor/static-lighting-visibility/bCrown/companion.json) has a verified reader and [independent measurements](../../../logs/pre_editor/static-lighting-visibility/bCrownHeld/score.json), with no final Editor observation. It leaves 30 dense draws on the earlier path. [The depth experiment](../../../logs/pre_editor/static-lighting-visibility/bTransResults/result.json) found 1,655 previously black positions receiving light at 64 transparent crossings. The change to 128 was small. Real occlusion persists. The matched beauty references retain their own traversal settings.

**Hypothesis.** Alpha mip and coverage disagreement, limited transparent depth and uneven spatial support are distinct causes. The [disjoint pilot test](../../../logs/pre_editor/static-lighting-visibility/bCostTest/result.json) supports allocating more directions to sites with a positive pilot, but a negative pilot can miss a small opening. The dim group was noisier. Coverage on its own overstates quality.

**Preserved boundary.** [bFans geometry](../../../logs/pre_editor/static-lighting-visibility/bFans/plan.json) has 6,349,839 sites and would add 836,777,912 bytes. [The partial pilot](../../../logs/pre_editor/static-lighting-visibility/bPilotAll/timing.csv) has 909,312 rows of site results in completed blocks. Execution stopped at Owner direction. Its signal file is incomplete, with no completion hash and no admissible lighting. Neither fresh solve started. A future investigation could first compare bCrown against the existing control, verify the reference alpha behavior and test resource admission on paper. Keep any subsequent continuation contingent on a visual and physical justification. Never treat unwritten data as black.

### 4. Which remaining errors belong to other rendering work?

- **Direct shadows.** The paired finite-source estimator reduced partial-set visibility error from .05137 to .04140, while the fraction above .10 rose from 7.29% to 8.45%. [Reuse the preselected points](../../../logs/pre_editor/static-lighting-visibility/sSunTest/report.json). Distinguish center-ray truth, MSAA coverage, normal angle and penumbra integration. Fixture enclosure and embedded-source semantics still need explicit treatment. A global culling or bias change loses the original controls.
- **Reflection Architecture.** [Paving](MATERIAL.md#a-specific-regression) had nearly zero mean signed diffuse discrepancy on 128 independent checks while the complete shaded result differed by −.05546. Direct and reflected terms, reference adaptation and lobe ownership remain confounded. Retain these pixels for independent specular attribution before commissioning more diffuse transport.
- **Surface Detail & PBR.** Preserve corrected AO and tangent orientation. Compare normal filtering, roughness, grazing behavior and relief with the same incoming field. Only 457 of 22,032 pillar centers passed the stable diagnostic. Validate the omitted material boundaries in the full frame. Both this work and Reflection Architecture remain separate mandatory items.

### 5. Can the representation serve ordinary projects safely?

The current file and readback path prove a local option. [Sponza](OBSERVATIONS.md) meets the provisional steady sampling target in one view, yet changing quality incurs visible pauses. A small pressure change can deny the transaction. Preserve the checks for existing, incoming and retiring stores, staging pages, validity pins, physical reserve, delayed readers and failed replacements. An incremental loader would need to prove that it can cancel or roll back without retaining stale lighting or blending generations. Investigate asynchronous validation and transfer only against those requirements. Do not trade away texture or sampling quality for a higher frame rate.

Production adoption also needs automatic domain choice, explicit reporting of unsupported receivers, regional invalidation, preview and rebuild status, save and reload compatibility, and the existing presentation and recovery tests. Keep Standard’s historical limits, exceptions and misses. High Fidelity’s separate provisional target still requires Owner visual acceptance. The approved Editor, all six visual requirements and the independent benchmark obligations remain in force. San Miguel stays untouched. Phase 43 remains rejected and unpublished.
