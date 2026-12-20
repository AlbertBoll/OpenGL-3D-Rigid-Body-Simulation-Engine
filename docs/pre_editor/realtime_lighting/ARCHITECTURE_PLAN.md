# Campaign plan

| Stage | Scope | Exit |
| --- | --- | --- |
| 0 | Inventory, reclaim proven disposable storage, verify recovery | [Complete](DISK_CLEANUP_REPORT.md) with 54.348 GiB free |
| 1 | Reuse measured costs, research alternatives and bound representative experiments | [Closed on a major architectural blocker](ARCHITECTURE_FEASIBILITY_REPORT.md) |
| 2A | Compact visibility, materials and matched native AA | [Delivered for internal opt-in](STAGE_2A_REPORT.md) |
| 2B | Direct and indirect lighting, including preparation | [Local opt-in delivered](STAGE_2B_REPORT.md) with the 8.5 ms budget still open |
| 2C | Hybrid reflections, stability and unified Showcase frame pacing | [Owner accepted for continued development](../active/STAGE_2C_UNIFIED_SHOWCASE_OWNER_ACCEPTANCE_01.json). Night café and pacing remain open. |
| 3A | Masked Geometry and Overdraw Optimization | [Owner acceptance](../active/STAGE_3A_INTEGRATED_OWNER_ACCEPTANCE_01.json) for continued development, including the ordinary Editor and Contact Hardening. |
| 3B | Scene switching, lighting cache and frame time | [Owner-accepted Stage 3B](STAGE_3B_REPORT.md) met the separate 30 FPS workload goals. The 8.5 ms lighting design target remains open. |
| 3C | Renderer Performance, Scalability and Generalization | Evaluate reusable, capability-based rendering across scene sizes and lighting providers. |
| 3D | PBR Material Correctness and Surface Fidelity | Verify energy, material response and architectural detail in motion. |
| 4A | Lighting Production Integration | Demonstrate an Editor lighting workflow on a previously unoptimized compatible scene. |
| 4B | Final Renderer Integration | Deliver the selected architecture and lighting workflow in the ordinary Release Editor. |
| 4C | Final Qualification and Owner Review | Qualify the unified Showcase and a fresh scene end to end. Final Owner acceptance remains separate. |

The [integrated Stage 3B checkpoint](CURRENT_STAGE.md) builds on the [Stage 3A checkpoint](STAGE_3A_PUBLICATION_REPORT.md). Stages 3C–3D and 4A–4C remain unstarted and each requires separate authorization. The [objectives](OBJECTIVES.md) and [architecture decisions](ARCHITECTURE_DECISIONS.md) govern the work.

<a id="mandatory-lighting-and-view-consistency-in-3a-3b-3c-3d-and-4"></a>

## Cross-stage quality requirements

These requirements apply throughout **3A–3D and 4A–4C**. Preserve lighting correctness, cross-view consistency, temporal stability, physically correct view-dependent responses, surface fidelity, performance and frame-time stability, scene independence and GPU memory safety.

- **Static lighting.** With fixed geometry, materials and lights, camera rotation and translation must preserve direct diffuse illumination, indirect and baked lighting and static shadow appearance. Separate unjustified changes from legitimate BRDF, Fresnel, specular, reflection and parallax changes.
- **Visible defects.** Investigate discontinuities at shadow cascades, cache classification and reconstruction boundaries, bake seams, probe and planar transitions, material LOD, normal and texture filtering and surface-depth transitions. Prevent popping, leakage, bright lines or patches, disappearing reflections, flicker and unstable high-frequency detail. Preserve continuity under memory pressure. Never hide defects with excessive blur, stale lighting, inappropriate history, disabled effects or lower quality.
- **Focused checks.** In Sponza, Bistro Day, Bistro Night, Sun Temple and Warehouse, use fixed exposure per scene, matched visible world-space samples, continuous camera rotation, free navigation and camera returns. Check depth, footprint and occlusion before attributing changes to lighting. Compare representative expensive views and frame-time tails alongside averages and GPU residency. Follow actual defects with focused checks. Retain adverse observations. An unexplained new failure blocks selection.
- **Compatibility.** Select paths by supported resources and capabilities. Preserve each scene's authored settings, accepted lighting and reflection fixes, native 1920 × 1080, ordinary 4× MSAA default and existing AA options, 16× AF, Full detail, High shadows, the 1,024 MiB GPU reserve and both admission margins. Keep at least 20 GiB free on C:. The [accepted hybrid](ARCHITECTURE_DECISIONS.md#accepted-stage-2c-baseline) supports up to four current-frame planar views and adaptive 96/64-column processing.

## Stage 3A review

The [original local Release](STAGE_3A_RELEASE_01.json) reduced Day P95 to 15.84 ms in live motion and 17.50 ms on the matched replay. The 16.67 ms goal remains aspirational. The optimization extends the existing baked path to ordinary masked draws **only after that path is admitted**. Its applicability remains a Stage 3C question. The [integrated receiver](CONTACT_HARDENING_PERFORMANCE_REMEDIATION.md) also admits eligible finite sunlight while preserving full filtering.

## Stage 3B lighting and frame time

The [scene switching gate](SCENE_SWITCHING_REMEDIATION.md) preceded all Night lighting measurement. The [selected implementation](STAGE_3B_REPORT.md) retains eight incident sectors, full finite-light refinement, lossless upload packing and the existing reflection provider. On matched stationary views it reached 31.12–46.39 FPS. The heaviest view still needs 23.49 ms of lighting. Timings and remaining alternatives are recorded against the original goals below.

The [checkpoint manifest](../../../pre-editor-checkpoints/stage-3a-integrated-checkpoint.json) identifies the entry baseline. Night’s [matched four-filter measurements](CONTACT_HARDENING_PERFORMANCE_REMEDIATION.md#bistro-night) show no dynamic shadow-map owner. The combined compact evaluation cost includes materials and reflections. Measure the lighting share separately before attributing it to the cache.

Optimize lighting classification, reuse of valid camera-independent cache entries, refills, cached shading and precise finite-light evaluation. Preserve continuous transitions between cached and precise evaluation, contact response and the accepted probe and planar behavior. Include preparation, reconstruction and synchronization in the **8.5 ms lighting design target**.

Address [Bistro Night's remaining misses](SHOWCASE_FRAME_PACING_AND_MOTION.md#costs-and-corrections) at the stationary café and during street, descent and free-camera navigation. Measure complete Editor frames separately for stationary and navigation workloads. **Each must sustain at least 30 FPS.** Report P95, P99, worst frames and intervals over 33.33 ms so a combined average cannot conceal slow views.

## Stage 3C renderer performance and generalization

Stage 3A requires compatible High Fidelity lighting resources and **at least eight eligible baked groups** to admit the existing compact visibility and masked ownership path. An ordinary unbaked scene or a small scene below that threshold cannot independently enable the optimization. Evaluate separating geometry visibility and primitive ownership from material evaluation and masked coverage, real-time, baked and hybrid lighting providers, reflection providers and GPU admission and lifetime management. The [design questions](ARCHITECTURE_DECISIONS.md#stage-3c-generalization) preserve the safety checks at each boundary.

Measure net gains on ordinary unbaked scenes, small and large scenes and newly imported projects. Address opaque shading, masked overdraw, shadows, frame pacing, GPU residency and supported quality options. Evaluate where the accepted hybrid reflections transfer without unnecessary redesign. Keep the ordinary renderer available for incompatible or unprofitable cases. Scene names, hand-authored research data and predetermined camera routes must never be runtime prerequisites.

<a id="material-audit-before-3a-and-work-reserved-for-3d"></a>

## Stage 3D material correctness and surface fidelity

### Findings from the pre-3A audit

The forward surface path in `SceneRenderResources.cpp` wraps the PBR shader with the alpha test. `SubmissionGpuLayout.h` supplies opacity, base alpha, tiling, channel masks and UV or triplanar mapping. A masked side receiver samples albedo at the actual MSAA position. Ordinary Day UV receivers use implicit gradients. Emissive mesh lighting instead scales explicit gradients by the stratum width. Reusing the latter for Day would change mips, coverage and lighting through cutouts. Preserve mapping, sampler, strict cutoff, ordered LESS ties, primitive ownership, stencil and derivative neighborhoods. Never force early depth writes ahead of discard. Keep full material and light evaluation on the winning samples.

### Stage 3D scope

Validate in actual architectural scenes under changing distance, angle and motion. Use isolated material fixtures to diagnose specific failures.

- Check physically correct BRDF response, energy conservation and lighting integration. Trace diffuse, direct specular, indirect, reflected and emitted energy through real-time, baked and hybrid paths. Check for missing or double-counted contributions.
- Verify asset semantics from import to each evaluator. Check linear data versus sRGB, metallic and roughness channel selection, occlusion, normal convention, tangent handedness, mirrored UVs and two-sided shading. Paired **opaque** alpha lanes can hold scalar data. Mask alpha must remain coverage. Check roughness remapping, geometric normal correction and grazing highlights in the forward, compact and reflected paths.
- Compare stone, walls and pavement in frontal and grazing views. Check physical texture scale, pavement relief, joint depth, normal and bump mapping and fine surface detail. Verify anisotropic mip filtering, smooth transitions between detail levels and stable specular highlights in motion. Check material response, static lighting and shadows across views.
- Evaluate adaptive parallax occlusion mapping only with meaningful calibrated heights and visible depth errors. Measure grazing distortion, occlusion, cost, UV gradients and smooth distance transitions. Evaluate selective displacement where silhouettes or contact shadows justify geometry cost. Check cracks, picking, shadow agreement and consistency with baked surfaces. Require matched visual and frame-time evidence before adopting either.

Technical basis includes [PBRT 4e on normal and bump mapping](https://www.pbr-book.org/4ed/Textures_and_Materials/Material_Interface_and_Implementations) and [footprints](https://www.pbr-book.org/4ed/Textures_and_Materials/Image_Texture), [Real-Time Rendering 4e](https://www.realtimerendering.com/) chapters 6, 9 and 18, [Filament's material model](https://google.github.io/filament/main/filament.html), [Khronos glTF 2.0 material conventions](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#materials), [OpenGL 4.6 per-fragment operations](https://registry.khronos.org/OpenGL/specs/gl/glspec46.core.pdf) and [Tatarchuk on adaptive parallax](https://www.realtimerendering.com/advances/s2006/Tatarchuk-POM.pdf). These are comparison references. Existing authored contracts govern 3A.

## Stage 4A lighting production integration

Restore the original [Lighting Production Integration requirements](../proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md#lighting-production-integration) and the [Owner's editing and Undo policy](../EDITOR_INTERACTION_REGRESSION_OWNER_REVIEW.md#owner-decision). Start by auditing existing generation tools, asset formats, validity checks, visibility data and reflection probe support. Reuse working implementations before adding systems.

1. **Configure in the Editor.** Support real-time, baked and hybrid lighting for compatible created or imported scenes. Expose lighting settings, quality presets, and resource budgets. Explain unsupported configurations, limits and safe alternatives before starting expensive work.
2. **Build Lighting.** Generate, store and manage project-local lighting assets and visibility data. Generate reflection probes and integrate them with the runtime reflection provider. Budget for live, incoming and retiring resources. Report progress and allow safe cancellation. Keep the last valid result for unchanged inputs and report validity accurately after cancellation. Never activate a partial or incompatible generation.
3. **Keep edits safe.** Track geometry, material and light dependencies, including affected probes. Invalidate by region where appropriate and regenerate incrementally across dependent regions where practical. Use a full rebuild when dependencies cannot be isolated safely. Retain unaffected results only while valid. Provide stable editing previews, visible stale warnings and scene-lighting fallback. After Undo, restore baked lighting only when the restored scene and all relevant inputs match.
4. **Demonstrate reuse.** Use the Editor to configure, generate, store and consume lighting and reflections for a previously unoptimized compatible scene. The workflow must require no per-scene C++ or shader changes, manually constructed research data or Codex intervention.

## Stage 4B final renderer integration

Integrate the selected renderer and Stage 4A workflow into the ordinary Release Editor. Remove unnecessary dependencies on private research builds, diagnostic launchers and experimental environment switches. Preserve existing projects, Showcase scenes, user preferences, accepted rendering behavior and safe fallbacks. Verify scene switching, resource admission and retirement, project-local asset resolution and persistence of renderer, lighting, AA, limiter and display settings through save and reopen.

## Stage 4C final qualification and Owner review

Qualify the existing unified Showcase and at least one compatible scene that had no prior optimization. Exercise the complete production workflow in the ordinary Release Editor.

**Import or create scene → configure materials and lights → generate lighting in the Editor → save → reopen → render and navigate.**

Verify the reopened project uses its own valid lighting and reflection assets. Assess material correctness, architectural surface fidelity, lighting quality, cross-view and temporal consistency, reflections, performance and frame pacing, GPU and resource safety, and the complete Editor workflow. Include the two separate Bistro Night workloads. Record limitations and present evidence for final Owner review. Qualification does not confer Owner acceptance, publication authority or Phase 43 approval.

---

## Bounded Stage 1 comparison

**Historical study.** The following sections record earlier proposals and their disposition. The roadmap above governs remaining work.

1. Reuse the published whole-frame route. Measure the missing split between visibility, replay, light integration, reflection and Editor work on the final field. Keep any sample readbacks outside timed windows.
2. On the actual surface distribution compare three families. Vary the frequency of current transport with 4× coverage, evaluate native reconstruction and reduced shading as a joint cost and quality choice, then test accelerated closest-hit transport independently of the production API. Screen algorithm variants on loss of energy, geometry and local detail before predicting a frame rate.
3. Price memory, synchronization and the remaining full-frame work. Use the reference and matched motion to expose adverse cases. End the study when there is a credible design or a demonstrated architectural blocker. Leave any production changes for a separate decision.

## Stage 2 proposal

**Historical Stage 1 proposal.** Stage 2A covered steps 1 and 2 and the matched AA comparison. [Stage 2B](STAGE_2B_REPORT.md) addressed step 3 with controlled, measured angular approximations under the [revised Owner policy](ARCHITECTURE_DECISIONS.md#owner-revision-for-stage-2a-and-successors). It supplies no universal contribution bound. [Stage 2C](STAGE_2C_REPORT.md) superseded the proposed step 4 with spatial probes and current-frame planar visibility under a 5–6 ms reflection budget. The two-view prototype and fixed 96-column choice are historical. The [accepted stability and frame-pacing decisions](ARCHITECTURE_DECISIONS.md#accepted-stage-2c-baseline) supersede them. The time allocations are engineering targets. A faster result in one pass can fund another only after a complete frame confirms the trade.

1. **Establish ownership and a reference path.** Keep the ordinary Release installation and supported forward and 4× paths intact. Add an internal opt-in backend choice at [frame submission](../../../GEngine/src/Renderer/FrameSubmission.cpp) using resource capabilities and immutable generation IDs. Keep geometry, material, lighting, visibility and ray results separate. Expose mesh, instance, draw, primitive and side identity, current transforms, projected derivatives, linear materials, emitter distributions, opacity rules, units, and explicit resource handles with lifetimes. Do not require any future GI, animation or offline renderer.
2. **Replace banded material replay first.** Retain the rasterizer's exact per-sample winners for opaque and masked geometry. Validate the ID range, background sentinel, primitive bases, mirrored instances, clip conventions and tie order. Keep blending, coverage masks, picking and unsupported derivatives on the ordinary path until covered. Bin visible work into bounded tiles, reconstruct a single surface at a time, use analytic gradients and share only equivalent material work. Split or drain full queues deterministically with a complete fallback. Compare ownership, UV footprint, normal, alpha, HDR and display against the frozen path at the terrace and turn first. Account for all workspace. If visibility plus material cannot approach 9 ms, revisit this design before adding a second API.
3. **Test one bounded lighting representation.** Start from the exact existing GEHF reader, retain every supported format, and produce a reversible derived index keyed by the source identity. Construct one hierarchy per compatible spatial region. Bound the RGB contribution of each angular group over the sample footprint, preserve separate visible and hidden fractions and measure the sum of residuals. If a reliable bound cannot be obtained, descend to the original tap and aperture evaluation. Keep direct and bounced radiance distinct. Test dark recesses, contact transitions, glancing chrome and colored signs. Price data preparation, occupancy, overflow, precision and fallback cost against the **8.5 ms** envelope. Do not rebake.
4. **Use a closest-hit interface with an OpenGL reference implementation.** Separate mirror and finite-lobe work from the broad response. Compact in local order, use bounds for adaptive refinement, and retain source and hit energy accounting. Start with the existing tree as the differential control. Exercise all 23 recorded discrepancies, shared edges, masks, misses and self-exclusion. Establish a numerically robust reference before enabling an accelerator. If geometry still dominates, weigh one conservative wide-tree layout against the measured hardware alternative. Hardware needs same-device sharing, deterministic results, safe construction, real handoff timing and automatic lossless fallback. Charge query generation, sorting, hit radiance and combine against **8 ms** plus separately counted synchronization.
5. **Integrate before broadening AA.** Run the current-frame path under 4× coverage first. Compare GPU timestamps, CPU clocks, allocation peaks and display on the same frames. No AA option can hide incorrect lighting. Consider native temporal AA only if justified by the measured remainder and stable validation under motion, disocclusion and camera cuts. Retain user options and reference defaults. Keep DLSS Super Resolution outside qualification.
6. **Decide whether the architecture merits further work.** Repeat the original separate stationary and free-navigation workload protocol with timing free of captures, plus the ordinary Editor control. Preserve native settings, verify every allocation and retirement, and inspect the matched Cycles, NVIDIA, Owner and adverse motion views. Compare Sponza, Day and Temple first unchanged and then with the new reflection architecture explicitly enabled. Track frame tails and memory as well as averages. Document any missing scene data, quality loss or missed time limit. Failures remain open. No Stage 3 or Owner approval follows automatically.

Resource admission applies before every step. Retire old generations only after CPU and GPU use ends. Keep a valid same-frame render on a capacity refusal, invalidate work after edits and do not switch to lower quality. The [decision record](ARCHITECTURE_DECISIONS.md) limits the alternatives and the [report](ARCHITECTURE_FEASIBILITY_REPORT.md) gives measured baselines.
