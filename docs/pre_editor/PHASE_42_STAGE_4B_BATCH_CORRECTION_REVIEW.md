# Stage 4B opaque batching correction

**The corrected ordinary Release x64 candidate is ready for Owner inspection.** It restored probe-ON opaque draws from 1,524 to 162 with identical parked pixels. The previous repeatable average-FPS loss fell from **14.96% to 0.58% parked** and **15.64% to 2.15% moving**, comparing the means of the two ON and two OFF visits in each series. All eight corrected windows met the absolute targets. **Publication remains held** for the parked relative misses and a memory-observer teardown failure. [Launch corrected Bistro](<../../bin/Release/Stage4B-Corrected/Inspect Bistro.cmd>) · [Four-visit results](../../logs/pre_editor/phase-42/stage-4b/correction-01/results.json)

## What changed

The reviewed Bistro build rendered the same **1,524 opaque items** with either probe setting. Enabling local specular increased the opaque draw count from **162 to 1,524**. The color pass selected the local receiver, but the indirect batch planner checked the original material program's submission history and shader inputs. The local path also skipped the normal two-variant warm-up. Together these prevented eligible opaque groups from batching on a fresh probe-enabled launch. [Original timing investigation](PHASE_42_STAGE_4B_MATCHED_PERFORMANCE_REVIEW.md) · [Draw counters](../../logs/pre_editor/phase-42/stage-4b/correction-01/counts.json)

One translation unit now resolves the effective receiver for both paths. Warm-up finds other groups using that receiver, and submission history advances only after an actual draw. Indirect batching still requires both the complete and profile variants to have submitted when a profile exists. Entity-ID, scene-packet, material, geometry, selection, stencil and instancing checks remain in place. The global fallback and local shader programs retain their reviewed bytes. The preserved Stage 4C patch passed a dry-run application to the corrected source. [One-file patch against reviewed 4B](stage_4b/opaque-batching.patch) · [Stage 4C inspection and limitations](PHASE_42_STAGE_4C_OWNER_INSPECTION.md)

| Parked Bistro | Opaque items | Opaque draw calls | Surface items in indirect scene packets | Indirect scene-packet calls |
|---|---:|---:|---:|---:|
| Reviewed OFF | 1,524 | 162 | 1,438 | 56 |
| Reviewed ON | 1,524 | 1,524 | 24 | 4 |
| Corrected OFF | 1,524 | 162 | 1,438 | 56 |
| Corrected ON | 1,524 | 162 | 1,438 | 56 |

Every sampled frame in each four-second parked window gave the counts shown. The opaque counters cover the opaque pass. The scene-packet counters also include eligible masked surfaces. Separate diagnostic visits used the existing counters on each ordinary executable. Each corrected parked view matched the corresponding reviewed view at every pixel in the 398,242-pixel crop. [Counter definitions and sample counts](../../logs/pre_editor/phase-42/stage-4b/correction-01/counts.py) · [Recorded counts](../../logs/pre_editor/phase-42/stage-4b/correction-01/counts.json)

## Bounded Bistro performance

Four fresh processes ran OFF/ON/ON/OFF on the reviewed Bistro project inputs at fixed physical 1920 × 1080, 4× MSAA, 16× anisotropy and High shadows. Every parked and moving window has 2,000 consecutive verified external submission intervals after 120 warm submissions, with zero reported event loss. The timed launches used external observers. Each of their four parked images also matched its corresponding pre-correction image exactly. The comparison measures submissions; physical scanout remains unresolved. [Acquisition](../../logs/pre_editor/phase-42/stage-4b/correction-01/visit.py) · [Window, image and identity checks](../../logs/pre_editor/phase-42/stage-4b/correction-01/results.json)

| Visit | Parked FPS | P95 / P99 ms | Moving FPS | P95 / P99 ms |
|---|---:|---:|---:|---:|
| A · OFF | 118.04 | 9.38 / 9.86 | 135.05 | 8.20 / 8.82 |
| B · ON | 114.12 | 11.10 / 17.55 | 131.26 | 8.49 / 8.90 |
| C · ON | 123.14 | 8.91 / 9.49 | 132.12 | 8.33 / 8.84 |
| D · OFF | 120.61 | 9.80 / 13.78 | 134.13 | 8.22 / 11.34 |

**Feature cost.** Parked FPS changed by **−3.32%** for B against A and **+2.10%** for C against D. Parked process CPU time changed by **+0.78 / −0.17 ms** per submission and GPU 3D busy time by **+0.047 / −0.014 ms**. The parked B tail increases of **1.73 / 7.69 ms** exceeded allowances of **0.47 / 0.50 ms**. In reverse order both tails improved. Taking visit means still leaves a parked P99 increase of **1.71 ms** against a **0.59 ms** allowance. Motion showed a smaller repeatable cost of **−2.80% / −1.50% FPS**, **+0.23 / +0.16 ms** process CPU and **+0.014 / +0.012 ms** GPU per submission. Both moving pairs passed all relative limits. CPU and GPU work overlap. [Per-pair comparisons and counters](../../logs/pre_editor/phase-42/stage-4b/correction-01/results.json)

**Historical baselines.** All eight corrected windows passed against the immediate Stage 3E reference. All moving windows passed against fixed Stage 3A. Against Stage 3A parked, ON visit B missed average FPS by a 7.17% decline and exceeded the P95/P99 increases with **+1.71 / +5.32 ms**. ON visit C passed all three. OFF visit D also missed fixed-reference P99, at **13.78 ms** against **12.23 ms** with a **0.61 ms** allowance. The published predecessor already had a **5.79%** parked FPS loss and **+3.68 / +7.24 ms** tails against this authored Stage 3A view. The new B-versus-A tail miss remains recorded separately. Two visits per setting cannot establish how much of that miss is feature cost. [Historical qualification](PHASE_42_STAGE_4B_PUBLICATION_REVIEW.md) · [Per-visit comparisons](../../logs/pre_editor/phase-42/stage-4b/correction-01/results.json)

**Observer limitation.** All four Editors exited cleanly. In B the separate WDDM video-memory sampler returned a query error during teardown. It sampled until **1.30 seconds after** the motion capture ended. The clean-observer-exit check failed for B. The independent ETW submissions and CPU/GPU utilization windows were complete. The reduction selected the presentation adapter by its recorded LUID when Windows exposed two GPU counters for that process. [Observer log](../../logs/pre_editor/phase-42/stage-4b/correction-01/on-B/engine.log) · [Coverage and exit status](../../logs/pre_editor/phase-42/stage-4b/correction-01/results.json)

## Owner inspection

Open **Inspect Bistro.cmd** in **Stage4B-Corrected**. It launches the corrected ordinary Release x64 Editor against an independent writable copy of the reviewed Bistro project. GEngine, GEngineEditorCore and GEngineEditor built with zero warnings and errors. The executable SHA-256 is `8cbbee1edfea211e46ffed5553be54c35216a455386e425c38ed417c66c5e8c9`. [Launch corrected Bistro](<../../bin/Release/Stage4B-Corrected/Inspect Bistro.cmd>) · [Build identities](../../logs/pre_editor/phase-42/stage-4b/correction-01/build.json) · [Project and launcher identities](../../logs/pre_editor/phase-42/stage-4b/correction-01/inspection.json)

The published predecessor is Stage 3E at `096c09ab26885f885942c7b91050c91109ae8c64`. Both reviewed installations and their archived evidence were retained. The frozen stress-scene exceptions, residency and opening tails, dirty-shadow budgets and remaining milestone decisions retain their existing dispositions. Stage 4C awaits its own Owner inspection. Stage 4D has not started. [Published checkpoint](../../pre-editor-checkpoints/phase-42-remediation-stage-3e.json) · [Performance residuals](PERFORMANCE_RESIDUALS.md)
