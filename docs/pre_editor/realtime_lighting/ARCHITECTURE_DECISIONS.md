# Architecture decisions

## Scope fixed by the Owner

Keep the OpenGL 4.6 production backend, accepted six-pass lighting, 4× MSAA reference, existing settings and independent Owner decision available. Algorithms may change in experiments. Only anti-aliasing reconstruction may use validated history. The existing checkpoint remains performance-incomplete. No numbered PRE_EDITOR operation is part of this campaign.

The [cross-stage quality requirements](ARCHITECTURE_PLAN.md#cross-stage-quality-requirements) govern Stages 3A–3D and 4A–4C. The integrated Stage 3A checkpoint has [Owner acceptance](../active/STAGE_3A_INTEGRATED_OWNER_ACCEPTANCE_01.json) for continued development. Later stages require separate authorization.

## Owner revision for Stage 2A and successors

The Owner’s revised [objectives](OBJECTIVES.md) supersede the fidelity constraints and sequencing in the historical Stage 1 recommendations below. Each complete stationary and navigation workload must independently sustain at least 30 FPS at native 1080p. Maximize visual quality inside that constraint. Use quality-preserving changes first, then measured and documented real-time Night compromises if needed. Keep full geometry and texture detail, 16× AF, other quality settings, OpenGL 4.6, the residency gains, both safety reserves and all accepted legacy scene behavior. Preserve the original implementation and all evidence. Final visual acceptance belongs to the Owner separately.

- **2A** covers visibility, material evaluation and matched native AA on one architecture. The 9 ms envelope is a design target. Retain the 4× option and default. Alternative coverage and reconstruction must disclose edge, detail and motion costs. No stale light, reduced resolution or generated frames. Validate any temporal history for AA alone. DLAA, DLSS and hardware paths stay at feasibility level.
- **2B** may approximate finite-area integration using LTC, hierarchical evaluation, directional radiance and controlled adaptive sampling. Measure spatial validity, colored visibility, contact transitions, material response, stability, combined cost and preparation against the existing six-pass field. Avoid conspicuous errors and severe leaks. No new bake.
- **2C** may reduce nighttime precision and sampling complexity. Compare probes, parallax-corrected cubemaps, screen-space reflections, prefiltered directional radiance, justified planar reflections, selective software or hardware rays and completely ray-free hybrids where the present traversal is too expensive. Neither geometric ray tracing nor the 56-direction glossy procedure is compulsory. Choose by measured performance, spatial validity, material response and acceptable visual quality, including disocclusions and highlight stability. Keep the original control.

## Accepted Stage 2C baseline

The [Owner accepted the unified FramePacing build](../active/STAGE_2C_UNIFIED_SHOWCASE_OWNER_ACCEPTANCE_01.json) for continued development only. The [Release identity](STAGE_2C_UNIFIED_SHOWCASE_RELEASE_01.json) records the reviewed configuration. Preserve Stage 2A compact visibility, Stage 2B efficient lighting, the Stage 2C hybrid, unified Showcase, frame pacing, limiter behavior and preference persistence.

- **Lighting and reflections.** The [stability remediation](STAGE_2C_STABILITY_REMEDIATION.md#focused-changes) selects up to **four current-frame planar views** with confidence fading, continuous normalized probe weights and local probe fallback for missing hits. Preserve the blend between cached and precise finite lighting. Keep the 32 local probes on the accepted Night path.
- **Memory pressure.** The [adaptive 96/64-column policy](SHOWCASE_FRAME_PACING_AND_MOTION.md#costs-and-corrections) normally processes 96 columns and uses 64 under pressure. Only scratch space changes. Preserve native targets, material sampling, lighting capacity, reflections, the 1,024 MiB reserve and both admission margins. The historical two-view limit and fixed stripe are superseded.

## Stage 3A selection

Reuse the existing 4× sample-owner pass and Stage 2A geometry path for compatible cutouts. The [matched experiment](STAGE_3A_REPORT.md) found the dominant cost in ordinary forward foliage outside the baked side receiver. Optimizing just the latter saved little frame time. The [visibility buffer approach of Burns and Hunt](https://jcgt.org/published/0002/02/04/paper.pdf) motivates keeping triangle identity separate from expensive evaluation. The implementation reuses the existing R32UI image and resident object table. It introduces no second visibility buffer, G-buffer, light cache, temporal dependency or extra admission.

1. Keep the same draw order, instance and culling rules. Preserve the original minimum of eight eligible baked groups, high-fidelity field, shadow profile, supported layout, memory and sample checks. An ordinary draw can join only after admission. Keep the previous paths for unsupported mappings, instances, missing replay profiles or addresses, other sample counts and pressure fallback. A coverage shader link failure is a submission error.
2. Give each compatible ordinary UV mask a disjoint primitive range above the baked side ranges. Keep zero for background and the low receive-shadow bit in the resident address. The checked 31-bit range covers singleton and indirect draws. Record ordered LESS, depth and selection writes on the original 4× attachment. An ordinary mask uses the existing pixel UV. A baked side mask evaluates the four separate filtered sample UVs and intersects the resulting mask with raster coverage. Never force early writes on an alpha-discarding prepass.
3. Replay with read-only EQUAL depth and early tests. The ordinary receiver keeps its pixel-frequency PBR lighting and writes only samples matching the exact primitive owner. The side receiver retains its sample-frequency shader. Preserve the original alpha test before lighting even on replay. Removing that test changed tree highlights in five views. Restoring it matched the control at all twelve Day poses in the paired experiment. Depth equality alone cannot settle coincident primitives.

Depth offset and a stencil experiment left substantially more expensive fragment work. Reordering could change coplanar winners and locality, and the problematic views contained just three large tree draws behind the smaller masks. Existing bounds and opaque depth culling remain. Whole-object rejection cannot discard a partially visible tree, and historical occlusion would introduce disocclusion risk. A second material reconstruction implementation would have to match forward derivatives, texture filtering, shadows and probe selection. Retain the original material evaluators.

**Generalization limitation.** The [accepted Stage 3A implementation](CURRENT_STAGE.md) retains the baked visibility admission requirement. Ordinary UV masks can join an admitted run but cannot trigger one. The existing baked-lighting compact visibility path needs compatible High Fidelity resources and a minimum of eight eligible baked groups. Unbaked scenes and scenes below that threshold can miss the optimization even when they have costly cutouts. The threshold and dependency describe this implementation. Their wider applicability remains open.

## Ordinary Editor and finite sunlight

The normal source-built Editor reads a [project-local profile](SHOWCASE_PROFILE.md) and checks the project identity, renderer capabilities, lighting data and available resources. The launcher supplies the project path. A missing profile retains ordinary project behavior. The engine owns scene switching, retirement and saved display preferences.

The [Contact Hardening investigation](CONTACT_HARDENING_PERFORMANCE_REMEDIATION.md) showed that excluding the lightweight point-source program also excluded masked replay. A separate linked sparse receiver retains the finite disk for one unrestricted directional light. Draw submission and ownership use the same selection. Preserve complete receivers for incompatible draws and the existing eight-group, depth, sample and memory checks. Night keeps compact winner evaluation, VDC3 and hybrid reflections with no dynamic map owner.

## Stage 3B lighting decisions

The [Stage 3B measurements](STAGE_3B_REPORT.md) support the following decisions for the integrated checkpoint.

1. Keep selection and document activation distinct. The checked open transaction owns publication, unsaved changes and recovery. Preserve the reason for cancellation or failure across a clean rollback. Only show an incoming preview under an incoming scene label. The [switching record](SCENE_SWITCHING_REMEDIATION.md) includes the direct browser path and both four-open sequences.
2. Pack only validated, eligible VDC3 upload data when the project requests compact rendering. Copy duplicate site lists by exact byte equality and encode only whole records pointing into completed literal spans. Keep site numbering, tint, moments, contact data and emission order. Charge the actual allocation during admission, reuse and rollback. The original assets and ordinary unpacked reader remain available.
3. Keep eight incident sectors and the existing cache capacity. Give stripes independent primary slots and a bounded shared collision pool. Test the full site key within the current resource generation. Read adjacent sectors together in the original order. Preserve current-frame normals, material, position, view, Fresnel, contact blend and sample-specific finite integration. No history, quality concession or reflection redesign was needed.
4. Keep a matching generation across a completely empty frustum only while the original replay inputs and headroom remain valid. Skip empty work. The next visible frame starts with fresh ownership. A changed scene, material, layout, size, sample count, generation or lost headroom can still release storage behind its fence.
5. The measured heavy view needs 23.49 ms of lighting. Even subtracting every refill leaves 16.48 ms. The 8.5 ms design target therefore needs improvements across classification, reconstruction and precise evaluation as well as cache reuse. The separate 30 FPS workload goals were reached, with individual slow frames still visible.

## Stage 3B shadow filter ownership

The scene owns the world filter. Opening and live views pass it alongside map resolution and budget, even in worlds without indirect lighting or local probes. The light component resolves the effective mode for both Properties and frame submission. The renderer uses that mode for owner data and receiver selection. Filter changes keep depth, projection, bias, emitter dimensions and lightmap dependencies independent.

1. An explicit light override wins, including a forced Profile.
2. Otherwise PCF, Contact Hardening and Hard in World Settings take precedence over stored light filters.
3. Per Light uses each existing authored filter, with Profile as the component default.

Only the first case writes the optional `light.shadow.filterOverride`. Returning to Use World clears it and leaves the legacy `filter` intact. This preserves the previous Per Light results and avoids migrating existing scenes. See the [root cause and verification](GLOBAL_SHADOW_FILTER_REMEDIATION_REPORT.md).

## Stage 3C generalization

Evaluate these separations using existing interfaces and measured costs. No replacement architecture has been selected.

| Responsibility | Question to resolve before generalizing |
| --- | --- |
| Geometry visibility and primitive ownership | Can ordinary geometry supply stable per-sample identity without a baked field? Preserve depth order, ties, facing, selection, stencil and address bounds. |
| Masked coverage and material evaluation | Can compatible coverage use the original mapping, alpha, gradients, sample frequency and filtering while deferring full shading? Keep the correct direct path for unsupported cases. |
| Lighting providers | Can real-time, baked and hybrid lighting consume the same valid surface information while retaining their own data, validity checks and lighting semantics? |
| Reflection providers | Where do the accepted probes and current-frame planar views transfer? Check coverage, parallax, energy, missing hits and transitions before extending a provider. Avoid an unnecessary hybrid redesign. |
| GPU admission and lifetime | Which allocations can be reused safely? Check hardware capabilities, compatibility, peak residency including replacements, pressure margins and last use on CPU and GPU before retirement. |

Choose by capabilities and measured frame cost across small, large, unbaked and newly imported scenes. Treat routes as comparison inputs only. Neither a scene name nor a manually prepared research asset may select an optimization. Keep all necessary hardware, correctness, compatibility and memory checks. Evaluate the eight-group threshold against actual overhead before changing it. Include opaque shading, masked overdraw, shadow work, pacing, residency and supported quality settings in the comparison.

## Stage 3D surface decisions

Preserve physical energy accounting from texture decoding and BRDF evaluation through direct, indirect and reflected lighting. Require [architectural scene evidence](ARCHITECTURE_PLAN.md#stage-3d-material-correctness-and-surface-fidelity) for surface scale, pavement depth, normal and bump response, filtering and specular stability in motion. Adaptive parallax occlusion mapping and selective displacement are conditional on reliable source heights, visible improvement and justified measured cost. Neither technique is preselected.

## Production integration and qualification

- **4A · Lighting Production Integration.** Audit and reuse the current generation tools first. Restore the [original Editor requirements](../proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md#lighting-production-integration) for regional invalidation, incremental generation, stable previews, cancellable Build Lighting and validated restoration after Undo. Track project-local lighting and probes against scene inputs. A cancelled or obsolete result cannot replace valid data. Demonstrate [the planned workflow](ARCHITECTURE_PLAN.md#stage-4a-lighting-production-integration) on a previously unoptimized compatible scene without per-scene engineering.
- **4B · Final Renderer Integration.** Ordinary Release Editor settings and supported capabilities must suffice for rendering and lighting generation. Remove unnecessary research launch dependencies. Preserve existing projects, settings, Showcase behavior and safe fallback paths. Check switching, resource retirement, project-local assets and configuration persistence.
- **4C · Final Qualification and Owner Review.** Qualify the unified Showcase and at least one previously unoptimized compatible scene through the [complete Editor workflow](ARCHITECTURE_PLAN.md#stage-4c-final-qualification-and-owner-review). Record performance, frame-time stability, resource safety and visual findings together. Final Owner acceptance remains a separate decision.

<a id="stage-2c-selection"></a>

## Historical Stage 2C prototype

**Superseded decisions.** The original [prototype report](STAGE_2C_REPORT.md) and [verification guide](stage2c/README.md) record an opt-in experiment with up to **two** planar views and a **fixed 96-column** stripe. Those limits and the original pending-review status are historical. The [accepted baseline](#accepted-stage-2c-baseline) controls continued development. Private experiment switches describe reproduction of that work and confer no production requirement.

Probes alone lost reflected lamp shapes and façade detail. Projection of recorded first hits put fewer than 18% of glazing, metal and scooter mirror hits on screen. The [hybrid comparison](STAGE_2C_COMPARE.html) showed clearer windows, smoother chrome, changed brightness under the scooter and some displaced reflected edges.

The prototype used 786,432 incident slots and saved 49.18 MiB net over 2B. The instrumented run measured 1.28 / 1.38 ms recurring reflection GPU time, or 4.14 / 4.07 ms including all incremental material and lighting cost. Warm generation took 19.56–24.84 ms once. The driven Editor averaged 34.98 / 34.63 FPS. These prototype measurements do not qualify the accepted FramePacing candidate or resolve café, descent, street pacing and lighting cost.

## Stage 2B selection

Retain [bounded incident lighting](STAGE_2B_REPORT.md) behind `GENGINE_COMPACT_LIGHTING=1` on the opt-in 4× visibility path. Keep the existing six-pass implementation and assets immutable. The camera-independent cache is scoped to an admitted generation. It contains eight RGB directional records per requested field site. The current surface, visibility weights, direct specular, indirect bounce and original secondary radiance remain distinct. Recover difficult finite sources per sample. Keep the original compact evaluator available on opt-out or incompatible resources.

The dominant-light cut missed grazing peaks. Parallel evaluation of all visible apertures still cost 53.31 / 52.11 ms. Smaller cache records reached 12.64 / 13.37 ms but darkened materials and changed over 8,600 pixels per view by more than 32 codes on average. The [selected version](STAGE_2B_COMPARE.html) costs **18.33 / 18.27 ms** with about 248 such pixels relative to compact 4×. The trade preserves more nighttime detail while leaving a material gap to 8.5 ms. The guards are empirical. They do not establish the historical proposal's formal error bound.

Keep the 4× reference and original reflection evaluator. The same build reproduced compact 4× with lighting disabled. No AA default was selected. The [verification guide](stage2b/README.md) records Sponza variation, legacy timings, cache pressure, startup, memory and capture ordering. Complete Editor times remain above the mandatory budget. No automatic follow-on work.

## Stage 2A selection

Keep the [compact visibility path](STAGE_2A_REPORT.md) opt-in. A single pass over each coverage group writes per-sample triangle and facing. Reconstruct in bounded 8×8 groups, share only coherent, non-emitting opaque interiors at roughness ≥0.48 and keep per-sample positions and transport. Bindless access aliases resident meshes and textures. One 128-column scratch allocation replaces the old replay allocation. Retire it behind its last-use fence. Require the existing static mapping contract and GPU capabilities. Keep ordinary rendering available when ineligible.

At 4× the measured combined cost is 5.73 / 5.76 ms stationary / moving. Keep the refined 4× candidate for comparison. Mixed coverage, cutouts, emission and glossy response justify the extra work. Lower coverage and spatial AA reduced frame time but degraded detail or motion, and no measured option reached the complete frame target. Keep lower-rate AA experimental. Reconsider after measuring current-frame transport independently of coverage. No final visual acceptance is implied.

## Stage 1 disposition

**Blocker established.** The [measured schedule](ARCHITECTURE_FEASIBILITY_REPORT.md#1-whole-frame-budget) exceeds 33.33 ms without either transport dispatch. The [proposed design](ARCHITECTURE_PLAN.md#stage-2-proposal) is conditional on the checks below. Nothing was promoted into the engine.

| Decision | Evidence and reason to reconsider |
| --- | --- |
| Keep full coverage and replace material replay first | The present 4× setup preserves coverage but the two workloads spend 38.02 and 32.95 ms in visibility plus material work alone. Admit compact visibility only when sample ownership, derivatives, cutouts and full material response survive. |
| Separate per-site light data from per-view response | The six-view coefficient trial restored per-lane weights yet retained 142-code outliers without material gating. A light hierarchy must bound the sum of unresolved RGB and lobe errors. A group can replace its descendants only within that bound. |
| Use exact current geometry for sharp reflections | Keep the matching first hit, energy split, material roughness, aperture, self-rejection, opacity and off-screen behavior. Screen space can suggest a bound. Rough lobes may use a directional representation only with a verified spatial and angular support region. |
| Keep the GL traversal and local ordering as controls | Sorting the same rays by coarse direction cost more. One glossy direction missed chrome detail. A wide tree must repay decoding and stack pressure. Hardware triangles were fastest but have unresolved identity differences and memory costs. |
| Preserve 4× as reference and default | SMAA S2x ranked best among alternatives against matched Cycles RGB, while native 2× was closest to the frozen image. Neither preserves all detail and motion. Temporal AA must reject invalid history and demonstrate stability on moving cameras. |
| Fund new buffers by replacement | Reuse short-lived tile and queue stores only after the last reader. Reject a parallel full material buffer, unbudgeted full-field coefficients, reduced texture quality or a second unmanaged accelerator allocation. |

## Prior evidence that still constrains the design

- [Rendering foundations](../RENDERING_FOUNDATIONS_ARCHITECTURE_AUDIT.md), [lighting evaluation](../LIGHTING_ARCHITECTURE_EVALUATION_OWNER_REVIEW.md), [scalable lighting](../SCALABLE_LIGHTING_ARCHITECTURE_OWNER_REVIEW.md), [representation and transport](../LIGHTING_REPRESENTATION_TRANSPORT_OWNER_REVIEW.md), [static visibility](../STATIC_LIGHTING_VISIBILITY_OWNER_REVIEW.md) and [reflection and material fidelity](../REFLECTION_AND_MATERIAL_FIDELITY_OWNER_REVIEW.md) supply the existing contracts for view state, energy, static fields, geometry and materials. Preserve independent scene capabilities.
- [Night research](../bistro_night/RESEARCH.md) and [cost trials](../bistro_night/PERFORMANCE.md) already reject missing indirect energy, global roughness changes, simplified apertures, translated raster coordinates, premature interpolation changes and a single-layout shader. A translated viewport changed 12,762 pilot pixels by up to 249 codes. Moving interpolation behind the ownership branch changed 68 pixels by up to 176. Splitting the same source loop into a second boundary phase took 472.48 ms. None was repeated.
- [Renderer performance](../RENDERER_PERFORMANCE_SCALABILITY_OWNER_REVIEW.md), its [ordinary integration](../RENDERER_PERFORMANCE_SCALABILITY_RELEASE_INTEGRATION.md), [GPU residency](../GPU_RESOURCE_RESIDENCY_ARCHITECTURE_OWNER_REVIEW.md) and the [texture residency closure](../DEMAND_DRIVEN_TEXTURE_RESIDENCY_CLOSURE.md) motivate complete Editor clocks, unchanged legacy paths and explicit lifetime accounting. The earlier demand experiment saved 21.33 MiB in stationary Bistro and nothing in sampled Sponza. Do not fund this plan with those hypothetical savings.

## Reference use

The [report](ARCHITECTURE_FEASIBILITY_REPORT.md) links papers, specifications, manuals and implementation sources at their decisions. [PBRT 4e on BVHs](https://www.pbr-book.org/4ed/Primitives_and_Intersection_Acceleration/Bounding_Volume_Hierarchies) supports separating build quality, linear layout, traversal and intersection. The [Ray Tracing Gems I](https://www.realtimerendering.com/raytracinggems/rtg/index.html) and [II](https://www.realtimerendering.com/raytracinggems/rtg2/index.html) collections informed the boundary tests and cost split.

For book context, the public [Real-Time Rendering 4e chapter map](https://www.realtimerendering.com/Real-Time_Rendering_4th-TOC_Preface_Intro_Bib_Index.pdf#page=11) connects Chapters 18–20 on pipeline optimization, acceleration and efficient shading. The [Game Engine Architecture companion](https://www.gameenginebook.com/) and the [2021](https://github.com/PacktPublishing/3D-Graphics-Rendering-Cookbook) and [2025](https://github.com/PacktPublishing/3D-Graphics-Rendering-Cookbook-Second-Edition) cookbook code repositories provide engine and API organization context. These are public previews, chapter material and examples. No claim of full-text access to commercial books or measured GEngine performance from their examples is made.
