# Lighting signal delivery | Approved checkpoint

**Owner approval with documented exceptions · 16 December 2026**

The Owner approved the lighting signal delivery correction and **Center gizmo** in the ordinary Visual Studio **Release x64** Editor identified below. This decision supersedes the provisional decision and the pending manual status in the [original Owner review](LIGHTING_SIGNAL_DELIVERY_OWNER_REVIEW.md). That report and its evidence remain byte-exact. Links to raw measurements, local studies, viewers and recovery archives refer to the retained local workspace.

**The Owner accepts the unresolved stationary Bistro performance limitation for this checkpoint only.** The first comparison missed P95 and P99 against both the approved build and historical Recovery. The single reverse comparison met both sets of limits. FPS fell 2.79% in the first comparison and 1.14% in reverse. The cause remains unresolved. Full performance non-regression remains unproven. All future thresholds and previous misses stand.

**Overall visual quality remains substantially below the official Sun Temple images and the matched Cycles references.** All six mandatory visual requirements remain open. Phase 43 remains **rejected and unpublished**.

## What the Owner reviewed

| Item | Identity |
| --- | --- |
| Installed `bin/Development/Release/GEngineEditor/GEngineEditor.exe` | 9,197,568 bytes · SHA-256 `6cbfc75323913257694eacce83e221f13e43589af4a1866972e6466b641f9782` |
| Approved comparison executable | SHA-256 `a11b5efbf5ff284e059b71c6d572e692087379f8bcff99b554b475800df85bb2` |
| [Approved parent](../../pre-editor-checkpoints/asset-pipeline-progressive-loading-approved.json) on `pre-editor/refactor` | `642d91f4162fc02dec5fad9cf2bd4f052743f261` · `pre-editor-asset-pipeline-progressive-loading-approved` |

- The [offline conversion helper](../../tools/packed_material.py) omits an inferred, uniformly zero visibility channel and retains authored occlusion, including black. This restored the baked indirect diffuse contribution and the separate indirect specular response. The [material upload](../../GEngine/src/Renderer/SubmissionUploads.h) respects the normal binding, mesh tangent availability and material request independently of AO. No global project migration or lighting gain was applied.
- The transform pivot projected near the bottom in the approved layout too. [Center gizmo](LIGHTING_SIGNAL_DELIVERY_OWNER_REVIEW.md#editor-change-and-limits) offers a camera adjustment for a hard-to-reach pivot when the field has room. It preserves the selection, object transform and visibility preferences. The prior docked, maximized, transform, visibility and switching checks stand, including the small maximized translation-undo image residual.
- Reuse the [six-view comparison](lighting_signal/index.html) and [original study](SUN_TEMPLE_GENERALIZATION_OWNER_REVIEW.md). The earlier corrected lighting build recovered detail in the vaults, stairs and pedestal. Its mean absolute display-luma error fell from 40.91 to 8.27 against matched Cycles. The installed Editor reproduced its Hall display exactly. These results leave dark interiors, abrupt lighting transitions, contact defects, missing reflected radiance and weak surface relief open. Official images provide visual context. Matched Cycles supplies the technical comparison.

## Stationary Bistro investigation

The [original traces](../../logs/pre_editor/lighting-closure/forward.json) reproduced the misses. They showed a cluster of long intervals without identifying the cause. The [bounded plan](../../logs/pre_editor/lighting-closure/plan.json) then reversed launch order once, retaining only the stationary block. The [reverse results](../../logs/pre_editor/lighting-closure/reverse.json) came from two ordinary Editor processes, candidate first. No further samples, pooling or best-run selection.

All rows show **approved → candidate**, regardless of launch order. Limits apply to the candidate. Tail values are milliseconds.

| Launch order | FPS | P95 | P99 | Change in FPS / P95 / P99 | Matched | Recovery |
| --- | ---: | ---: | ---: | --- | --- | --- |
| Approved first | 116.164 → 112.926 | 9.3501 → 10.1836 | 10.9440 → 12.0207 | −2.79% / +8.91% / +9.84% | **P95 and P99 miss** | **P95 and P99 miss** |
| Candidate first | 116.186 → 114.858 | 9.4053 → 9.8126 | 9.9662 → 10.3506 | −1.14% / +4.33% / +3.86% | Within | Within |

The retained rule requires at least 95% of reference FPS. Allowed increases are the larger of 5% or 0.2 ms for P95 and 5% or 0.5 ms for P99. Each matched row uses its own approved arm. The [historical Recovery](bistro_performance/cost.json) reference stays fixed.

| Reference | Minimum FPS | Maximum P95 ms | Maximum P99 ms |
| --- | ---: | ---: | ---: |
| Original approved arm | 110.3554 | 9.817605 | 11.49120 |
| Reverse approved arm | 110.3766 | 9.875565 | 10.46620 |
| Historical Recovery | 111.7272 | 10.154970 | 11.04327 |
| Absolute | 60 | 16.67 | 20 |

**Measurement boundary.** All four windows met the absolute numerical limits. Each used 2,000 consecutive PID-filtered ETW event 184 submission intervals after discarding 120, one submitting thread, QPC timing, reciprocal-mean FPS and nearest-rank tails. Window, client, token sequence and submission results agreed. No events or buffers were lost. The display outcome remains [`UNQUALIFIED_MAPPING`](../../logs/pre_editor/phase-43/calibration-03/measurement-disposition.md). Whole-frame qualification remains outstanding.

**Where time changed.** In the first pair, 162 candidate intervals exceeded the matched P95 limit and 32 exceeded the P99 limit, versus 47 and 18 for approved. Of those 32, 30 occurred in intervals 251–1,000. The longest candidate interval was shorter than the longest approved interval in both orders. The mean submission interval rose by 0.247 ms in the original pair and 0.099 ms in reverse. The [same-thread event breakdown](../../logs/pre_editor/lighting-closure/trace.py) places +0.253 and +0.094 ms respectively between DXGI event 43 and the next event 42. The other two segments together changed by −0.006 and +0.006 ms, rounded independently.

No thumbnail publication fell inside any scored window. The gizmo field was inactive. Mean sampled GPU clocks were 1,525 versus 1,513 MHz originally and 1,524 MHz for both in reverse. Both builds had lower P99 in reverse. The slowdown followed the candidate in both orders, but the threshold violation occurred in only one. These traces lack the CPU stacks and GPU completion timing needed to distinguish work, driver waits and scheduling. The cause remains unresolved. No optimization or lighting change was made.

**Controls and safety.** Both visits reused Bistro Frontage, its camera, seed, receiver, uncapped settings and 1600 × 960 client. Rendering stayed at 1920 × 1080 physical, OpenGL, full-resolution textures, 4× MSAA, 16× AF and High shadows. The [candidate](../../logs/pre_editor/lighting-closure/new-checked.json) and [approved](../../logs/pre_editor/lighting-closure/old-checked.json) settled crops each matched all 398,242 pixels of the original approved crop. Both bound 127 draws with zero invalid bindings or shader fallback. Reverse peak managed GPU memory was 4,858,816,708 bytes each against 8,589,934,592. Minimum sampled local budget headroom was 2,453,520,384 bytes. Both exited normally with zero refusals and zero live managed bytes. Sampling cannot certify continuous residency.

The original candidate peak increase of 19,917,096 bytes remains recorded. Each reverse visit logged one preview-card error. The stopped optional GPU-engine sampler returned 1, the WDDM sampler returned 0 and ETW supplied the timings. Reuse the [moving Bistro and both Sponza results](LIGHTING_SIGNAL_DELIVERY_OWNER_REVIEW.md#matched-performance-and-resource-checks) within the numerical bands. No other scene or Owner checks were repeated.

## Preservation and decision boundary

The [approved checkpoint](../../pre-editor-checkpoints/lighting-signal-delivery-approved.json) identifies the five reviewed implementation files, these two reviews and the checkpoint record. The [local seal](../../logs/pre_editor/lighting-signal-delivery-publication/seal.json) binds the reviewed source bytes and Git blobs, Release identity, both comparisons and recovery identities. The [local inventory](../../logs/pre_editor/lighting-closure/evidence.json) retains the original evidence, timing inputs and raw traces. The [five-file source archive](../../logs/pre_editor/lighting-closure/implementation.zip) contains exact working bytes relative to the approved parent.

For recovery use a separate extraction of the [original Build 8 package](../../logs/pre_editor/progressive-loading/workspace/release.zip) and apply the [lighting checkpoint overlay](../../logs/pre_editor/lighting-closure/release-x64-overlay.zip) at the extraction root. The [recovery check](../../logs/pre_editor/lighting-closure/recovery.json) verified the executable, four libraries and 319 unchanged members against the [installed inventory](../../logs/pre_editor/lighting-gizmos/final.json). Keep the [parent executable overlay](../../logs/pre_editor/asset-pipeline-progressive-loading-publication/preserved/installed-release-x64-executable.zip) separate. Retain all parent recovery packages, intermediate executables, the corrected SunTempleDelivery project, original assets, bake, cameras, all three baselines and Cycles passes locally. Licensed scene content, private evidence and recovery binaries stay outside Git.

[Free space](../../logs/pre_editor/lighting-closure/space.csv) started at 40.32 GiB, reached 38.97 GiB and recovered to 40.08 GiB. Under the 40 GiB policy, only 1,038 newly generated non-seed cache files from the two closed private profiles were reclaimed. The 20 GiB stop was never reached.

All six [roadmap requirements](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md#mandatory-open-visual-acceptance-criteria) remain **open**.

1. Campaign C — Demand-driven Texture Residency and full-resolution fidelity
2. Static Lighting & Visibility Fidelity Qualification, including natural shadows
3. Surface Detail & PBR Qualification
4. Generalization and final qualification, including whole-frame performance and GPU safety
5. View-dependent Lighting Correctness and Temporal Stability
6. Scene Rendering Generalization

Preserve [all previous misses, scoped dispositions and qualification obligations](PROGRESSIVE_SCENE_LOADING_OWNER_REVIEW.md#remaining-qualification). Frozen Sponza Day/Night and Bistro Interior/Exterior retain original cameras, motion, dirty shadows, 32 contributing lights, six independent shadow owners and strict non-regression. Reflection Architecture and Surface Detail & PBR remain separate future work. San Miguel remains untouched.

The Owner authorized one scoped commit and annotated tag `pre-editor-lighting-signal-delivery-approved` on `pre-editor/refactor`. The exception ends at this checkpoint. No subsequent campaign is authorized.
