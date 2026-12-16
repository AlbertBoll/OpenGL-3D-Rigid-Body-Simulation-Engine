# Phase 42 baseline remediation proposal

## Current development baseline

**Scoped Owner PASS · Progressive Scene Loading Build 8 · 16 December 2026 UTC.** The Owner completed manual review using the installed Visual Studio Release x64 Editor and approved [Progressive Scene Loading Build 8](../PROGRESSIVE_SCENE_LOADING_OWNER_REVIEW.md#owner-decision). The [checkpoint and recovery record](../../../pre-editor-checkpoints/asset-pipeline-progressive-loading-approved.json) identifies `pre-editor-asset-pipeline-progressive-loading-approved` on `pre-editor/refactor`. Publication includes [asynchronous asset processing, local DDC and asset hot reload](../ASYNCHRONOUS_ASSET_PROCESSING_DDC_HOT_RELOAD_OWNER_REVIEW.md#integration-status). No separate manual Asset Processing PASS is recorded.

Keep the shared neutral gray PBR preview material, the upper-right viewport progress overlay and continuous Editor workspace visibility. Keep the incoming preview separate from authored data. Retain full-resolution resources, safe navigation and task cancellation, transactional scene publication and exact rollback.

| Progressive loading checkpoint | SHA-256 |
| --- | --- |
| Owner-reviewed installed executable, recovered with the [overlay](../../../logs/pre_editor/asset-pipeline-progressive-loading-publication/preserved/installed-release-x64-executable.zip) | `a11b5efbf5ff284e059b71c6d572e692087379f8bcff99b554b475800df85bb2` |
| Original automated executable | `c5e91c1cbb7563de8a8aa46b648ae9d037bb7cb7052a36730ce216525abd8af0` |
| [Unchanged Build 8 Release x64 package](../../../logs/pre_editor/progressive-loading/workspace/release.zip) | `f4c8afbb7d42d6d96ade758312aa045838af34f0cfbc0092b1b6a12293685e46` |

Apply the overlay to a separate extraction of the original package to recover the reviewed installation. All 323 dependencies match. Retain [Build 9 recovery and the rejected Build 5 evidence](../PROGRESSIVE_SCENE_LOADING_OWNER_REVIEW.md#exact-release-and-recovery), the [matched measurements](../PROGRESSIVE_SCENE_LOADING_OWNER_REVIEW.md#matched-build-5-comparison) and the [disk reclamation record](../DISK_SPACE_RECLAMATION_REPORT.md).

**No performance or visual waiver.** The four direct Build 5 submission comparisons passed. Whole-frame mapping remains unqualified, loading times were mixed and Bistro missed both historical Recovery tail limits in both modes. Preserve every earlier miss, native shader first-use limitation, all six mandatory visual criteria, the frozen workloads and the remaining Phase 43 gates. Phase 43 remains **rejected and unpublished**. No new campaign starts here.

### Previous development and recovery checkpoints

**Scoped Owner PASS · Shader Infrastructure Completion · 15 December 2026.** The Owner completed manual review using the ordinary Visual Studio Release x64 workflow. The [approved OpenGL infrastructure](../SHADER_INFRASTRUCTURE_COMPLETION_OWNER_REVIEW.md#owner-decision) was the preceding development baseline. The [checkpoint and recovery record](../../../pre-editor-checkpoints/shader-infrastructure-approved.json) identifies `pre-editor-shader-infrastructure-approved` on `pre-editor/refactor`. Keep the isolated compiler, unified transactional reload, persistent program binary cache, background task interface and progress, diagnostics, cancellation, recovery, dependent lighting replacement and shared technical reference library.

| Shader checkpoint artifact | SHA-256 |
| --- | --- |
| Owner-reviewed executable recovered with the [executable overlay](../../../logs/pre_editor/shader-infrastructure-publication/preserved/owner-release-x64-executable.zip) | `fe4b9631ba41791eea79ad8d3afd2c5a8a35ad73c9041ab46b120cfb0b92d878` |
| Original automated executable in the package | `5d7feb50ead118e740dd86ca8f2e9708510cd8f9c20231c79c12585368dd52d6` |
| [Original Release x64 package](../../../logs/pre_editor/shader-infrastructure/release.zip) | `194a14ca66efda0d69c9714d0f2f42f4b9ee8ba2844672688e212cceeaa191ce` |

Keep both executable identities. The [323 matching dependencies](../../../logs/pre_editor/shader-infrastructure-publication/reviewed.json) and restored shader files accompany the Owner build. **Native first-use responsiveness remains open.** The ordinary package stalled for 461, 517 and 470 ms during native preparation. Idle deferral still permits presentation and input stalls. The [real-draw warm-up investigation](../SHADER_NATIVE_FIRST_USE_RESPONSIVENESS_FOLLOW_UP.md) closed without adoption. Retain independent UI presentation in a separate process as a deferred option. This PASS grants no blanket performance waiver or final qualification. Phase 43 remains **rejected and unpublished**. No further campaign starts here.

**Scoped Owner PASS · Thumbnail Cache & Resource Isolation · 14 December 2026.** The Owner completed manual review and approved the [persistent scene thumbnail implementation and standard Release x64 Editor](../THUMBNAIL_CACHE_AND_RESOURCE_ISOLATION_OWNER_REVIEW.md#owner-decision) as an earlier development baseline. The [checkpoint and recovery record](../../../pre-editor-checkpoints/thumbnail-cache-isolation-approved.json) identifies `pre-editor-thumbnail-cache-isolation-approved` on `pre-editor/refactor`.

Capture from a successfully rendered active scene. Reuse validated images across sessions, retain stale images during refresh and support saved preview cameras. Keep image loads asynchronous and bounded. Explicit opens take priority. An uncached scene remains draggable with a placeholder and requires no speculative full-scene residency.

| Approved thumbnail checkpoint | SHA-256 |
| --- | --- |
| Standard `GEngineEditor.exe` inside the package | `aa614934f3990df3a48c5ad694263da4d22592ce2580f771e0702f6a6a239617` |
| [Review ZIP](../../../logs/pre_editor/thumbnail-isolation/review.zip) and [preserved copy](../../../logs/pre_editor/thumbnail-isolation-publication/preserved/review.zip) | `bda0c451f671afac98cd8993e901d3e7bcbfd2f91bbc1d455bef221ada93cff5` |

Keep the exact approved archives and matching dependencies before later builds. The ordinary build directory contained a different executable at publication. This PASS leaves all six [mandatory visual acceptance criteria](#mandatory-open-visual-acceptance-criteria), performance gates and historical qualification requirements in force. The approved baseline and recovery checkpoints remain unchanged.

**Campaign C — research completed, production adoption deferred · 15 December 2026.** The Owner declined the implementation. Releasing one texture saved 21.33 MiB in stationary Bistro and nothing in the sampled Sponza and Warehouse views. The benefit did not justify the added resource management and restoration cost. Production retains full texture residency, Campaign B’s resource architecture and the approved thumbnail implementation. The [closure and restoration report](../DEMAND_DRIVEN_TEXTURE_RESIDENCY_CLOSURE.md) and [research review](../DEMAND_DRIVEN_TEXTURE_RESIDENCY_OWNER_REVIEW.md) preserve the performance misses, visual findings and temporal evidence. No qualification gate is waived.

**Scoped Owner PASS · Campaign B — Transactional GPU Resource Residency · 14 December 2026.** The [approved full-residency Editor](../GPU_RESOURCE_RESIDENCY_ARCHITECTURE_OWNER_REVIEW.md#owner-decision) remains the visual fidelity reference for Campaign C. The [Campaign B checkpoint record](../../../pre-editor-checkpoints/campaign-b-gpu-residency-approved.json) identifies the parent `212717e44bc96b5d8194d03f23a0f9c46986bffc`, its tag `pre-editor-campaign-b-gpu-residency-approved` and its recovery dependencies.

| Approved local artifact | SHA-256 |
| --- | --- |
| Standard `GEngineEditor.exe` inside the package | `9f8038ddf761e5ee1d2472c338506b62ce9ab9537fbb79645e0cdff4c31d133a` |
| `logs/pre_editor/campaign-b/integrated03.zip` | `aa9b07337067ff7fdbf4fa743b7871da51489bb7ca938e3cd813e1338a1e796f` |

Preserve the Campaign B package and matching runtime dependencies. The [provisional Local Release decision](../LOCAL_RELEASE_BASELINE_INTEGRATION_OWNER_REVIEW.md#owner-decision) and its annotated tag `pre-editor-local-release-baseline-provisional` at `2945fa100f80b995c86d8c58fa131df4081fd6db` remain an earlier recovery checkpoint. Campaign A remains completed investigation evidence.

Phase 43 remains **rejected and unpublished**. All historical gates, misses, exceptions, frozen controls and recovery checkpoints retain their dispositions. The interaction PASS below remains scoped to its original candidate. No new qualification or development campaign starts here.

Two full-quality Sponza → Bistro → Sponza round trips completed with the device reserve intact. At environment admission, the Editor had 723.72 MiB available for a 378 MiB operation, up from 340 MiB on the failed return. The four handoffs still took 41.02–59.24 s. Cold Sponza grew from 62.51 to 67.16 s, cold opening gaps reached 2.21 s and late diagnostic restoration took 28.65 s. Large thumbnails can still defer under pressure, existing sky preview images can be unreadable and extra shadow allocations can still fail.

Preserve all frame-time and submission-tail misses. Campaign B passed eight absolute and seven Recovery-relative submission windows. Moving Frontage P99 measured 11.3232 ms against 11.09493 ms. Campaign A's stationary Frontage miss remains recorded. Display mapping remains unqualified. Retain expensive selection, the upper Entry reflection gap, other reflection defects, residual light leaks, [large-scene collision requirements](#editor-interaction-regression) and [mandatory lighting requirements](#lighting-production-integration). The earlier four 64–79 s switches and 2.73 GiB temporary-storage observation remain historical evidence.

### Architecture decisions and remaining work

| Area | Decision or outstanding requirement |
| --- | --- |
| GPU Resource Residency Architecture | Campaign B accepted. Account for active, incoming and retiring allocations together. Protect essential Editor resources, full quality and the device reserve. Keep exact recovery data, wait for readers and GPU completion before reclaiming storage, and publish after presentation. Keep explicit scene requests ahead of speculative previews. |
| Shader Infrastructure Completion | Accepted for development. Schedule missing variants, reuse compatible programs, report progress and validate complete replacements before switching readers. Preserve a working generation on failure and retire old resources safely. Continuous input and presentation through native first use remain required. Measure the full interval through activation, including warm-up and first presentation. |
| Asynchronous Asset Processing, Derived Data Cache & Asset Hot Reload | Future dedicated campaign. Extend the task view to imports, texture processing, mesh building, GPU uploads, collision cooking and lighting baking. Reuse existing workers. Track source dependencies and versioned derived products, recover from misses and validate replacements before publication. Keep explicit scene requests ahead of thumbnails. Support cancellation, failure recovery and safe retirement without losing the active scene. This work requires separate authorization. |
| Interactive Lighting Baking and Hot Swap | Provide stable previews and a cancellable Editor build. Install a complete result only when its dependencies still match. |
| Regional Invalidation and Incremental Baking | Track affected transport dependencies, preserve valid unaffected regions and rebuild affected ones. Restore matching results after Undo. |

## Mandatory open visual acceptance criteria

The Owner requires all six criteria below. Campaign B, Thumbnail Cache & Resource Isolation and Shader Infrastructure Completion approvals leave them open. Resolve unacceptable visual defects before final Phase 43 qualification. This amendment starts no implementation campaign.

### Campaign C — Demand-driven Texture Residency

Preserve the visual fidelity of the approved Campaign B full-residency build. Retain original texture resolution, material semantics, mip detail, 4× MSAA, 16× anisotropic filtering, High shadows and existing lighting quality. Visible texture blur, mip popping, forced resolution reductions, hidden LOD bias and lossy compression fail acceptance. If safe operation would compromise fidelity, reduce the proposed memory savings or keep full residency.

### Static Lighting & Visibility Fidelity Qualification

**Future architecture decision after independent scene generalization.** Previous static lighting and visibility campaigns fell short of the Owner’s overall visual quality objective. Static Lighting & Visibility Fidelity remains mandatory for visual acceptance. The choice of representation stays open. After [independent scene generalization](#scene-rendering-generalization), evaluate whether to retain, simplify or replace the existing lighting architecture. Continued repair of the current representation is optional. Reuse prior research and evidence from rejected experiments. Avoid repeating unsuccessful strategies or accumulating scene-specific patches. This strategy authorizes no lighting investigation or implementation during Campaign C.

Resolve residual light leakage, abnormal bright blocks at corners and surface contacts, and discontinuities in lighting and shadows. Correct contact lighting at walls, columns, stairs and architectural ornaments. Verify that directional illumination conveys architectural form and spatial depth. Use the generalization evidence to identify the underlying causes and require the chosen architecture to address them across scenes.

**Natural shadow appearance remains an open acceptance requirement.** The Owner identified unnaturally dark shadows and insufficient shadow detail in Sponza. Physically plausible multi-bounce light transport must provide natural indirect illumination in shaded areas. Preserve architectural detail, correct directional response and spatial depth in shadow while retaining genuinely dark recesses and natural scene contrast. Require natural transitions between directly lit and shaded surfaces, appropriate contact shadows, and correct occlusion of both diffuse and specular light.

Investigate the underlying causes using matched Cycles references with equivalent lighting, materials, cameras and exposure. Do not mask insufficient light transport with global ambient fill, increased exposure, arbitrary shadow brightening or scene-specific adjustments. Prefer general-purpose corrections that also work in previously unseen complex scenes.

### Surface Detail & PBR Qualification

Restore convincing relief on floors, walls and masonry, including depth in brick joints, carved stone and fine architectural details. Verify normal-map interpretation, tangent-space correctness, material roughness, directional response and microfacet behavior. Preserve high-frequency texture and normal-map detail. Excessive ambient occlusion, artificial contrast, arbitrary normal amplification and material-specific gains are unacceptable ways to simulate depth.

**Optional surface geometry enhancement.** Where existing geometry and normal mapping cannot reproduce the required relief, evaluate parallax occlusion mapping (POM), offline subdivision, displacement mapping and adaptive GPU tessellation. Use authored height or displacement data where available. Select techniques based on demonstrated visual benefit, runtime cost and compatibility with baked lighting, shadows, the depth prepass, selection and collision geometry.

Preserve architectural hard edges, prevent cracks and visible tessellation transitions, and meet all existing visual fidelity and performance requirements. The Owner authorizes adaptive GPU tessellation as an optional technique for qualifying surfaces. Do not enable it globally.

### Generalization and final qualification

Use matched Cycles renders as the technical visual reference. Evaluate complete frames, close-up material details and continuous camera movement in existing and previously unseen complex scenes. Prefer a coherent, general-purpose architecture over corrections specific to Sponza or Bistro. All existing performance gates, GPU memory safety requirements and outstanding reflection requirements remain binding.

### View-dependent Lighting Correctness and Temporal Stability

This criterion applies to Campaign C — Demand-driven Texture Residency, Static Lighting & Visibility Fidelity, Reflection Architecture, Surface Detail & PBR Qualification and final Phase 43 requalification.

Require physically coherent lighting, shadows, reflections and material response at arbitrary camera positions and viewing directions. With geometry, materials and lighting unchanged, keep diffuse illumination consistent in world space. Specular highlights, Fresnel response and reflection parallax must vary correctly with the view. Do not force those effects to remain constant. Preserve architectural volume and surface relief across viewing angles.

Prevent camera-induced light leakage, abnormal brightness changes, shadow swimming, flicker and discontinuities. Retain material detail and lighting quality in close-ups, at grazing angles, during rapid motion and across camera cuts. Texture residency, shadow cascades, visibility selection and resource transitions must introduce no visible regression.

Keep validation minimal and representative. Compare continuous camera paths and previously unseen viewpoints against matched Cycles using equivalent scene inputs, cameras and exposure. Give observed visual behavior priority over isolated numerical scores. Do not tune exclusively for registered review cameras or introduce camera-specific lighting corrections.

### Scene Rendering Generalization

Final Phase 43 qualification requires general-purpose rendering beyond Sponza and Bistro. Within supported formats, rendering features and hardware limits, developers must be able to import, configure, bake and render complex scenes through ordinary Editor workflows without changing engine code for each scene. Normal asset preparation, material configuration and lighting setup are permitted.

Use **UE4 Sun Temple** as the independent benchmark. Record initial results before implementing corrections. Assess representative visual quality, architectural depth, surface relief, lighting, shadows, reflections, free-camera navigation, resource usage and runtime performance. Matched Cycles provides the technical reference. Pixel identity is unnecessary. Keep San Miguel available for subsequent independent qualification if needed.

Use minimal representative checks. Correct demonstrated architectural deficiencies with general solutions. Avoid scene-specific and camera-specific patches, exhaustive scene testing and unnecessary qualification complexity. Prioritize natural visual quality, high runtime performance, stability and maintainable architecture. Preserve existing fidelity and GPU memory safety. Document remaining limitations for Owner review, explicitly flag serious visual or functional defects and obtain explicit Owner approval for any exception to an existing acceptance requirement.

## Historical decisions and gates

The Owner accepted the verified rollback to published Phase 42, `1bd1769e122e424b20945d0a409f4fad10b0f3ba`. Phase 43 is **REJECTED and UNPUBLISHED**. Its implementations, failed experiments and ordinary Editor evidence remain archived. The four stages below are proposals for separate future decisions. [Rollback receipt](../../../logs/pre_editor/phase-43/final-bounded-01/verified-rollback.json) · [Owner-workflow evidence](../PHASE_43_REJECTION.md)

## 1. Make scene opens reliable, then reduce loading time

For functional acceptance, open the actual `RenderingShowcase.geproject` in the ordinary Release Editor on the LG 4K. From Work Lamp, double-click **Sponza Day – Lighting Stress** in the Content Browser. Two opens failed allocating incoming 4× MSAA storage while outgoing 16× attachments and incoming textures overlapped. Board-wide use reached 7,903 of 8,192 MiB. Port the archived fix that reserves the incoming target before texture uploads while preserving the outgoing resolved image and sample settings for cancellation. One repaired open reached first presentation in 27.63 s. [Failed opens](../../../logs/pre_editor/phase-43/final-bounded-01/lg-external/opening.csv) · [Repaired open](../../../logs/pre_editor/phase-43/final-bounded-01/lg-repair/opening.csv)

Check a cold open, a warm revisit, a Sponza–Bistro round trip and one cancellation with a held reader. Require full-quality presentation on every open, bounded progress and exact recovery on cancellation. For latency, separately port reuse of identical preview and scene images. The archive reused 45 of 72. Require a shorter click-to-first-valid-frame time in matched cache states and check uploaded bytes. If heavy switches still exhaust memory, consider two independent repairs. Reader-safe shadow retirement recovered 128 MiB. Exclusively owned texture mips survived eviction and exact restoration. [Loading and cancellation results](../PHASE_43_REVIEW.md) · [Shadow lifetime evidence](../../../logs/pre_editor/phase-43/decision-01/architecture-continuation.md)

## 2. Synchronize presentation, then repair native resizing

Port the first-frame guard independently. Dismiss loading and release input only when the visible viewport has completed a draw for the incoming scene generation. The rejected Editor enabled input 219 ms early and showed Work Lamp beneath Sponza’s hierarchy. Verify the actual card open and cancellation visually. [Captured stale frame](../../../logs/pre_editor/phase-43/final-bounded-01/candidate/opening-2-input-enabled.png)

For resizing, reuse compatible storage and replace changed attachments within budget. Associate each presented image with its completed physical extent. Preserve the last valid target on refusal and report the allocation failure. On the LG HDR 4K over HDMI at 3840 × 2160 and 60 Hz, retain the saved VSync and frame cap. Run two maximize/restore cycles in Match Viewport across the observed 2154 × 1495 dock and 3820 × 1980 maximized target. Require the requested size in both layouts, no stale-image flash and a faster first correct draw than the matched baseline. The archived first-draw observations were 0.53–1.07 s. Fixed 1080p supplies the storage-reuse control. [Resize observations](../../../logs/pre_editor/phase-43/final-bounded-01/lg-repair/result.json)

## 3. Reduce opaque GPU time at fixed 1080p

One real Sponza frame spent 34.937 ms in opaque rendering out of 35.85 ms of timed GPU work, with 2.06 ms renderer CPU. Check whether this view takes the selected-geometry path in the existing depth-sliced Forward renderer. The archived depth-priming and indirect-draw repair saved about 2.5 ms on moving Sponza with selected geometry. If that path is inactive, use the existing profiler to isolate one opaque shading or overdraw change. Compare matched static and moving views, including selection edges. Keep the GPU shadow-command merger archived. It raised Bistro GPU P95 from 14.88 to 18.76 ms. [Ordinary profiler frame](../../../logs/pre_editor/phase-43/final-bounded-01/lg-repair/action-22-detail.png) · [Paired results](../PHASE_43_REVIEW.md)

Qualify all four frozen Sponza Day/Night and Bistro Interior/Exterior workloads on the Ryzen 9 5900HX and RTX 3070 Laptop 8 GiB at **1920 × 1080 physical, 4× MSAA, 16× AF, High shadows, 32 contributing lights and six independent shadow owners**. Preserve cameras, motion and dirty-shadow workloads. Require average ≥60 FPS, whole-frame P95 ≤16.67 ms, P99 ≤20 ms and strict non-regression. Use existing evidence and tools only. HUD samples cannot qualify the tails. Whole-frame qualification stays open pending the existing measurement-policy decision. [Measurement disposition](../../../logs/pre_editor/phase-43/calibration-03/measurement-disposition.md)

## 4. Improve realism after the P0 and performance gates pass

Use the editable Bistro Realism Showcase to port one bounded, box-projected local reflection probe with spatial blending and global fallback. Assess local diffuse irradiance separately. Compare the archived room reference and a moving view, verify disabled output, and exercise authoring, save/reopen and Undo. Consider GTAO, SSR or broader GI only for a remaining visible deficiency. Preserve the frozen stress scenes. [Matched room images, costs and authoring results](../PHASE_43_REVIEW.md)

Each change starts from the last accepted baseline, has one purpose and can be reverted alone. Reuse unaffected evidence. Revert a regression before proceeding. Reference/Motion/Cost, OD-11, Milestone D exit and final Owner inspection retain their original gates. [Governing contract](../active/roadmap/MILESTONE_C_01/phases/PHASE_43.md)

## Owner decision following the room irradiance pilot

The Owner accepted the three documented Café Frontage P99 exceptions and approved a baked adaptive irradiance field. GI-1 covers automatic placement and offline transport. GI-2 covers the runtime receiver, GI-3 covers partitioning and streaming, and GI-4 covers Editor baking and final qualification. Only GI-1 has start authorization. The full-scene reference gates apply at GI-2 and GI-4. Lightmaps remain conditional, façade-aligned reflections retain their own task, and Animation System + Animation Editor follows Phase 43 as the next major campaign. [Pilot closure](../PHASE_42_ROOM_IRRADIANCE_PILOT_CLOSURE.md) · [Stage decisions and visual gates](../SCALABLE_INDIRECT_LIGHTING_STAGES.md)

## Foundational Lighting Fidelity Correction

Following GI-1 approval and rejection of both GI-2 candidates, the Owner accepted the lighting-term audit and deferred the hybrid pilot. The Owner started a bounded correction for environment specular visibility in Sponza and Bistro and demonstrated direct-light defects in Warehouse. Its review uses actual vendor, matched Cycles, published GEngine and candidate frames, with the standard Release x64 Showcase, existing quality and memory budgets, and separate reporting of 60 FPS gates and any proposed 30 FPS exception. Owner visual acceptance is pending. [Audit](../GI_VISUAL_FIDELITY_GAP_OWNER_REVIEW.md) · [Correction and comparisons](../FOUNDATIONAL_LIGHTING_FIDELITY_OWNER_REVIEW.md)

For the four editable Lighting Fidelity scenes, the Owner prefers 60 FPS and accepts stable 30 FPS as a high-fidelity alternative. The recorded absolute and relative results, including all 17 daylight relative misses, stand as measured. The frozen stress workloads retain their original thresholds. The bounded follow-up binds reflection depth to the static occluders and local capture origin, exercises transport and a moving receiver, and rechecks the canopy’s zero-diffuse floor. The next decision is the Owner’s visual review. The hybrid pilot remains deferred. [Final visual review](../FOUNDATIONAL_LIGHTING_FIDELITY_OWNER_REVIEW.md#final-owner-visual-review)

## Hybrid-1 · Static Directional Lightmap Pilot

The Owner subsequently started automatic static directional lightmaps for the Bistro canopy and adjoining frontage. GI-1 supplies offline transport, and the reviewed lighting path supplies reflection visibility. The two optional Showcase scenes are at Owner visual review. The pilot targets 60 FPS, with stable 30 FPS available for a substantial visual gain accepted by the Owner. [Release Editor comparisons and measured costs](../HYBRID_1_STATIC_DIRECTIONAL_LIGHTMAP_OWNER_REVIEW.md)

## Surface Detail Fidelity Pilot

The Owner accepted Hybrid-1 as a bounded prototype and started only the Bistro pavement pilot. The official NVIDIA ORCA cobblestones govern its appearance review. The pilot audits source import and material inputs, checks relief where justified, and returns full frames, sunlit and shaded details, motion and measured cost for Owner visual review. The accepted Hybrid-1 coverage, seam, visual and performance limits remain on record. [Hybrid-1 decision and candidate pin](../HYBRID_1_STATIC_DIRECTIONAL_LIGHTMAP_CLOSURE.md) · [Surface Detail review](../SURFACE_DETAIL_FIDELITY_PILOT_OWNER_REVIEW.md)

## Integrated Appearance Pilot

The Owner accepted the reference appearance reconstruction study and authorized a bounded Bistro pilot. The initial guide is lower-fill Cycles under AgX at +0.5 EV. Review both registered Bistro cameras under one configuration, using the corrected wet-stone normals and continuous lightmap, compatible fallback diffuse, and one visibility-aware local reflection capture. Keep PBR Neutral selectable and use Sponza’s own authored lighting for the independent check. The study’s whole-scene criteria are review warnings. Prefer 60 FPS. A stable 30 FPS tradeoff requires substantial visual gains accepted by the Owner. Hybrid-1 retains its bounded prototype acceptance. Final visual acceptance is pending. [Reconstruction study](../REFERENCE_APPEARANCE_RECONSTRUCTION_OWNER_REVIEW.md) · [Pilot frames and measurements](../INTEGRATED_APPEARANCE_PILOT_OWNER_REVIEW.md)

## Hybrid-2 · Static Lighting Generalization

The Owner reviewed the Intel and NVIDIA comparisons, identified substantial whole-scene and local differences, and retained Integrated Appearance as a recoverable intermediate. The Owner started Hybrid-2 for automatic static receiver coverage, physically plausible bounce and chart continuity on representative Sponza architecture. Industrial Warehouse is the held-out test. Both Bistro views are whole-scene controls. Prefer 60 FPS at 1080p and 4× MSAA. A stable 30 FPS tradeoff requires substantial visual gains accepted by the Owner. The next decision is Owner visual review. [Hybrid-2 comparisons and review](../HYBRID_2_STATIC_LIGHTING_GENERALIZATION_OWNER_REVIEW.md) · [Intermediate baseline](../hybrid_2/baseline.json)

## Scalable lighting architecture and scene-wide fidelity

The Owner removed the fixed 32 MiB ceiling for this static lighting work. Use a configurable allowance tied to device capacity, current pressure and safe headroom. Evaluate 32, 64, 128 and 256 MiB where applicable. Require measured benefit and sufficient memory for larger configurations. Count all live lighting payloads together, including uploads, replacements and retiring generations. Report ordinary scene, host and loading costs separately. Keep legacy readers and all historical budgets and results in their original context.

Use [Performance Recovery](../BISTRO_INTEGRATED_PERFORMANCE_OWNER_REVIEW.md) as the comparison baseline. Preserve its private inputs and both [Index and Local checkpoints](../SCALABLE_STATIC_LIGHTING_FOUNDATION_OWNER_REVIEW.md). Qualify Index independently. Prioritize camera-independent coarse surface coverage, valid exterior and finite lighting, then spatial refinement. Keep 2,048 rays per site unless measured evidence supports a change. Compare native frames to matched Cycles and inspect motion. Preserve Bistro, Depth Prepass, shader specialization, view-uniform reuse and existing material improvements.

The Owner requires a reusable lighting build from normal imported scenes. Prefer one maintainable, scene-independent representation and simplify superseded paths where the measurements support it. Assess transfer to unseen content and disclose authoring limits. Keep UE4 Sun Temple and San Miguel untouched for independent future evaluation. No additional large scene may be imported or baked in this campaign.

The campaign also requires continuous disk monitoring. Start further verified cleanup below 40 GiB and suspend large operations below 20 GiB. Preserve unique inputs, checkpoints, review evidence and uncommitted work.

At physical 1920 x 1080, 4x MSAA, 16x AF and High shadows, prefer at least 60 FPS, P95 at most 16.67 ms and P99 at most 20 ms. Relative to Recovery, allow at most 5% FPS loss and P95 and P99 increases of at most the greater of 5% or 0.2 and 0.5 ms respectively. Historical failures and exceptions, frozen workloads, presentation qualification and all earlier gates stand. Stop at [Owner visual and architecture review](../SCALABLE_LIGHTING_ARCHITECTURE_OWNER_REVIEW.md). No promotion, publication, Hybrid-3 or next campaign is authorized.

## Editor interaction regression

**Scoped Owner PASS · 14 December 2026.** The Owner completed manual review and accepted the [Editor interaction regression candidate](../EDITOR_INTERACTION_REGRESSION_OWNER_REVIEW.md#owner-decision) for private Release x64 `608bab41a0c7…`. This closes the regression campaign. Preserve the [accepted build and its dependencies](../editor_interaction/review.json), including the selection workspace, 64 MiB Sponza configuration and all earlier recovery checkpoints. Phase 43 remains **rejected and unpublished**. This decision authorizes no publication or new campaign.

The Owner accepts the current broad invalidation of baked lighting after incompatible static-object edits as a **temporary limitation**. The Editor must continue to warn when lighting is stale, use scene lighting while the bake is invalid and check the actual bake inputs before restoring it.

The [strict performance misses and selection costs](../EDITOR_INTERACTION_REGRESSION_OWNER_REVIEW.md#selection-resources-and-preserved-limits), [missing upper Entry reflection](../RENDERING_STABILITY_AND_VISIBILITY_OWNER_REVIEW.md#entry-goes-to-reflection-qualification) and [residual light leaks](../RENDERING_STABILITY_AND_VISIBILITY_OWNER_REVIEW.md#what-the-five-screenshots-show) remain open. Large-scene collision integration still requires authored static mesh collisions on floors, walls, stairs and architectural geometry, dynamic body response and Character Controller movement in the Editor. Respect authored collision intent. The [isolated Jolt results](../EDITOR_INTERACTION_REGRESSION_OWNER_REVIEW.md#triangle-meshes-and-character-movement) leave that integration unqualified.

## Lighting Production Integration

The following requirements are mandatory for future integration. Implementation requires separate authorization.

1. Invalidate lighting regionally where technically appropriate. Retain unaffected lighting only where it remains valid.
2. Support incremental lighting baking for affected regions and their lighting dependencies.
3. Provide stable, visually reasonable previews while editing. Keep stale-lighting warnings visible and never present incompatible baked data as valid.
4. Integrate **Build Lighting** into the Editor with visible progress and cancellation. A cancelled build must leave validity reporting accurate.
5. After Undo, restore valid baked lighting when the restored scene and all relevant inputs match the bake. Otherwise retain the stale warning and fallback.
