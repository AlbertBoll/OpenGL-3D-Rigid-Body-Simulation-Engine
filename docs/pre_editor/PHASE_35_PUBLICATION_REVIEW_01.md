# Phase 35 Owner acceptance and publication status

The Owner manually accepted the final Release Editor as **APPROVED_WITH_DOCUMENTED_EXCEPTIONS**. Production code and Phase 35 scope are frozen. The installed Editor matched the reviewed SHA-256, `de9c2ce8d3aac44749844932d64f5088988b6996459b9dd21a6f3c58d43f283d`. The 56 production and test source identities in the combined delivery records matched the working files. The canonical RBS source also matched its recorded raw digest and index blob. [Owner acceptance and frozen identities](../../logs/pre_editor/phase-35/publication-01/owner-acceptance.json)

## Accepted scope and exceptions

Acceptance covers independent Directional and Point shadows, filtering and contact hardening, first-draw remediation and the shared program cache, selection and physics fixture corrections, multi-viewport cameras and docking, menu dismissal, camera shortcuts and the Pilot Camera layout. P35-01 retains its addressed disposition for the measured workload. [First-draw review](PHASE_35_FIRST_DRAW_REVIEW.md) · [Selection and fixtures](PHASE_35_SELECTION_AND_PHYSICSTESTS_REVIEW.md) · [Multi-viewport review](PHASE_35_MULTI_VIEWPORT_CAMERA_REVIEW.md) · [Menus and shortcuts](PHASE_35_FINAL_UI_CORRECTIONS_REVIEW.md) · [Pilot Camera](PHASE_35_PILOT_CAMERA_LAYOUT_REVIEW.md)

Strict single-view performance, whole-frame selection performance and OD-11 remain **INCONCLUSIVE**. Formal performance qualification remains **SUSPENDED**. The Owner deferred the open performance findings to the consolidated system-wide performance audit. Closure used the existing observations and included no build, test, benchmark or manual validation run. [Selection performance closure](PHASE_35_SELECTION_PERFORMANCE_CLOSURE.md) · [Multi-viewport measurements](PHASE_35_MULTI_VIEWPORT_CAMERA_REVIEW.md)

## Publication integrity

The active component verifier rejected the proposed reuse of earlier interaction evidence. The reviewed Pilot Camera record supplies one current row. Each of the other 19 rows has a historical observation whose recorded inputs differ from the frozen sources. The comparison retained every original evidence identity. [Combined comparison](../../logs/pre_editor/phase-35/publication-01/matrix-reuse.json) · [Verifier result](../../logs/pre_editor/phase-35/publication-01/component-result.json)

| Most recent observation used | Rows | Distinct changed source inputs per group |
| --- | ---: | ---: |
| Independent shadow authoring and readback | 9 | 7 |
| Selection, viewport layout, updates and shared editing | 5 | 4 |
| View direction, projection, gizmo, menu dismissal and shortcuts | 5 | 2 |
| Pilot Camera | 1 | 0 |

The first rejected input was `GEngine/src/Renderer/FrameSubmission.cpp`. The shadow observation records `451c11e7f3ca7ef43208eeb9b7ffa1007f380cffe01abe7e3feea5e017bf691b`. The delivered multi-viewport record and current source both identify `0087147920ab8b11f0fd4812bd128569f3b78c1e9b181629192ef710ec336350`. The verifier compares the original observation's source hashes with the live paths before it consults the checkpoint specification. The current Gallery pilot session contains no replacement per-light authoring readbacks. [Recorded shadow observation](../../logs/pre_editor/phase-35/first-draw-01/observed-directional.json) · [Multi-viewport source identities](../../logs/pre_editor/phase-35/multi-viewport-01/closure.json) · [Active evidence contract](active/EDITOR_COMPONENT_EXPOSURE_AUTHORING_02/CONTRACT.md)

**Publication is blocked before seal.** The Git index is empty. Local HEAD and the verified `origin` branch `pre-editor/refactor` both identify the published Phase 34 commit `ea0e006f0c1905be15d7e6452e68803c558b02a8`. Phase 35 has no seal, commit, annotated tag or publication journal. Phase 36 awaits verified Phase 35 publication. Resuming under the current policy requires matching observation evidence for the outstanding rows. A change to the evidence-reuse rule requires separate governance authorization.
