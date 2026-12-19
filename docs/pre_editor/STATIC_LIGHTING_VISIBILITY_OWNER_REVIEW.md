# Static lighting and visibility | Owner review

**17 December 2026 · Frozen at Owner direction · Sponza High Fidelity for local review**

**Recommendation.** Retain High Fidelity as an opt-in prototype. Keep Standard as the production default. Sponza has a working Editor selection, visibly cleaner architectural contacts and a measured **45.47 FPS** in the observed Release. The broad change in the full image is modest. Important lines, contact shadows and dark recesses improve. Some seams and dark errors remain. **Defer production adoption.** Neither the final three-scene comparison nor presentation qualification is complete.

[Compare the actual frames](static_lighting_visibility/index.html#Gallery/foot) · [Launch the private Editor](static_lighting_visibility/Open-Review.cmd) · [Measured costs](static_lighting_visibility/OBSERVATIONS.md) · [Follow-up roadmap](static_lighting_visibility/FOLLOW_UP_ROADMAP.md)

## Minimal Owner check

1. Open [the comparison](static_lighting_visibility/index.html#Gallery/foot) locally. Drag the divider over the pillar foot. Use **Compare Cycles** and **1:1**. Then inspect the [door jamb](static_lighting_visibility/index.html#Portal/jamb) and [stair edge](static_lighting_visibility/index.html#Stairs/steps). Check whether the light at the join looks plausible and the recess still reads as dark stone.
2. With the Editor closed, double-click `C:\dev\GEngine-pre-editor\docs\pre_editor\static_lighting_visibility\Open-Review.cmd`. Keep the console open. The private project opens at the fountain with High Fidelity selected. Leave exposure and profile unchanged. In **World Settings → Rendering → Quality → Lighting Quality**, choose **Standard**, then **High Fidelity**. Let each change finish. Look along the base of the fountain as you move. Close without saving. No build or bake is required.

Judge whether the gain in contacts and depth warrants the cost as an optional mode. A pressure refusal or an inactive-lighting warning means the requested lighting was not verified. Keep the previous selection and record the warning. Do not lower the asset or viewport settings.

[Actual ordinary Editor window](../../logs/pre_editor/static-lighting-visibility/qVisits/qOwner/opened.png) · [Rendering controls](../../logs/pre_editor/static-lighting-visibility/qVisits/qOwner/quality.png) · [Quality history](../../logs/pre_editor/static-lighting-visibility/qAuditS3/audit.json)

## Exact Release and local project

This is a private **Release x64 OpenGL** build, `qBuild3`, based on `6f06b68a528b1eff1a939c01af3bbdf00bc98d64` at `pre-editor-lighting-signal-delivery-approved`. It includes 19 local source changes. The approved installed Release remains available. The paths below start at **`C:\dev\GEngine-pre-editor\logs\pre_editor\static-lighting-visibility\private\`**.

| Item | Path relative to that folder |
| --- | --- |
| [Editor](../../logs/pre_editor/static-lighting-visibility/qBuild3/build.json) | `Release\GEngineEditor\GEngineEditor.exe` |
| [Project](../../logs/pre_editor/static-lighting-visibility/qVisits/SeriesOwner.json) | `Showcase\Lighting SeriesSponza.geproject` |
| [Startup scene](../../logs/pre_editor/static-lighting-visibility/qVisits/qOwner/start.gescene) | `Showcase\Assets\Scenes\Lighting SeriesOwner.gescene` |
| Base and [companion](../../logs/pre_editor/static-lighting-visibility/sWhole/companion.json) | `Showcase\Assets\Directional Lightmaps\Atrium-contactF.gelm` and `Atrium-contactF.gehf` |
| Runtime shader | `Release\assets\Shaders\pbr_cascade_shadow.frag` |

| SHA-256 identity | Value |
| --- | --- |
| Ordinary Editor | `676a4f79aa52689c3f5f2549e383608a5384d6644dce760b762a9d7ad0321c8e` |
| [Observed Editor](../../logs/pre_editor/static-lighting-visibility/qObserve3/build.json) | `8f3a644617ac73d885ba4dbedf3937b6b95b295d2207d9245b8d9e56fd7afc35` |
| Fragment shader | `889e9fe9a6f07ac07c56d950ce29dd8b334ef2cd68432d7832f3828f635899c9` |
| GELM | `0def9b17d9ebddb6e7d413b4c8cbab27bec856d43ff0ea0aace31d451f013ef3` |
| Complete GEHF file | `234694e2611b5519bd577242938c13c866f81104885d68134924ddb757615913` |
| GEHF payload pinned in the scene | `9be7342c1e326989cf5b9fde28800fbf0d2c950e8fe1228fed1ab7a4c6f113fc` |

The [ordinary startup](../../logs/pre_editor/static-lighting-visibility/qVisits/qOwner/start.json) verified all three stores, presented this project with zero refusals and [exited cleanly](../../logs/pre_editor/static-lighting-visibility/qVisits/qOwner/finish.json) with identical scene bytes. The observed build shares 53 of 56 affected units. Its three instrumentation changes capture frames, camera replay and timing data. [Identity and reproducibility](static_lighting_visibility/README.md)

## What changed on screen

**The missing floor shadow was a projection failure.** In Sun Temple both casting point lights are in free space above their own bowls. A 10 cm near plane cut off the light-facing side of the fixture. The opaque single-sided draw then correctly rejected the reverse side. Indiscriminate two-sided casting would replace the lost entry with a different blocker. The [caster analysis](static_lighting_visibility/DIRECT.md) separates thin sheets, masked holes, closed solids, fixtures and ambiguous embedded sources.

![Sun Temple floor, original projection, caster-aware projection and Cycles](../../logs/pre_editor/static-lighting-visibility/points2/details.png)

*Source above, Passage below. Left to right, approved, only the projection changed, matched Cycles. Fixed exposure. [Native coordinates](../../logs/pre_editor/static-lighting-visibility/points2/layout.json).*

High Fidelity keeps the requested plane when safe. It conservatively bounds each shadowing point against eligible world-space caster boxes, accounts for floating-point resolution and uses the result for all six faces and the blocker search. It preserves authoring, layer masks, bias and culling. On the two floor regions the count more than .02 above Cycles in linear Y fell from 2,685 to zero and from 16,348 to eight. The indirect signal at the original witnesses stayed identical. The floor is now slightly too dim. This test does not establish correct lighting inside a solid.

**A correct ray can start on the wrong side of a wall.** On the Sponza steps, the usual .75 mm lift had already crossed another surface at 49 of 61 investigated receivers. All 180 substantial links looked clear on that lifted plane. Starting near the face revealed 144 blocked connections. Separately, one pixel-frequency lighting address could cross a contact inside a 4× MSAA pixel. [The address controls](static_lighting_visibility/EDGES.md) and [the physical replay](static_lighting_visibility/CONTACTS.md) demonstrate why either correction in isolation left defects.

![Gallery contact, two positions in four versions](../../logs/pre_editor/static-lighting-visibility/sRidgeReport/details.png)

*Approved, first checked High Fidelity, refined High Fidelity and Cycles. The bright strip recedes. Some pixels still glint at the join. [Locations](../../logs/pre_editor/static-lighting-visibility/sRidgeReport/layout.json).*

In Gallery, 368 strong bright peaks without a counterpart in Cycles became 235 and then 201. At the doorway the same count went from 552 to 76. At the fountain the matched reference itself is dark. The final result keeps the recess dark, with lower error on the darkest tenth. The earlier per-sample trial still wins on whole-frame error at the doorway. A separate finite-sun change improves partially shadowed points on average but increases the frequency of some large visibility errors. Neither the new storage nor the shadow filter settles shadow qualification.

## Actual post-material comparisons

These are full-resolution GPU resolves compared to registered Cycles beauty frames in linear HDR. All 2,073,600 pixels count in a full frame. The table reports mean absolute luminance error. Regions are fixed inspection areas chosen to show specific problems. [Numeric comparisons](static_lighting_visibility/COMPARISONS.md) also cover RGB, directional color controls, tails, blocks, false and missing edges, and darker pixels. Display images use the same exposure and AgX conversion within a camera. [Official images](../../logs/pre_editor/static-lighting-visibility/official1/qualitative.png) provide qualitative context only.

| View and evidence | Full image, approved → trial | Local detail, approved → trial |
| --- | --- | --- |
| [Sponza Fountain](static_lighting_visibility/index.html#Sponza/recess) · selected | .011698 → .011345 | Fountain base .000709 → .000652 |
| [Aisle](static_lighting_visibility/index.html#Aisle/recess) · selected | .013138 → .013016 | Wall and floor .001613 → .001459 |
| [Stairs](static_lighting_visibility/index.html#Stairs/steps) · selected | .000410 → .000356 | Steps .000207 → .000162 |
| [Gallery](static_lighting_visibility/index.html#Gallery/foot) · selected | .003522 → .003350 | Pillar foot .000299 → .000204 |
| [Doorway](static_lighting_visibility/index.html#Portal/jamb) · selected | .000959 → .000876 | Jamb .000216 → .000075 |
| [Bistro Frontage](static_lighting_visibility/index.html#Bistro/plants) · earlier Editor | .030500 → .026679 | Entrance plants .060172 → .011365 |
| [Temple Source](static_lighting_visibility/index.html#Source/rear) · earlier diagnostic | .013763 → .012964 | Behind pillar .022071 → .002857 |
| [Temple Contact](static_lighting_visibility/index.html#Contact/foot) · earlier diagnostic | .031643 → .025915 | Ground contact .030967 → .030967 |

**Sponza.** The selected build reduced jamb error by about 65% and pillar-foot error by 32%. Gallery’s darkest reference tenth improved from .000314 to .000150. At the more sensitive 12-code threshold, dark troughs on Stairs increased from 970 to 1,038. Undo returned the approved frame. Redo exactly reproduced High Fidelity. A [short 18 mm motion](../../logs/pre_editor/static-lighting-visibility/sTracking2/motion.json) retained 13,831 opaque tracks, with exact returns in both modes. This leaves wider navigation, specular motion and thin-surface stability open.

**Bistro.** The earlier `qObserve1` run used `bComplete`. [The entrance improved](static_lighting_visibility/index.html#Bistro/plants), while [paving got darker](static_lighting_visibility/MATERIAL.md#a-specific-regression) in an opaque control despite an accurate diffuse term. [Terrace](static_lighting_visibility/index.html#Terrace/11) and [Walk](static_lighting_visibility/index.html#Walk/full) are diagnostic variants. [Bright flecks remain](../../logs/pre_editor/static-lighting-visibility/bTallStart/details.png). The later `bCrown` file passed reader and independent sample checks only. The dense foliage pilot stopped at 909,312 of 6,349,839 sites. Neither planned full solve started. No unfinished data enters the selection.

**Sun Temple.** The [projection correction](static_lighting_visibility/index.html#Source/floor) and the earlier adaptive panels have actual GPU evidence. The ground-contact box stayed unchanged and [grazing pavement](static_lighting_visibility/index.html#Grazing/pavement) still misses substantial light. The later `tWhole` package has independent path and reader evidence only. Final integrated images, motion and timing are missing. Hall and Dome lack final High Fidelity comparisons. Do not transfer the earlier results to either later package.

## Performance and safety

On the 8 GiB RTX 3070 Laptop, the [observed intervals](static_lighting_visibility/OBSERVATIONS.md) contain 2,000 consecutive frame-start differences per mode. They measure steady rendering, excluding selection and loading. They do not establish display presentation or the historical comparisons against Recovery.

| Build and scene | Mode | FPS | P95 ms | P99 ms |
| --- | --- | ---: | ---: | ---: |
| qObserve3 · Sponza | Standard | 158.44 | 8.760 | 9.211 |
| qObserve3 · Sponza | High Fidelity | **45.47** | **23.838** | **24.587** |
| qObserve1 · earlier Bistro | Standard | 67.56 | 22.411 | 28.486 |
| qObserve1 · earlier Bistro | High Fidelity | 34.96 | 30.656 | 31.364 |

Both observed High Fidelity intervals fit the proposed 30 FPS, 33.33 ms P95 and 40 ms P99 limits. Standard retains its historical 60 FPS, 16.67 ms and 20 ms requirements and all relative and submission gates. **Earlier Bistro Standard missed both tails.** No broad rerun, relative qualification or waiver occurred.

Sponza adds **140.59 MiB** with a **142.59 MiB** incremental transfer peak. Total live lighting reached 203.45 MiB. The board reading after selection was 6,977 MiB. One admission cleared the required margin by only 17,840,960 bytes. The longest intervals across selection, Undo and Redo were 2.459, 1.977 and 2.671 seconds. Switching can visibly stall. The Sponza jobs that supplied the file traced 7.24 billion directions in 3.52 accumulated CPU Cycles hours, excluding prior bakes, geometry processing and packing. [Detailed costs and refusal history](static_lighting_visibility/COSTS.md)

## Architecture worth carrying forward

| Decision | Evidence and limit |
| --- | --- |
| Keep the offline solver and the original GELM as a compatible base | The same path-traced signal behaves very differently when its address changes. Existing maps remain useful on their valid surfaces. Sparse back sides and genuinely unsupported geometry still need explicit treatment. |
| Build support from oriented geometry | Split disconnected sheets, subdivide by local geometry, keep the two sides distinct and test the entire interpolation footprint. Move the origin within verified clearance. Use separate small cells where interpolation is unsafe. The spatial index accelerates lookup without merging radiance across a boundary. [Placement, uniform grids and hierarchy](static_lighting_visibility/SAMPLING.md) |
| Measure uncertainty separately from visibility | Some extreme Temple indirect samples were direct glossy sunlight at the first hit of an incoming ray. Clamping would remove real paths. Reuse unchanged origins, trace additional independent batches and retain unsmoothed controls. [Held surfaces and rare paths](static_lighting_visibility/FIELD.md) |
| Retain directional color | Full signed RGB SH9 is the comparison point. A compact luminance-only angular field can hide errors visible on tilted normals. The Sponza package fits a smaller opponent-color encoding after pressure tests. Bistro and Temple retain the RGB coefficients. [Before and after material response](static_lighting_visibility/COMPARISONS.md) |
| Keep sample position, material evaluation and physical coverage distinct | Use the covered MSAA sample when addressing the field. Preserve the approved AO and tangent conventions, texture resolution, mip behavior and material inputs. For thin geometry, use the actual masked support and side. [Coverage and visibility trials](static_lighting_visibility/DETAILS.md) |
| Admit by available resources | The companion uses no automatic fixed lighting tier. Check physical headroom and the managed ledger, including the incumbent, staging, retiring owners and the new stores. A failed request leaves the current selection intact. The legacy file limits and explicit operator restrictions still apply in their original roles. [Replacement and refusal evidence](static_lighting_visibility/COSTS.md) |

The three packages exercise different layouts in a common reader. The builders are offline research tools with explicit inputs and selected experiments. They do not yet provide a general import-to-bake workflow, an automatic representation decision for a new asset, or sufficient evidence to retire the original renderer. No camera, screen mask or reference image authorizes a lighting sample.

## How the setting behaves

In **World Settings → Rendering → Quality**, Lighting Quality offers **Standard** and **High Fidelity**. Existing projects open in Standard. Standard keeps its original programs, data, projection and performance obligations. The new choice is independent of the quality profile. Both use OpenGL, physical 1920 × 1080, 4× MSAA, 16× anisotropic filtering, High shadows and the original full-resolution inputs in these tests.

High Fidelity requires a verified sibling `.gehf` tied to the exact `.gelm`, scene, material and geometry dependencies. Selecting the option explicitly pins the companion. Opening, saving and history replay check compatibility. A missing, replaced, damaged or unaffordable file cannot authorize a lower quality as High Fidelity. A stale active scene displays an inactive warning and can show the existing scene-lighting preview. This differs from incomplete spatial coverage inside a valid file. [Settings, file format and actual Editor tests](static_lighting_visibility/QUALITY.md)

**Migration.** Keep the approved projects and binaries intact. Preserve a Standard scene plus its original dependencies before opting a copy into High Fidelity. Install a matched pair with no live writers, switch explicitly and save only after the choice and scene have been checked. To recover, restore the exact pair and dependencies. For a different bake, return to the valid Standard scene and select the new pair explicitly. On a pressure refusal, release unrelated GPU use or leave Standard selected. Do not reclaim the live generation early. An older binary should open the separate Standard copy.

**Still mandatory.** All six [visual requirements](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md#mandatory-open-visual-acceptance-criteria) remain open for final qualification, including original texture fidelity, lighting and natural shadows, surface detail, generalization and final checks, view-dependent correctness and temporal stability, and ordinary scene workflows. Reflection Architecture and Surface Detail & PBR remain separate mandatory work. Broad invalidation still needs regional validity, incremental builds, stable previews, Editor build progress and cancellation, and input-checked restoration after Undo. [Production obligations](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md#lighting-production-integration) remain deferred.

**Boundary.** The approved HEAD and tag remain unchanged. The prospective Editor and engine source changes are local and uncommitted. San Miguel was not used. Phase 43 remains rejected and unpublished. No next campaign or publication is authorized.

## Preservation and follow-up

[Follow-up roadmap](static_lighting_visibility/FOLLOW_UP_ROADMAP.md) records the unresolved hypotheses, reusable files, failed alternatives and evidence that would resolve each question. [The study ledger](static_lighting_visibility/README.md#closure-at-owner-direction) records the interrupted pilot, private cache cleanup, restored staging duplicates and the original storage allocations restored for 24 audited traces. An accidental import ran an earlier benchmark. Its eight outputs are isolated and excluded. Prior research identities were checked again.

This is the end of the research campaign at Owner review. No commit, publication or additional campaign.
