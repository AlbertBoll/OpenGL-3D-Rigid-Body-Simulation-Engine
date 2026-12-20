# Campaign progress

**Current status** · [Integrated Stage 3B development checkpoint](CURRENT_STAGE.md). The [consolidated roadmap](ARCHITECTURE_PLAN.md) covers 3A–3D and 4A–4C. Earlier entries describe their original handoffs.

## 20 December 2026 · Global Shadow Filter and integrated checkpoint

- Supplied the world shadow filter independently of local probes in both opening and live views. Preserved authored light filters in Per Light mode and added explicit, reversible exceptions.
- [Focused verification](GLOBAL_SHADOW_FILTER_REMEDIATION_REPORT.md) covered all three light types, receiver inputs, visual changes, Undo and Redo, save and reopen, Day finite-sun masked replay and Night VDC3 and reflections. The ordinary Editor restarted in an empty Sandbox. All protected scene and field hashes matched.
- The [Owner record](../active/STAGE_3B_INTEGRATED_OWNER_ACCEPTANCE_01.json) and [manifest](../../../pre-editor-checkpoints/stage-3b-integrated-checkpoint.json) identify the authorized development checkpoint. Stage 3C remains unstarted. Phase 43 remains **REJECTED & UNPUBLISHED**.

## 20 December 2026 · Editable Showcase Sandbox

- Replaced the project-only workspace with a fresh editable document. The [project profile](SHOWCASE_PROFILE.md) opens Basic Shapes and pins Showcase. The regular Content Browser and scene transaction handle placement and complete scene replacement.
- Verified three authored entities, transform Undo and Redo, unsaved-change cancellation and first save. Fixed Windows picker URI separators, reopened the file and checked name-conflict protection. Removed the verified test scene and its preview.
- [Ordinary Release verification](SHOWCASE_EDITABLE_SANDBOX_REPORT.md) covered a Night drop, Day double-click, Night resource retirement and a fresh Sandbox after restart. All 79 original scene hashes matched. No additional rendering qualification or publication.

## 20 December 2026 · Ordinary Stage 3B delivery

- [Rebuilt GEngineEditor through the solution](STAGE_3B_REPORT.md#ordinary-release-delivery). Both local Visual Studio configurations and the Showcase launcher target the same Release x64 executable. The [new identity](STAGE_3B_RELEASE_02.json) differs from the preserved review executable only in two timestamp fields.
- The [ordinary Day → Night → Day → Night check](SCENE_SWITCHING_REMEDIATION.md#ordinary-release-delivery) passed with the saved display settings. Both return crops matched exactly. One ordinary Editor was left open in Night. The [Sun Temple check](STAGE_3B_REPORT.md#sun-temple-follow-up) found existing edge variability and no evidence of a regression in the changed path. Owner acceptance remains pending.

## 20 December 2026 · Stage 3B first review

- Reproduced selection without opening, an outgoing image under a pending request and lost cancellation feedback. [Verified direct Night and Day → Night → Day → Night](SCENE_SWITCHING_REMEDIATION.md) before measurement and again on the preserved review executable. Sponza, Sun Temple and Warehouse also opened.
- Packed the validated lighting lists for upload, partitioned cache claims and paired incident reads. The field uses 571,387,692 fewer GPU bytes. The [matched study](STAGE_3B_REPORT.md) measured 31.12 FPS in the heaviest static view and 35.35 FPS in matched free flight. The 8.5 ms lighting target and remaining frame-time outliers stay visible.
- The preserved review build rendered the [recorded flight](<../../../ShowcaseVideos/Final 60 Hz/Bistro_Night_Stage_3B.mp4>) at 36.11 FPS. The video is 60 FPS. No visual concession, Owner acceptance, publication, Stage 3C work or Phase 43 approval occurred.

## 20 December 2026 · Integrated Stage 3A acceptance

- [Owner acceptance](../active/STAGE_3A_INTEGRATED_OWNER_ACCEPTANCE_01.json) records PASS on the [ordinary Editor](NORMAL_EDITOR_SHOWCASE_INTEGRATION_REPORT.md) after [Contact Hardening review](CONTACT_HARDENING_PERFORMANCE_REMEDIATION.md). The [checkpoint manifest](../../../pre-editor-checkpoints/stage-3a-integrated-checkpoint.json) identifies the development inputs under `pre-editor-stage-3a-integrated-checkpoint`. The [profile and setup](SHOWCASE_PROFILE.md) preserve project-specific selection and resource admission.
- Contact Hardening now keeps eligible single-sun masked replay. Day P95 improved from 50.11 to 18.99 ms on the matched route. The longer run includes an isolated presentation stall. Keep the 16.67 ms Day goal aspirational.
- Night kept VDC3, hybrid reflections and planar visibility with all four filters. Contact averaged 29.36 and 27.87 FPS in two fixed views and 32.45 FPS in navigation. Keep the two 30 FPS requirements, the 8.5 ms lighting design target, frame-time tails and the full fidelity and workflow roadmap open.
- The Owner authorized one integrated development commit and annotated tag. No qualification was repeated. Stage 3B requires a separate start. Phase 43 remains **REJECTED & UNPUBLISHED**.

## 19 December 2026 · Stage 0

- Matched the worktree, local origin ref, annotated tag, tree, publication receipt and independent Owner visual record. PRE_EDITOR starts with no tracked changes. All four persistent worktrees remain registered.
- C: opened at 23.07 GiB free. Inventoried allocated streams by file ID, skipped reparse entries and compared protected inputs with their reference hashes.
- [Cleanup closed](DISK_CLEANUP_REPORT.md) at 54.348 GiB free, up 31.282 GiB. Recovered private caches and stock duplicates, archived 2,013 trial readbacks losslessly and compressed 2,233 closed build and log files. All 7,166 protected identities, worktree status and index entries matched. The original review check and the Sponza, Day and Temple controls passed.

## 19 December 2026 · Stage 1

- Reviewed the [roadmap](../proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md), [Owner comparison](../BISTRO_NIGHT_OWNER_REVIEW.md), [visual acceptance](../BISTRO_NIGHT_OWNER_VISUAL_ACCEPTANCE.md), [research](../bistro_night/RESEARCH.md), [timing](../bistro_night/PERFORMANCE.md), [integration](../bistro_night/INTEGRATION.md), prior lighting, reflection, performance and residency decisions. Kept the reference route and rejected trials as controls.
- The six-pass mean costs of 263.26 and 277.62 ms require independent 7.90× and 8.33× gains. The smaller three-pass cost split cannot establish the final-field budget. Prioritize the coupled sampling decision and measure the missing split in a private copy.
- [Isolated 4× timers](../../../logs/pre_editor/realtime-lighting/field1/ledger.json) exposed 38.934 / 34.435 ms outside the two transport dispatches in focused stationary / moving windows. Readbacks ran later. Discarded their repeated rows and the next failed capture from analysis. A local GL check reproduced stale data, rebinding the buffer corrected it. [Verified capture](../../../logs/pre_editor/realtime-lighting/field3/samples.json) checked every address on 14 views and recovered the accepted display within one code.
- [Frequency study](../../../logs/pre_editor/realtime-lighting/queue1/summary.json) replayed 13 distinct views with all six-pass inputs. Strong sharing guards rarely trigger. The fast one-ray control misses bright metal details. [Native 1×](../../../logs/pre_editor/realtime-lighting/n1/ledger.json) and [2×](../../../logs/pre_editor/realtime-lighting/n2/ledger.json) used the existing forward fallback and left all settings on disk intact.
- [Software](../../../logs/pre_editor/realtime-lighting/post1/results.json), [native triangles](../../../logs/pre_editor/realtime-lighting/native4/summary.json) and [hardware boxes](../../../logs/pre_editor/realtime-lighting/boxes1/summary.json) consumed 1,319,165 identical rays. The [independent scan](../../../logs/pre_editor/realtime-lighting/oracle1/oracle.json) found disagreement across 23 rays. The Vulkan test used a child-only filter for the failing switchable-graphics layer. No system setting or production backend changed.
- [Native AA comparison](COMPARE.html) matched ten views to the 4× reference and Cycles. S2x kept 82.1% of high-frequency detail amplitude and raised motion error. DLAA, SR, RR, TAA, T2x, specular filtering and CMAA2 were assessed without integrating them. No AA choice changed.
- [Direct stencil reuse](../../../logs/pre_editor/realtime-lighting/basis1/summary.json) tested six views with original per-lane weights. The guarded version was slower. The faster one differed by up to 142 codes. The study also found no safe general replacement for the original glossy procedure.
- Retired 1,280 duplicate probe assets and DLLs after byte checks. The [closing comparison](../../../logs/pre_editor/realtime-lighting/finish.json) matched all 7,166 protected identities and Git guards again with 50.84 GiB free. The existing review tool passed. [Read-only verification](experiments/verify.py) reproduced all three timing ledgers, compared 16 scene controls and evidence identities, checked disputed hits and verified 70 original images and viewer data.

**Stopped at the [Stage 1 architectural blocker](ARCHITECTURE_FEASIBILITY_REPORT.md).** The full-route 30 FPS objective remains unmet in both groups. The original 4× option, ordinary Release, six-pass assets and independent Owner decision stand. No Stage 2, phase operation or publication occurred.

## 19 December 2026 · Stage 2A

- Verified the published branch and tag at `d4a473b`. Updated [objectives](OBJECTIVES.md) and [decisions](ARCHITECTURE_DECISIONS.md) for mandatory performance and controlled real-time Night compromises. Kept the six-pass reference, accepted scenes, existing settings, data and earlier evidence.
- Implemented one opt-in [compact visibility and material architecture](STAGE_2A_REPORT.md). The initial texture-view fallback and the earlier sharing trial remain recorded. Per-sample refinement on masked, mixed, emitting and glossy surfaces retained detail while bringing combined GPU cost from 38.02 / 32.95 to **5.73 / 5.76 ms** stationary / moving. Scratch fell by 161.91 MiB.
- Compared [four matched AA configurations](STAGE_2A_COMPARE.html) at native resolution. Kept 4×. The three final coverage rates reproduced their measured captures with the workload counters removed. The [checks](stage2a/README.md) record exact ownership, normal differences, the Sponza cold mismatch, Sun Temple timing variation and the slower street frame. The lowest observed free GPU memory across the new successful Night comparisons was 1,092 MiB. C: retained over 37 GiB. No cleanup or rebake occurred.
- **Stopped at Stage 2A.** Complete focused 4× frames were 224.31 / 267.40 ms. Lighting and reflections still exceed the frame budget. Separate stationary and moving 30 FPS qualification and final Owner visual review remain open. No Stage 2B, Stage 2C, approval or publication. Phase 43 remains REJECTED & UNPUBLISHED.

## 19 December 2026 · Stage 2B

- Preserved the [local Stage 2A inputs](../../../logs/pre_editor/realtime-lighting/lbEntry/files.json) and rebuilt the matched control in isolation. Compared a directional cut, parallel finite-light evaluation and a bounded incident cache. Kept the latter [opt-in](STAGE_2B_REPORT.md). The installed reference, field, Stage 2A shaders and original reflection control are unchanged.
- Lighting including preparation measured **18.33 / 18.27 ms** stationary / moving against 134.71 / 129.49 ms in the matched control. The full cold café lead-in cost 26.47 ms of lighting. A second launch measured 18.31 / 18.40 ms. Visibility and materials remained at 5.76 / 5.60 ms in the primary run. Minimum sampled free GPU memory on the two final runs was 1,122 MiB.
- [Compared 13 views](STAGE_2B_COMPARE.html), 12 Cycles matches, 21 local regions and four pan changes. The reversed capture order reproduced all 26 HDR and display buffers. The five-pose off switch reproduced Stage 2A. Forced overflow differed by at most one display code. The [legacy holds](stage2b/README.md#legacy-checks) retain Sponza's small image mismatches and timing variation in both orders. Day and Temple matched both captures.
- **Stopped at Stage 2B.** The 8.5 ms lighting target and full 30 FPS requirements remain open. Complete focused frames were 107.96 / 163.33 ms. No rebake, external SSD writes, AA default change, Stage 2C, phase approval or publication. Phase 43 remains REJECTED & UNPUBLISHED.

## 19 December 2026 · Stage 2C

**Historical prototype.** The two-view selection, fixed 96-column working set and review status in this entry predate the [accepted stability and frame-pacing changes](ARCHITECTURE_DECISIONS.md#accepted-stage-2c-baseline).

- Preserved the [local 2A and 2B source and control identities](../../../logs/pre_editor/realtime-lighting/rcEntry/snapshot.json). Evaluated probe-only reflections, screened direct screen-space coverage using 1,319,165 prior ray records and retained [probes plus selective planar visibility](STAGE_2C_REPORT.md). No per-frame BVH traversal, light replay, prior-frame shading or rebake.
- The matched focused reflection pass fell from 82.70 / 137.20 to **1.26 / 1.40 ms**. Full-route recurring reflection measured 1.28 / 1.38 ms, or an estimated 4.14 / 4.07 ms when charged all incremental visibility, material and lighting time. The two warm generation measurements were 24.84 / 19.56 ms once per generation.
- Two earlier runs stopped under memory pressure. Kept both incomplete. The selected 96-column path saved 49.18 MiB over 2B and held at least 1,146 MiB free in the [12-tour test](../../../logs/pre_editor/realtime-lighting/rcEndurance/results.json). The complete Editor averaged **34.98 FPS stationary and 34.63 FPS moving**. Café and descent means still missed 30 FPS. Street remained adverse and both group P95s exceeded 33.33 ms.
- [Compared 13 views](STAGE_2C_COMPARE.html), 21 regions, 12 Cycles matches and four pan changes. Chrome and the scooter lost some local detail and reflected lamp edges shifted. Reversed capture order changed one display pixel on street. The disabled path reproduced the five 2B pairs. Both run orders in Sponza, Bistro Day and Sun Temple matched all HDR and display bytes and resource counts.
- **Stopped at Stage 2C.** Preserved the six-pass Owner reference, earlier sources, AA default and installations. Only new duplicate readbacks and private assets share storage. The system drive retained over 22 GiB free and the external SSD was untouched. Owner visual review remains open. No Stage 3, approval or publication. Phase 43 remains REJECTED & UNPUBLISHED.

## Stage 2C acceptance and original Stage 3A handoff

The [Owner decision](../active/STAGE_2C_UNIFIED_SHOWCASE_OWNER_ACCEPTANCE_01.json) accepted the stability remediation and unified FramePacing build for continued development. Preserve up to four current-frame planar views and adaptive 96/64-column memory-pressure handling. The stationary Night café and navigation tails remain open.

The [Stage 3A report](STAGE_3A_REPORT.md) records the local masked geometry and overdraw optimization. The [original Release identity](STAGE_3A_RELEASE_01.json) preserves that earlier handoff. The integrated acceptance above supersedes its pending status. The current dependency on High Fidelity resources and eight eligible baked groups is a [generalization limitation](ARCHITECTURE_PLAN.md#stage-3c-renderer-performance-and-generalization).

## Consolidated roadmap amendment

This documentation amendment reserves 3B for lighting and frame time, 3C for renderer performance, scalability and generalization, and 3D for PBR correctness and surface fidelity. [4A](ARCHITECTURE_PLAN.md#stage-4a-lighting-production-integration) restores Lighting Production Integration. [4B](ARCHITECTURE_PLAN.md#stage-4b-final-renderer-integration) integrates the ordinary Release Editor. [4C](ARCHITECTURE_PLAN.md#stage-4c-final-qualification-and-owner-review) qualifies the unified Showcase and a previously unoptimized compatible scene through the complete Editor workflow. Final acceptance belongs to the Owner.

No renderer work, bake, repeated validation, disk cleanup or later stage was initiated by this amendment. That roadmap amendment granted no publication or phase approval.
