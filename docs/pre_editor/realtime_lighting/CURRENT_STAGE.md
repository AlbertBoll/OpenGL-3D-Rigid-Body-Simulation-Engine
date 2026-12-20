# Stage 3B integrated development checkpoint

**20 December 2026 · Owner-accepted Stage 3B · Global Shadow Filter remediation verified**

The [final ordinary Release](GLOBAL_SHADOW_FILTER_REMEDIATION_REPORT.md) has SHA-256 `cc014c3996b44496ac64c930f816f1d423ae4728ceaebdf38a2dc7113ca4937e`. The [checkpoint manifest](../../../pre-editor-checkpoints/stage-3b-integrated-checkpoint.json) identifies the production inputs for `pre-editor-stage-3b-integrated-checkpoint`. The [Owner record](../active/STAGE_3B_INTEGRATED_OWNER_ACCEPTANCE_01.json) distinguishes prior review from the final focused verification.

Use **World Settings → Rendering → Shadow Filter** to change all lights set to **Use World**. Choose a **Force** option on an individual light for an exception. The [project guide](SHOWCASE_PROFILE.md) covers the controls. Custom-scene creation, all four world settings, save and reopen, clearing an override and Bistro Day → Night passed. The [inspection workspace](../../../logs/pre_editor/unified-showcase/stage3b/shadowReview/owner.png) is an editable Sandbox.

The [ordinary Release x64 Editor](../../../bin/Development/Release/GEngineEditor/GEngineEditor.exe) opens the canonical Showcase in an editable **Untitled Sandbox**. Start in **Engine Content / Basic Shapes** or use the **Showcase** shortcut. **New Scene** creates a fresh in-memory document. Ctrl+S names the first save under Project Assets / Scenes. Reopening the project always starts empty.

The [Sandbox delivery report](SHOWCASE_EDITABLE_SANDBOX_REPORT.md) records the earlier authoring and scene-opening checks on SHA-256 `0ec877947a7cf23cc57656374583fde3dede4756c24bd101a12b47c2b762b881`. That workflow superseded the earlier [no-scene workspace](SHOWCASE_STARTUP.md).

## Accepted Stage 3B delivery history

The [post-cleanup handoff](../../../STAGE_3B_COMPREHENSIVE_DISK_CLEANUP_REPORT.md) recovered **40.565 GiB net** and left **63.365 GiB free** with Bistro Night live. The solution build and both Visual Studio launch configurations retained the same ordinary executable. The launcher and [single return check](../../../logs/pre_editor/unified-showcase/stage3b/delivery/compared.json) passed. The [handoff viewport](../../../logs/pre_editor/unified-showcase/stage3b/delivery/night2.png) shows the end of that check.

The earlier ordinary Editor completed Stage 3B. Its [Release identity and production hashes](STAGE_3B_RELEASE_02.json) record SHA-256 `6451331a46031c23c54b9962999fea0888ebedc73d802647ce9bf9b52967f5fe`. The final [Day → Night → Day → Night check](SCENE_SWITCHING_REMEDIATION.md#ordinary-release-delivery) passed. Only this Editor was left open in [Bistro Night](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/night2.png).

- [Open-GEngine-Showcase.cmd](../../../Open-GEngine-Showcase.cmd) and Visual Studio F5 and Ctrl+F5 use the ordinary Release x64 target. Select `C:\dev\GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject` in the normal project browser.
- The [Stage 3B performance results](STAGE_3B_REPORT.md) and [Day-to-Night video](<../../../ShowcaseVideos/Final 60 Hz/Bistro_Night_Stage_3B.mp4>) belong to the preserved [first review candidate](STAGE_3B_RELEASE_01.json). Only two linker timestamp fields differ between the two historical Stage 3B executables. The earlier demanding view improved from 26.07 to 31.12 FPS, matched free flight from 31.27 to 35.35 FPS, and the opening hold averaged 33.32 FPS. The focused delivery check preserved the Owner's saved 30 FPS limit.
- The heavy view's measured lighting work fell from 30.40 to 23.49 ms. The 8.5 ms design target remains open. Some intervals still exceeded 33.33 ms.
- The [Sun Temple follow-up](STAGE_3B_REPORT.md#sun-temple-follow-up) favors existing edge variability. The changed lighting path is inactive for that field. The two individual differences remain unexplained at the sample level.
- The [remaining stages](ARCHITECTURE_PLAN.md) retain renderer generalization, hybrid reflection expansion, PBR and surface fidelity, Lighting Production Integration and final qualification. Stages 3C–4C require separate authorization. Phase 43 remains **REJECTED & UNPUBLISHED**.

[Roadmap](ARCHITECTURE_PLAN.md) · [Decisions](ARCHITECTURE_DECISIONS.md) · [Progress](PROGRESS_REPORT.md) · [Objectives](OBJECTIVES.md)

## Accepted Stage 3A baseline

The [Owner acceptance](../active/STAGE_3A_INTEGRATED_OWNER_ACCEPTANCE_01.json) covers the ordinary Release x64 Editor, Showcase integration and [Contact Hardening review](CONTACT_HARDENING_PERFORMANCE_REMEDIATION.md). The reviewed executable SHA-256 is `771a9fd46709fd2d63a6d3ebb0fb0c551c34a8a3d1a975075aabcdf14b3be3f5`. The [checkpoint manifest](../../../pre-editor-checkpoints/stage-3a-integrated-checkpoint.json) binds the source inputs and project profile. A later executable at the same mutable build path has different bytes. Its identity is separate from the accepted review.

The annotated tag `pre-editor-stage-3a-integrated-checkpoint` identifies the [published baseline](STAGE_3A_PUBLICATION_REPORT.md) on `pre-editor/refactor`. The [ordinary Editor integration](NORMAL_EDITOR_SHOWCASE_INTEGRATION_REPORT.md), [Stage 3A report](STAGE_3A_REPORT.md) and [Release identity](STAGE_3A_RELEASE_01.json) describe that earlier work.

On the matched Day route, finite-sun masked replay raised Contact Hardening from 32.55 to 68.49 FPS and reduced P95 from 50.11 to 18.99 ms. The extended run included a 105.77 ms interval with 91.49 ms in presentation. Night with its authored Contact setting measured 29.36 FPS at the opening camera, 27.87 FPS in the demanding stationary view and 32.45 FPS in motion. That checkpoint left the stationary objective, navigation tails and lighting budget open.

The [original Stage 3A review executable](../../../runtime/UnifiedShowcase/Stage3A/Release/GEngineEditor/GEngineEditor.exe) remains preserved with SHA-256 `33212efa07369e2ed04774a550ad30444b4887715da3f6d9734546183ea909bd`. Its [original launcher](../../../logs/pre_editor/unified-showcase/normal-editor/before/Open-GEngine-Showcase.cmd) and [prior stage pointer](../../../logs/pre_editor/unified-showcase/normal-editor/before/CURRENT_STAGE.md) record the historical workflow. The figures below describe that candidate.

The Day live rotation and free-camera route reached **83.18 FPS, 15.84 ms P95 and 18.11 ms P99**. On identical positions the P95 was 17.50 ms. The 16.67 ms goal remains open across views. The Night café, lighting budget and final performance qualification remain open. The [cross-stage quality requirements](ARCHITECTURE_PLAN.md#cross-stage-quality-requirements) apply throughout 3A–3D and 4A–4C.

The optimization still requires compatible High Fidelity resources and at least eight eligible baked groups. [Stage 3C](ARCHITECTURE_DECISIONS.md#stage-3c-generalization) will evaluate how ordinary unbaked and small scenes can benefit while retaining safety checks.

## Accepted starting point

The [Owner decision](../active/STAGE_2C_UNIFIED_SHOWCASE_OWNER_ACCEPTANCE_01.json) accepted [stability remediation](STAGE_2C_STABILITY_REMEDIATION.md) and the [unified FramePacing candidate](SHOWCASE_FRAME_PACING_AND_MOTION.md) for continued development. The [original stage pointer](../../../logs/pre_editor/unified-showcase/stage3a/entry/CURRENT_STAGE.md), [Stage 2C identity](STAGE_2C_UNIFIED_SHOWCASE_RELEASE_01.json) and [FramePacing Release](../../../runtime/UnifiedShowcase/FramePacing/Release/GEngineEditor/GEngineEditor.exe) preserve that baseline. Its executable SHA-256 is `e271de3922475542d14e7dad9d67a177ab999e45ba0dc257794b99fb54001d6b`. The [six-pass visual reference](../BISTRO_NIGHT_OWNER_VISUAL_ACCEPTANCE.md) remains immutable.

## Roadmap after Stage 3A

[3B · Lighting Cache and Frame-time Optimization](ARCHITECTURE_PLAN.md#stage-3b-lighting-and-frame-time) → [3C · Renderer Performance, Scalability and Generalization](ARCHITECTURE_PLAN.md#stage-3c-renderer-performance-and-generalization) → [3D · PBR Material Correctness and Surface Fidelity](ARCHITECTURE_PLAN.md#stage-3d-material-correctness-and-surface-fidelity)

[4A · Lighting Production Integration](ARCHITECTURE_PLAN.md#stage-4a-lighting-production-integration) → [4B · Final Renderer Integration](ARCHITECTURE_PLAN.md#stage-4b-final-renderer-integration) → [4C · Final Qualification and Owner Review](ARCHITECTURE_PLAN.md#stage-4c-final-qualification-and-owner-review)

**Scope.** Acceptance permits continued development. No performance waiver, production approval or later-stage execution follows. Phase 43 remains **REJECTED & UNPUBLISHED**.
