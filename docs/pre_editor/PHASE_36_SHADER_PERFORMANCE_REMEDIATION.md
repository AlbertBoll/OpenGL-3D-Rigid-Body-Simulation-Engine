# Phase 36 receiver performance remediation

**BLOCKED_BEFORE_READY.** Warehouse and four-owner PCF still exceed the Phase 35 opaque GPU allowances. Across three hardware-matched stationary PCF pairs, P95 increased by 0.1270, 0.1218 and 0.1208 ms against a 0.0500 ms allowance. Owner acceptance is pending. [All paired results](../../logs/pre_editor/phase-36/receiver-remediation-01/matched-results.json)

## Matched results

| Opaque GPU P95, ms | Published 35 | Current 36 | Paired increase | Allowed increase |
| --- | ---: | ---: | ---: | ---: |
| Warehouse stationary, hardware-matched pair B | 4.3684 | 4.6254 | +0.2570 | 0.1311 |
| Warehouse moving, hardware-matched pair C | 4.7677 | 5.1640 | +0.3963 | 0.1430 |
| Four-owner PCF stationary, three-pair medians | 1.2759 | 1.3998 | +0.1218 | 0.0500 |

The single predeclared comparison comprised 12 fresh ordinary Editor sessions. All used the same saved scene and camera within each pair, 1,451 × 674 physical viewport, High shadows, 16× MSAA, 16× anisotropy and unlimited FPS. The RTX 3070 Laptop GPU ran on AC with driver 610.88 and the internal 2,560 × 1,440 display at 165 Hz. Each run settled for 10 seconds, recorded 18 stationary seconds, then executed the same 160 camera movements. [Order and existing thresholds](../../logs/pre_editor/phase-36/receiver-remediation-01/matched-plan.json) · [GPU identity](../../logs/pre_editor/phase-36/receiver-remediation-01/device.txt)

| Three-pair medians | Phase 35 P50 / P95 / P99, ms | Phase 36 P50 / P95 / P99, ms | Frame P95 / P99, Phase 35 → 36, ms | FPS, Phase 35 → 36 |
| --- | --- | --- | --- | --- |
| Warehouse stationary | 4.035 / 4.351 / 4.403 | 4.458 / 4.860 / 5.101 | 12.114 / 12.189 → 13.895 / 14.064 | 134.74 → 132.45 |
| Warehouse moving | 4.399 / 4.768 / 5.029 | 4.743 / 5.164 / 5.357 | 12.133 / 14.086 → 14.029 / 16.057 | 134.58 → 126.66 |
| Four-owner PCF stationary | 0.959 / 1.276 / 1.290 | 1.069 / 1.400 / 1.415 | 6.191 / 8.066 → 7.991 / 8.084 | 256.64 → 247.40 |

The gate uses median paired differences. Only one Warehouse pair per stage met the 3% clock and 3 °C temperature rules. All three opaque percentiles exceeded their allowances in both admitted pairs. Stationary pair B ran at 1,567.5 / 1,537.5 MHz, 72 / 72 °C and 85.41 / 88.61 W. The candidate also exceeded the stationary P95 run-spread limit. All three stationary PCF pairs met hardware and GPU spread limits. The original Phase 36 stationary P95 values of 5.133 ms for Warehouse and 1.638 ms for PCF remain historical observations from separate sessions. [Per-pair values, spread and board samples](../../logs/pre_editor/phase-36/receiver-remediation-01/matched-results.json) · [Original review and measurements](../../logs/pre_editor/phase-36/receiver-remediation-01/pre-remediation-review.md)

The 274-entity, 15-light Warehouse submitted 70 opaque draws while stationary and up to 72 during movement on both builds. Both kept stationary shadow maps cached. Only Directional maps updated during camera motion. Four-owner PCF submitted 19 opaque draws. The measured 865,480-pixel region matched published Phase 35 exactly in both scenes. [Warehouse capture](../../logs/pre_editor/phase-36/receiver-remediation-01/steady-final-warehouse-ordinary-a/reference.png) · [Four-owner PCF capture](../../logs/pre_editor/phase-36/receiver-remediation-01/steady-final-pcf-ordinary-a/reference.png)

## Attribution and source changes

On the same original Phase 36 engine and Spot pool, substituting the Phase 35 receiver with its samplers remapped reduced Warehouse P95 from 4.696 to 4.435 ms. Removing dormant local Contact code alone measured 4.819 ms. These isolations attribute cost to the linked ordinary fragment program. Each Phase 36 material schema declared five additional temporary vectors in the NVIDIA intermediate representation. Physical register pressure, spilling and texture-dispatch costs remain unresolved. A fixed-kernel trial reached 4.382 ms cached but took 544.711 ms on first use. A comparison-sampler PCF trial preserved the exact image and cost 1.606 ms P95. Both were discarded. [Isolation measurements and linked-program observations](../../logs/pre_editor/phase-36/receiver-remediation-01/receiver-isolations.json)

| Production file | Integrated change |
| --- | --- |
| [PBR receiver](../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag#L337) | Separate Directional and Spot sampler arrays. Keep fixed Profile and PCF kernels apart from the bounded Contact sampling loops. Share one packed direct-light evaluator and reject out-of-cone or fully occluded contributions before evaluating the BRDF. |
| [Frame submission](../../GEngine/src/Renderer/FrameSubmission.cpp#L1937) | Supply owner receiver layers and the existing light order directly. Adapt legacy submissions to the same records. |
| [CPU/GPU layout](../../GEngine/src/Renderer/SubmissionGpuLayout.h#L88) | Use a uniform lookup for up to 16 lights. Larger views retain existing storage buffers and tile masks. The frame block grows from 3,840 to 4,896 bytes per changed upload. |

Eight GLSL function bodies, including GGX, attenuation, cone weighting and normal mapping, match both earlier receivers. The primary Spot lookup still addresses unit 14 and its admitted layer. Nine other original Phase 36 production files matched their prior hashes. Multi-viewport cache, independent ownership and retirement evidence remains tied to the original delivery. Dedicated Hard-only throughput and dense-light scaling were outside this comparison. [Function identities](../../logs/pre_editor/phase-36/receiver-remediation-01/source-checks.json) · [Exact three-file diff](../../logs/pre_editor/phase-36/receiver-remediation-01/remediation-source.patch)

## First use and build

| Fresh process, median | Warehouse 35 / 36 | Four-owner PCF 35 / 36 |
| --- | ---: | ---: |
| First opaque CPU submission, ms | 407.472 / 410.187 | 403.823 / 410.326 |
| First opaque GPU timestamp interval, ms | 3.875 / 210.484 | 1.077 / 407.454 |
| Launch to first scene presentation, s | 3.340 / 3.391 | 3.208 / 3.294 |

The first GPU interval includes gaps between submitted commands. It cannot separate driver realization, queue waits and device execution. The original Phase 36 Warehouse already showed a 219.338 ms first GPU interval. Process-cold parity remains unestablished. [First-use samples](../../logs/pre_editor/phase-36/receiver-remediation-01/matched-results.json) · [Original first use](../../logs/pre_editor/phase-36/spot-shadows-01/steady-p36-candidate/matched-summary.json)

With three Spot owners and one Point, first Spot and Point Contact edits reached the end of scene submission in **1.196 and 0.887 ms**. Returning to Profile took 0.962 and 1.063 ms. All four edits recorded zero shader compilations, program links and shadow draws. The private observer used the final Release engine archive. Its first run required termination after requesting close with unsaved edits. The corrected observer undid those edits and exited normally with the scene hash intact. The ordinary Editor also reproduced the retained Point and Spot Contact images exactly across the 865,480-pixel region in each fixture. [Edit trace](../../logs/pre_editor/phase-36/receiver-remediation-01/filter-edits-clean/spot-lease.csv) · [Clean exit](../../logs/pre_editor/phase-36/receiver-remediation-01/filter-edits-clean/session.json) · [Preserved first run](../../logs/pre_editor/phase-36/receiver-remediation-01/filter-edits-final/session.json) · [Contact image comparisons](../../logs/pre_editor/phase-36/receiver-remediation-01/local-contact-images.json)

The ordinary solution built **GEngineEditor** and **RigidBodySimulation** with **0 warnings and 0 errors** in Release x64 (35.79 s) and Debug x64 (38.88 s). Release RBS loaded with Jolt and closed successfully through its native window. [Release build](../../logs/pre_editor/phase-36/receiver-remediation-01/release-integrated.log) · [Debug build](../../logs/pre_editor/phase-36/receiver-remediation-01/debug-integrated.log) · [Compatibility smoke](../../logs/pre_editor/phase-36/receiver-remediation-01/rbs-compatibility/smoke.json)

| Installed Release file | Verified SHA-256 |
| --- | --- |
| `C:/dev/GEngine-pre-editor/bin/Release/GEngineEditor/GEngineEditor.exe` | `f15b8cd21db17542a220047383fc15d616c0cb4240529e9138050662fbb45910` |
| `C:/dev/GEngine-pre-editor/bin/Release/assets/Shaders/pbr_cascade_shadow.frag` | `18251220f091ff69e81b5e12c516ff74a2da35012db7d793ade20b7b85465c31` |

**The strict performance gate failed.** Phase 36 remains unsealed. Phase 35’s historical strict single-view and whole-frame findings and OD-11 remain **INCONCLUSIVE**. Formal performance qualification remains **SUSPENDED**.
