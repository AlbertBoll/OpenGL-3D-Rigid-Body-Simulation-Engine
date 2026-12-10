# Room irradiance pilot | Owner acceptance and qualification

**The Owner accepted the pilot’s visual result with its documented visibility limitations. Publication is held by the Café Frontage frame-time comparisons.** The protected Release installation and published remediation checkpoint remain at `60622cbeba82b5c1b9387231065f4e01f7c0e0b6`. The timing result requires its own Owner disposition. [Original visual review](PHASE_42_VISIBILITY_AWARE_INDIRECT_LIGHTING_OWNER_REVIEW.md) · [Published checkpoint](../../pre-editor-checkpoints/phase-42-remediation-stage-4d-bistro-bounds.json)

## What the Owner accepted

On the matched authored views the room sample darkened the Sponza rear gallery from 82.33 to 62.98 display codes and the underside of the Bistro awning fabric from 55.02 to 36.62. The corresponding Cycles values were 12.63 and 9.83. Sponza’s paving and vault, the Bistro tabletop and the shop window kept their readings. The new sample contributed across an obstruction on 0 of 27, 0 of 55 and 0 of 2 sparse witnesses at the atrium, terrace and frontage. Across **all** diffuse samples the same survey still found 74, 138 and 3 obstructed contributions. Gross camera motion has recorded evidence. Fine shimmer, visibility between sampled points and the missing opposite façade in the window remain open. [Matched captures and GPU measurements](stage_4d/visibility/measurements.json) · [Translated gallery and Editor Apply/Undo](PHASE_42_VISIBILITY_AWARE_INDIRECT_LIGHTING_OWNER_REVIEW.md)

## Affected frame-time qualification

The tests used the standard Visual Studio Release x64 Editor on the Ryzen 9 5900HX and RTX 3070 Laptop 8 GiB. Its tested executable SHA-256 is `138361a6b666951c0f759456a31391b9738a5dc21c9f601f83e94d9693391e7f`. The earlier visual and scene-GPU measurements belong to the build recorded in the handoff. Both installs matched the relevant source and shader identities of their respective checkpoints. The capture used the external LG, foreground 1600 × 960 Editor client, fixed physical 1920 × 1080 render target, 4× MSAA, 16× AF, High shadows, AC power and uncapped pacing. Each parked and camera-motion window contains 2,000 consecutive submissions after 120 warm submissions, with zero ETW loss. Physical scanout remains unresolved. [Pilot handoff and original build](stage_4d/visibility/delivery.json) · [Frame collector](../../logs/pre_editor/phase-42/visibility-qualification/visit.py) · [Qualification data](stage_4d/visibility/qualification.json)

| Pilot view | Parked FPS | Parked P95 / P99, ms | Moving FPS | Moving P95 / P99, ms |
| --- | ---: | ---: | ---: | ---: |
| Sponza Atrium | 189.78 | 5.9847 / 6.2276 | 186.36 | 6.0859 / 6.3431 |
| Bistro Shaded Terrace | 136.49 | 8.0177 / 8.4792 | 129.34 | 9.1913 / 10.7529 |
| Bistro Café Frontage | 127.68 | 8.5982 / 12.9014 | 125.71 | 8.8919 / 11.5239 |

All six pilot windows met ≥60 average FPS, P95 ≤16.67 ms and P99 ≤20 ms. Each window also has three relative controls. The current-build off and published-predecessor visits used the Daylight sibling with its original local lighting. Fixed Stage 3A predates the local-probe scene field and refused the first atrium attempt before presentation. For that control alone the disposable Daylight copy omitted the unsupported field, leaving the authored camera, geometry, lights, materials and remaining view settings identical. The refusal and exact global-lighting control scenes are retained. The relative limits allow a 5% FPS decline, a P95 increase of the greater of 5% or 0.2 ms and a P99 increase of the greater of 5% or 0.5 ms. [Refused trial](../../logs/pre_editor/phase-42/visibility-qualification/atrium-3a/session.json) · [Reduction and control identity checks](../../logs/pre_editor/phase-42/visibility-qualification/assess.py)

| Café Frontage P99 comparison | Control, ms | Pilot, ms | Increase, ms | Allowed, ms | Excess, ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Parked vs same-build off | 10.7028 | 12.9014 | 2.1986 | 0.5351 | **1.6635** |
| Parked vs fixed Stage 3A | 9.9382 | 12.9014 | 2.9632 | 0.5000 | **2.4632** |
| Moving vs published predecessor | 10.1296 | 11.5239 | 1.3943 | 0.5065 | **0.8878** |

**Fifteen of 18 relative comparisons passed.** All three misses were confined to P99. Both states passed every comparison at the atrium and terrace. At the frontage, average FPS increased and P95 decreased against all three controls in the two affected states. The Stage 3A frontage motion control itself measured 21.9870 ms P99. The pilot’s 11.5239 ms passed that comparison. The captures establish the cost decision for these visits. Attribution of individual slow frames remains open. [All 24 windows and 18 comparisons](stage_4d/visibility/qualification.json)

| Pilot startup visit | First presentation, s | Process-local peak, MiB | Board-wide peak, MiB |
| --- | ---: | ---: | ---: |
| Atrium | 53.80 | 6,393.78 | 6,748 |
| Terrace | 55.81 | 4,995.66 | 5,350 |
| Frontage | 53.16 | 4,995.84 | 5,350 |

All 12 Editor visits and process-residency samplers exited cleanly. The three startup observations describe one open each. The historical paired scene-GPU queries and the new whole-frame submission measurements describe different parts of the frame. On the current LG crop the enabled gallery measured 63.12, shaded paving 86.95, awning fabric 36.38 and tabletop 21.33 display codes. [Settled captures and resource logs](../../logs/pre_editor/phase-42/visibility-qualification) · [Historical scene-GPU timings](stage_4d/visibility/measurements.json)

## Preservation and residuals

The canonical **GEngine Showcase** opens at Work Lamp. The verification covered the 327 installed scenes by membership, the six Daylight/pilot scene identities, the 20 original project/scene members, the editable daylight archive and both authored Blender projects. The four frozen Sponza Day/Night and Bistro Interior/Exterior project/scene pairs matched their pinned bytes, select the global receiver, and retain their measurements. The shader source outside the local-probe conditional matched the published predecessor. The standard and published installations each matched their expected 12 runtime DLLs and 39 shaders. [Showcase project](CANONICAL_SHOWCASE_CONSOLIDATION.md) · [Preservation identities](stage_4d/visibility/delivery.json)

In a disposable atrium copy, **File → Save** wrote a new serialization. A fresh standard Editor opened that file and presented the pilot at 1920 × 1080 with 4× MSAA. The entire local-probe record matched at its declared numeric precision, including its bounds, enable state, capture revision and all 27 room-irradiance scalars. The gallery patch measured 62.9830 before saving and 62.9919 after reopening. The recorder’s exact screen-mean comparison differed by 0.0088 display codes. An earlier shortcut attempt on the clean scene left the write unconfirmed. Both attempts are retained. [Persistence record](stage_4d/visibility/persistence.json) · [Menu, serialized scene and reopened frame](../../logs/pre_editor/phase-42/visibility-qualification/roundtrip-02)

Cleanup removed the private Showcase copy, disposable Editor profiles and unused publication draft. The timing traces, control scenes, saved pilot scene, screenshots and Warehouse research evidence are retained. [Cleanup record](../../logs/pre_editor/phase-42/visibility-qualification/cleanup.json)

Stage 3E retains 10/11 relative and 8/11 absolute passes, the Sponza Day group-selection and simulation misses, Bistro Exterior simulation miss, inconclusive parked Bistro Interior, and the 27.3801 ms extended-dwell Bistro Exterior P99. Opening/revisit latency, peak residency, dirty-shadow P95/P99 budgets of 3.5/5.0 ms, physical scanout, D0, PERF65-04, OD-11 and Milestone D exit retain their dispositions. The previously accepted Sponza parked P95 excess of 0.119 ms and Bistro Interior parked P99 excesses of 0.7325 and 0.1771 ms apply to those earlier visits. Phase 43 remains rejected and unpublished. [Stage 3E results](PHASE_42_STAGE_3E_OWNER_INSPECTION.md) · [Prior exceptions and Bistro Interior visibility limits](PHASE_42_STAGE_4D_BISTRO_BOUNDS_CLOSURE.md) · [Controlling roadmap](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md)
