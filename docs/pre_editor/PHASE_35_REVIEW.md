# Phase 35 independent shadows and contact hardening

**Phase 35 is open for visual inspection. A first-draw performance regression blocks technical acceptance.** The ordinary Release Editor supports two independent Directional and two independent Point shadow owners in one view. Directional contact hardening is opt-in. The Owner's Phase 35 visual decision is pending.

| Ordinary delivery | SHA-256 |
| --- | --- |
| `bin/Release/GEngineEditor/GEngineEditor.exe` | `7924785adc9ac3451aa4e53da4ff3f4a9eec839c4b22b13523114a7e016ac243` |
| `bin/Release/assets/Shaders/pbr_cascade_shadow.frag` | `25ad9e57055bfb3b0855f1e71438ee988e3dd1d78e5b316566d45c8275d79e88` |
| Published Phase 34 predecessor | Commit `ea0e006f0c1905be15d7e6452e68803c558b02a8`, annotated tag `pre-editor-phase-34-approved` |

The root Visual Studio solution built GEngineEditor and RigidBodySimulation in both x64 configurations. Final Release emitted zero warnings and errors. Final Debug emitted zero errors and warnings. The earlier Debug compilation emitted 1,044 external MSVC C4996/STL4043 diagnostics from bundled spdlog/fmt. Both configurations had zero actionable first-party warnings. [Build records](../../logs/pre_editor/phase-35/shadows-01/delivery-builds.json)

The profiled Editor had SHA-256 `d0bc4d5368a3fb21b19a97ed1f791684aee2b1d4152bdb6f990addab79c75373`. A final source whitespace check removed one carriage return from an added validation line and one empty line at the end of each new pool file. In each executable only four bytes changed, all within PE timestamps. All executable code and shader bytes match the profiled delivery. The delivered Editor reopened the saved settings and passed the owner-count/Undo interaction. The delivered RBS reached Jolt loading complete and exited normally. [Binary comparison](../../logs/pre_editor/phase-35/shadows-01/delivery-code.json) · [Delivered Editor controls](../../logs/pre_editor/phase-35/shadows-01/contact-ui-delivery/point-effective.png) · [RBS smoke](../../logs/pre_editor/phase-35/shadows-01/rbs-delivery/smoke.json)

## Owner inspection

Open `C:/dev/GEngine-LocalProjects/RenderingShowcase/RenderingShowcase.geproject` in the ordinary Release Editor. In **Content Browser → Project Assets → Scenes**, open **Shadow Contact**. Its four lights start with the inherited profile. The scene includes a ground receiver, four identical blockers, a thin bar and the masked Work Lamp.

1. Select **Sun - key**. Under **Properties**, choose **Shadow Filter → Contact hardening**. Compare **Source Angle** at 0.53° and 4°. Look beneath the touching block and the block with its base 1.5 m above the floor. The far shadow should widen more than the near one. The thin bar and lamp grille provide additional silhouette checks. [Inherited profile](../../logs/pre_editor/phase-35/shadows-01/installed-contact/reference.png) · [4° contact hardening](../../logs/pre_editor/phase-35/shadows-01/installed-pcss/reference.png)
2. Select **Point - warm**, choose **Soft PCF** and set **Source Radius** to 0.20 m. Inspect the floor and rotate around the blocks. Toggle **Cast Shadow** and use Undo. **World Settings → Rendering → Runtime information** should show the Point owner count move from two to one and back to two while both Directionals remain. **Properties → Advanced** shows effective map size and updated faces or cascades. [Point controls](../../logs/pre_editor/phase-35/shadows-01/contact-ui-final/point-advanced.png) · [One Point](../../logs/pre_editor/phase-35/shadows-01/contact-ui-final/one-point.png) · [Restored](../../logs/pre_editor/phase-35/shadows-01/contact-ui-final/restored.png)
3. Open **Industrial Warehouse**, pause and then rotate. Observe **Opaque**, **Directional shadow**, **Point shadow** and **Present** in the Performance Profiler. Repeat a short rotation in **Medieval Village**. In the local **PokemonBattleSandbox** project inspect the original platform and Directional shadow from the saved view. Its project and scene identities matched before and after the run. Private assets and captures stay local.

## Ownership, projection and filtering

| Concern | Phase 35 behavior |
| --- | --- |
| Identity and lifetime | Directional maps belong to a full light and camera identity. Points share a light's radial map across views. A retained submission pins its depth storage and exact matrices. A subsequent write uses a fresh generation while the old one is retained. GPU work and final release belong to the graphics owner. |
| Culling and invalidation | Conservative bounds include offscreen casters that can reach the receiver region. Cache keys include caster identity, mesh revision, submesh, transform, layer, cull mode and masked alpha coverage with texture and sampler revisions. Independent face or cascade lists determine dirty projections. A tint or receiver-filter edit can reuse depth. |
| Directional | Five orthographic cascades use a light-space snapped center, a rotation-stable fitted extent, conservative depth limits and 10% split overlap. The Phase 33 projection-scaled receiver bias is retained. The default uses nine PCF comparisons. Optimized PCF uses four gathers in the interior and the reference sampling at the border. |
| Contact hardening | Eight blocker samples and up to twelve filtering taps. Orthographic depth separation is converted to metres before multiplication by the tangent of half the authored angular diameter. Both radii are capped at twelve texels in the active cascade. Zero source angle gives a single hard comparison. |
| Point | Radial depth and the accepted face-texel bias remain in force. The inherited profile uses twenty taps. Optional Soft PCF offsets eight cube directions in a tangent plane with a source-radius footprint capped at six face texels. |
| Resource and update limits | At High, each six-layer D32F product uses 384 MiB of logical depth storage. Four use 1,536 MiB. The project default allows 3 GiB, including retained depth and admitted external shadow storage. Each pool has 32 generation slots. One view admits at most ten Directional cascades and twelve Point faces for update. Spot keeps its existing separate owner. Capacity or budget failure returns a recoverable diagnostic. |

The authoring path runs from the existing light component and scene document into immutable frame extraction, the shadow pool, the submission frame block and material receiver. The binding contract appends an owner table to the existing frame block, with two array samplers and two cube-array samplers at units 12–15. Receiver visibility for the admitted owners is computed before the tiled BRDF loop. The shader skips that preparation when the view has zero independent maps. Phase 36 owns independently shadowed Spots and their source radius. Phase 37 owns mixed-filter integration. [Component](../../GEngine/include/GEngine/Component/RenderComponents.h) · [Pool](../../GEngine/src/Renderer/ShadowPool.cpp) · [Frame submission](../../GEngine/src/Renderer/FrameSubmission.cpp) · [GPU layout](../../GEngine/src/Renderer/SubmissionGpuLayout.h) · [Receiver](../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag) · [Scope](active/PHASE_35_37_SHADOW_QUALITY_SCOPE_01.md)

## Correctness and visual evidence

The depth readback found non-background samples in all four maps. Moving one Point dirtied its six faces. The other three depths and a retained older submission stayed byte-exact. A second camera received new Directional cascades and reused both Points. A caster edit dirtied five cascades for each sun and three faces and one face for the respective Points. A forced budget refusal recovered the previous valid maps. Deleting and undoing a light preserved its old depth and created a new generation. [Depth and failure evidence](../../logs/pre_editor/phase-35/shadows-01/depth-verification.json)

The inherited and optimized Directional PCF images matched across 865,480 sampled viewport pixels. A 120-frame sequence at 1920 × 1080 crossed the first cascade split during separate camera, light and caster movement. All 735,000 paired region pixels matched across the two PCF modes. The largest contact-edge drift perpendicular to its geometric trajectory was 0.574 physical pixels. A horizontal scan through that slanted edge measured up to 1.242 pixels after scanline correction. For the opt-in Point filter, eight occluded pairs on one cube-face boundary differed by at most one channel code across the boundary under either profile. The other sampled seam had no occluded pair. Masked and grazing edges remain part of Owner inspection. [Motion comparison](../../logs/pre_editor/phase-35/shadows-01/motion-comparison.json) · [Edge trajectory](../../logs/pre_editor/phase-35/shadows-01/contact-edge-distance.json) · [Point seam samples](../../logs/pre_editor/phase-35/shadows-01/point-face-edges.json)

| Block base clearance | PCF edge width | 4° Directional PCSS edge width |
| --- | ---: | ---: |
| 0 m | 3.95 px | 4.29 px |
| 0.75 m | 2.21 px | 5.50 px |
| 1.50 m | 3.17 px | 14.30 px |

These are image-space 10–90% widths on the shadow cast by each block's top. Other shadows obscured the usable scanlines for the 0.25 m block. The final receiver reproduced the earlier PCF and PCSS reference images exactly. [Edge measurements](../../logs/pre_editor/phase-35/shadows-01/contact-edge-widths.json) · [Final image verification](../../logs/pre_editor/phase-35/shadows-01/installed-image-comparison.json)

## Runtime costs

The ordinary Editor ran uncapped with VSync off, High shadows, 16× MSAA and 16× anisotropy. Both connected displays reported 60 Hz. The large-scene samples used the same maximized 2560 × 1360 client and saved dock layout. The separate motion and dirty-map probes verified a 1920 × 1080 physical scene target and effective 16 samples. GPU pass figures use delayed timestamp pairs. Frame intervals and Present include host and desktop waiting.

| Workload | Stationary / moving FPS | Opaque GPU P95, stationary / moving | Frame interval P95, stationary / moving |
| --- | ---: | ---: | ---: |
| Published Warehouse, effective Spot only | 152.33 / 149.16 | 3.356 / 3.391 ms | 10.13 / 10.14 ms |
| Phase 35 Warehouse, matched Spot only | 143.52 / 149.82 | 3.400 / 3.482 ms | 10.82 / 10.14 ms |
| Phase 35 Warehouse, authored Directional, Point and Spot | 126.85 / 130.85 | 4.421 / 5.055 ms | 12.19 / 14.02 ms |
| Phase 35 Medieval Village | 238.15 / 218.34 | 0.807 / 1.216 ms | 8.00 / 8.00 ms |
| Phase 35 PokemonBattleSandbox | 234.07 / 244.73 | 0.719 / 1.196 ms | 6.60 / 8.00 ms |

Warehouse had 274 authored entities, fifteen lights and seventy opaque draws at the fixed view. Phase 34's first-Directional and first-Point selection skipped two later lights with authored shadow intent. For equal work, only those two Cast Shadow flags were switched off on a disposable copy. The production scene retains both. During motion the authored scene spent 1.892 ms P95 on dirty maps and 11.585 ms P95 in Present. The RTX 3070 Laptop reported process-run board medians of 1,545 MHz, 88.64 W, 71 °C, 78% utilization and 2,049 MiB used. Board memory includes other allocations. Village's published opaque P95 was 0.703 / 1.131 ms with the old cascade fit and filter. Stable 165 FPS, complex high-poly scaling beyond these projects and hardware-independent timings remain unestablished. [Detailed pass, board and frame percentiles](../../logs/pre_editor/phase-35/shadows-01/installed-costs.json)

On the four-owner contact scene, cached opaque GPU P95 was 1.339 ms inherited, 1.334 ms optimized PCF and 1.415 ms with the key sun at 4° PCSS. The matched PCSS receiver increment was 0.076 ms. For the masked Work Lamp at 1080p, 180 consecutive edits changed real casters for Directional, Point and Spot. Summed dirty-map GPU elapsed was 0.828 ms median, **1.179 ms P95 and 1.241 ms P99**. Each pass submitted 26 draws. Per-type GPU P95 was 0.142, 1.009 and 0.033 ms respectively. The 59 preceding settled frames redrew zero map layers. These focused samples fit the historical 3.5 / 5.0 ms dirty P95/P99 ceilings. Formal performance qualification is suspended and OD-11 repeatability remains **INCONCLUSIVE**. [Dirty-map evidence](../../logs/pre_editor/phase-35/shadows-01/installed-dirty-cost-1080p.json)

## Open performance gate

**P35-01 — first opaque draw on preserved work.** The equal-work Warehouse took **980.759 ms CPU** in its first opaque submission. Loading the published receiver into the same executable and scene reduced this to **405.322 ms**. A byte comparison of both installed asset roots found that only the receiver shader differed among 279 files. The published Phase 34 executable measured 416.684 ms. The initial Phase 35 shader took 1,706.367 ms. Hoisting bounded shadow lookups improved cold and warm costs, but the final shader still added **575.437 ms** against the same-executable control.

A bounded trial shared sampler and cascade filter code. It reached 843.898 ms on the first equal-work draw, while its stationary and moving opaque P95 rose to 3.490 and 3.528 ms. The installed candidate retained the faster steady-state path. On the final four-owner scene, the first Directional GPU timestamp interval reached 1.35 s with inherited filtering and 1.73 s with PCSS. The Work Lamp's first Point interval reached 1.10 s. GPU timestamps during first use can include queue starvation and driver realization. The observations isolate the receiver shader's effect on first submission. Internal compiler time and pure raster execution remain unmeasured. [Cold attribution and all trials](../../logs/pre_editor/phase-35/shadows-01/cold-first-use-result.json)

The existing material provider creates the lit program before the view selects shadow owners and filters. The next narrow correction to evaluate is a lazily selected default receiver and a separately realized soft receiver inside that provider. It must retain exact material program generations during scene replacement, preserve masked coverage and verify first use with both one-light and mixed views. That change extends the frozen Phase 35 source ownership into the material program provider. The performance non-regression gate stays open. Owner visual inspection can proceed with the delivered Editor.
