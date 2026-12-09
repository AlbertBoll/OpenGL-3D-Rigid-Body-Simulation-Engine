# Bistro bar and floor bounds closure

The Owner approved the reviewed Bistro Interior scene, including the documented leakage and the two parked P99 exceptions. The room probe now reaches X = 7.25 m and Z = −6.15 m. The measured capture, 0.5 m fade, materials and lighting rig retain their reviewed values. [Reviewed candidate](PHASE_42_STAGE_4D_BISTRO_BOUNDS_OWNER_REVIEW.md) · [Editable project recipe](stage_4d/bistro_bounds/prepare.py) · [Checkpoint and exact scene archive](../../pre-editor-checkpoints/phase-42-remediation-stage-4d-bistro-bounds.json)

Across the matched crop, mean absolute RGB error against Cycles fell from 18.56 to 8.56 display codes. The bowl improved from 50.08 to 30.31, the ice bucket from 35.81 to 18.88 and the far floor from 44.56 to 6.51. On the sampled grid, 82 points received more than 10% local influence through an obstruction, up from three. Mean error on those 82 points fell from 20.44 to 12.79 and 16 individually worsened. The cooler doorway and the bowl's remaining highlight error are accepted limitations. The 65 motion samples support gross temporal inspection. Fine shimmer and physical scanout remain open. [Comparison](stage_4d/bistro_bounds/bistro-comparison.png) · [Visibility and motion measurements](stage_4d/bistro_bounds/images.json)

| Accepted exception on the reviewed parked visit | P99 increase | Allowance | Excess |
| --- | ---: | ---: | ---: |
| Relative to the published predecessor | 1.2518 ms | 0.5193 ms | 0.7325 ms |
| Relative to probe-off | 0.7228 ms | 0.5457 ms | 0.1771 ms |

The candidate measured 11.637 ms parked P99. Both absolute windows, both fixed Stage 3A comparisons and all moving comparisons passed. The two relative misses stay recorded as misses. Their disposition applies only to this authored visit. The separately accepted Sponza parked P95 excess of 0.119 ms applies only to its original visit. Prior qualifications, frozen stress workloads, numeric targets and unresolved performance and presentation items carry forward. [Candidate cost](stage_4d/bistro_bounds/cost.json) · [Predecessor observations](PHASE_42_STAGE_4D_OWNER_REVIEW.md)

The separate daylight authoring review precedes any Phase 43 requalification.
