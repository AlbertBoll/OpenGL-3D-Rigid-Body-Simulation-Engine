# Stage 3A · Masked Geometry and Overdraw Optimization

**20 December 2026 · Owner manual review PASS · Integrated development checkpoint**

The [Owner acceptance](../active/STAGE_3A_INTEGRATED_OWNER_ACCEPTANCE_01.json) covers the ordinary Release x64 Editor, Showcase integration and [Contact Hardening review](CONTACT_HARDENING_PERFORMANCE_REMEDIATION.md). The reviewed executable SHA-256 is `771a9fd46709fd2d63a6d3ebb0fb0c551c34a8a3d1a975075aabcdf14b3be3f5`. The [checkpoint manifest](../../../pre-editor-checkpoints/stage-3a-integrated-checkpoint.json) binds the source inputs and project profile. A later executable at the same mutable build path has different bytes. Its identity is separate from the accepted review.

**Stage 3B entry baseline** is the commit identified by the annotated tag `pre-editor-stage-3a-integrated-checkpoint` on `pre-editor/refactor`. Stage 3B is unstarted and requires separate authorization. Use the [Showcase project profile](SHOWCASE_PROFILE.md) with the existing local project. Earlier candidate records and their review status describe the handoffs at the time.

On the matched Day route, finite-sun masked replay raised Contact Hardening from 32.55 to 68.49 FPS and reduced P95 from 50.11 to 18.99 ms. The extended run included a 105.77 ms interval with 91.49 ms in presentation. Night with its authored Contact setting measured 29.36 FPS at the opening camera, 27.87 FPS in the demanding stationary view and 32.45 FPS in motion. The mandatory 30 FPS stationary objective remains unmet. Navigation tails and the 8.5 ms lighting design target remain open.

[Ordinary Editor integration](NORMAL_EDITOR_SHOWCASE_INTEGRATION_REPORT.md) · [Open Bistro Day](../../../Open-GEngine-Showcase.cmd) · [Stage 3A report](STAGE_3A_REPORT.md) · [Release identity](STAGE_3A_RELEASE_01.json) · [Roadmap](ARCHITECTURE_PLAN.md) · [Decisions](ARCHITECTURE_DECISIONS.md)

**Current launch path.** Build `GEngineEditor` in [GEngine.sln](../../../GEngine.sln) with Release x64. F5 or Ctrl+F5 opens the normal project browser. Choose `C:\dev\GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject`. The shortcut passes this same project to the [ordinary Editor](../../../bin/Development/Release/GEngineEditor/GEngineEditor.exe). Both use the project profile and normal saved display settings.

The [original Stage 3A review executable](../../../runtime/UnifiedShowcase/Stage3A/Release/GEngineEditor/GEngineEditor.exe) remains preserved with SHA-256 `33212efa07369e2ed04774a550ad30444b4887715da3f6d9734546183ea909bd`. Its [original launcher](../../../logs/pre_editor/unified-showcase/normal-editor/before/Open-GEngine-Showcase.cmd) and [prior stage pointer](../../../logs/pre_editor/unified-showcase/normal-editor/before/CURRENT_STAGE.md) record the historical workflow. The figures below describe that candidate.

The Day live rotation and free-camera route reached **83.18 FPS, 15.84 ms P95 and 18.11 ms P99**. On identical positions the P95 was 17.50 ms. The 16.67 ms goal remains open across views. The Night café, lighting budget and final performance qualification remain open. The [cross-stage quality requirements](ARCHITECTURE_PLAN.md#cross-stage-quality-requirements) apply throughout 3A–3D and 4A–4C.

The optimization still requires compatible High Fidelity resources and at least eight eligible baked groups. [Stage 3C](ARCHITECTURE_DECISIONS.md#stage-3c-generalization) will evaluate how ordinary unbaked and small scenes can benefit while retaining safety checks.

## Accepted starting point

The [Owner decision](../active/STAGE_2C_UNIFIED_SHOWCASE_OWNER_ACCEPTANCE_01.json) accepted [stability remediation](STAGE_2C_STABILITY_REMEDIATION.md) and the [unified FramePacing candidate](SHOWCASE_FRAME_PACING_AND_MOTION.md) for continued development. The [original stage pointer](../../../logs/pre_editor/unified-showcase/stage3a/entry/CURRENT_STAGE.md), [Stage 2C identity](STAGE_2C_UNIFIED_SHOWCASE_RELEASE_01.json) and [FramePacing Release](../../../runtime/UnifiedShowcase/FramePacing/Release/GEngineEditor/GEngineEditor.exe) preserve that baseline. Its executable SHA-256 is `e271de3922475542d14e7dad9d67a177ab999e45ba0dc257794b99fb54001d6b`. The [six-pass visual reference](../BISTRO_NIGHT_OWNER_VISUAL_ACCEPTANCE.md) remains immutable.

## Roadmap after Stage 3A

[3B · Lighting Cache and Frame-time Optimization](ARCHITECTURE_PLAN.md#stage-3b-lighting-and-frame-time) → [3C · Renderer Performance, Scalability and Generalization](ARCHITECTURE_PLAN.md#stage-3c-renderer-performance-and-generalization) → [3D · PBR Material Correctness and Surface Fidelity](ARCHITECTURE_PLAN.md#stage-3d-material-correctness-and-surface-fidelity)

[4A · Lighting Production Integration](ARCHITECTURE_PLAN.md#stage-4a-lighting-production-integration) → [4B · Final Renderer Integration](ARCHITECTURE_PLAN.md#stage-4b-final-renderer-integration) → [4C · Final Qualification and Owner Review](ARCHITECTURE_PLAN.md#stage-4c-final-qualification-and-owner-review)

**Scope.** Acceptance permits continued development. No performance waiver, production approval or later-stage execution follows. Phase 43 remains **REJECTED & UNPUBLISHED**.
