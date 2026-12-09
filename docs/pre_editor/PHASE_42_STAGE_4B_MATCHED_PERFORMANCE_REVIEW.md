# Stage 4B Bistro probe performance disposition

**The relative regression reproduced. Recommend an Owner-authorized correction to opaque draw submission before Stage 4B publication.** Turning local specular on reduced parked FPS by **13.62% and 16.30%** against the adjacent OFF visits. The two OFF visits differed by just **0.02%**. During camera motion the paired losses were **18.34% and 12.64%**. Each exceeded the 5% allowance. All eight windows passed the absolute targets of ≥60 FPS, P95 ≤16.67 ms and P99 ≤20 ms. Stage 4B publication awaits Owner disposition. [Verified measurements](../../logs/pre_editor/phase-42/stage-4b/abba-01/results.json)

## One matched comparison

Four fresh launches used the reviewed ordinary Release x64 executable, the same project descriptor and the same saved Bistro scene, camera, authored lights and capture. Only the probe's master-enable boolean changed in the private scene copy. Local specular and box projection were selected, local diffuse was off, and both control launches used global lighting. Each visit used an identical profile seed, the same external LG display and 1600 × 960 client, uncapped physical 1920 × 1080 rendering, 4× MSAA, 16× anisotropy and High shadows. The parked viewport crop matched pixel-for-pixel within each mode. Switching modes changed the same 55,640 of 398,242 pixels in both pairs. [Collector](../../logs/pre_editor/phase-42/stage-4b/abba-01/run.py) · [Image and identity checks](../../logs/pre_editor/phase-42/stage-4b/abba-01/analyze.py)

| Visit | Parked FPS | P95 / P99 ms | Moving FPS | P95 / P99 ms |
|---|---:|---:|---:|---:|
| A · OFF | 120.73 | 10.39 / 17.11 | 147.49 | 7.67 / 8.22 |
| B · ON | 104.29 | 13.61 / 19.90 | 120.45 | 9.50 / 10.59 |
| C · ON | 101.07 | 14.29 / 19.19 | 115.89 | 9.82 / 13.57 |
| D · OFF | 120.75 | 9.72 / 10.91 | 132.65 | 8.41 / 9.07 |

Each window excludes the first 120 submissions and measures the next 2,000 consecutive intervals from the Editor's surface, with zero reported ETW event loss. The parked observation preceded the same camera gesture in every visit. P95 and P99 exceeded their relative allowances in both adjacent pairs for both states. Parked P99 also differed by **6.21 ms between OFF visits**, and moving OFF FPS differed by **10.06%**. Two visits per mode establish the repeated direction under this protocol. Tail magnitude and physical scanout remain uncertain. [A](../../logs/pre_editor/phase-42/stage-4b/abba-01/off-A/validated-submissions.json) · [B](../../logs/pre_editor/phase-42/stage-4b/abba-01/on-B/validated-submissions.json) · [C](../../logs/pre_editor/phase-42/stage-4b/abba-01/on-C/validated-submissions.json) · [D](../../logs/pre_editor/phase-42/stage-4b/abba-01/off-D/validated-submissions.json)

## CPU, GPU and inherited differences

| ON minus adjacent OFF | FPS change | Editor CPU ms/submission | GPU 3D busy ms/submission |
|---|---:|---:|---:|
| Parked B vs A | −13.62% | +0.99 | +0.26 |
| Parked C vs D | −16.30% | +1.61 | +0.33 |
| Moving B vs A | −18.34% | +1.51 | +0.50 |
| Moving C vs D | −12.64% | +1.03 | +0.10 |

The larger and more consistent cost was on the CPU side. Windows process CPU time includes all Editor threads and driver work charged to the process. GPU time integrates the Editor's WDDM 3D-engine utilization over the same submission window. These timings overlap. GPU utilization was 29–34%, and the parked median graphics clocks were **1770 / 1530 / 1523 / 1710 MHz** in visit order. Clock variation affects the measured GPU time. The earlier 32-pose scene GPU replay gave **11.61 / 11.25 / 11.14 / 11.25 ms**. Together these measurements support investigating CPU submission first. They cannot assign the whole FPS loss to the box-projection shader or to a particular CPU call. [Counter reduction](../../logs/pre_editor/phase-42/stage-4b/abba-01/analyze.py) · [Earlier GPU replay](../../logs/pre_editor/phase-42/stage-4b/visits-result.json)

The original qualification measured **122.93 FPS** parked on fixed Stage 3A and **115.82** on Stage 3E. Before the probe, that was already a **5.79%** loss, with P95/P99 increases of **3.68 / 7.24 ms**. The earlier 4B OFF control also exceeded both fixed-reference parked tail limits. Against Stage 3E, the two new ON visits lost **9.95% and 12.73%** parked. Against Stage 3A they lost **15.17% and 17.78%**. The moving B visit passed both historical references and C failed both, even though both lost FPS against their adjacent OFF controls. The frozen 32-light parked Bistro residual has a different workload and retains its separate disposition. [Original publication comparison](PHASE_42_STAGE_4B_PUBLICATION_REVIEW.md) · [Stage 3E disposition](PHASE_42_STAGE_3E_OWNER_INSPECTION.md)

Stage 4C's exact Bistro specular-only crop match supports visual continuity. Its **2.590 → 2.599 ms** scene GPU measurement toggled diffuse at a second pose with specular enabled on its own executable. It measures the incremental diffuse cost at that pose. [Stage 4C inspection](PHASE_42_STAGE_4C_OWNER_INSPECTION.md)

## Recommended Owner action

Authorize one correction to the **opaque indirect-batch eligibility check for the local receiver**. The color draw selects the local shader and records submission on the selected variant. The batch planner checks submission history and shader inputs on the original material program. On a fresh probe-enabled launch this can send otherwise batchable surfaces through individual draws. Have both paths consult the effective receiver and its actually submitted variant, preserving the existing warm-up and draw-compatibility guards. Confirm the mechanism with the existing opaque draw counters on the affected Bistro view before accepting a correction. The four timing visits did not count renderer draw calls, so this remains a source-backed hypothesis. [Receiver selection](../../GEngine/src/Renderer/FrameSubmission.cpp#L3308) · [Submission record](../../GEngine/src/Renderer/FrameSubmission.cpp#L3413) · [Batch planner](../../GEngine/src/Renderer/FrameSubmission.cpp#L3652)

The new evidence is confined to this comparison. Both reviewed executable and shader identities, the frozen 4B sources and the 4C patch verified against their records. Stage 3E remains the published predecessor at `096c09ab26885f885942c7b91050c91109ae8c64`. Stage 4C remains available for Owner inspection, and Stage 4D awaits disposition. [Preservation checks and per-reference results](../../logs/pre_editor/phase-42/stage-4b/abba-01/results.json)
