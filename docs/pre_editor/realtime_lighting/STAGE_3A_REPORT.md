# Stage 3A · Masked Geometry and Overdraw Optimization

**Local Release x64 for Owner review · 19 December 2026 · Acceptance pending**

[Open Showcase](../../../Open-GEngine-Showcase.cmd) · [Release identity](STAGE_3A_RELEASE_01.json) · [Roadmap and material audit](ARCHITECTURE_PLAN.md) · [Architecture decisions](ARCHITECTURE_DECISIONS.md#stage-3a-selection)

**Bistro Day** reached **15.84 ms P95** during live motion. Replaying identical poses gave **17.50 ms P95**. In the 14 dense-foliage views, average masked GPU time fell **70%** and total measured scene GPU time fell **44%**. All 14 previously exceeded 16.67 ms per frame. The slowest of those views now took 15.38 ms. The 16.67 ms goal remains open across the full route.

## Bistro Day evidence

All timing values are milliseconds except FPS. Each pair goes from the Owner-accepted FramePacing renderer to Stage 3A.

| Measurement | Live Release motion | Identical poses |
| --- | ---: | ---: |
| Intervals | 765 → 831 | 250 → 250 |
| Average FPS | 76.64 → 83.18 | 69.81 → 78.64 |
| P95 frame | 21.78 → **15.84** | 23.07 → **17.50** |
| P99 frame | 24.87 → **18.11** | 25.66 → **19.14** |
| Worst frame | 25.67 → **19.60** | 27.24 → **21.53** |
| Over 16.67 ms | 103 → 26 | 55 → 21 |
| Masked GPU mean | 3.63 → 2.56 | 4.52 → 2.83 |
| Masked GPU P95 | 14.20 → 4.76 | 15.98 → 4.89 |
| Masked GPU maximum | 17.57 → 5.92 | 17.54 → 5.57 |

- **Live motion** used both actual Release executables and the [existing input route](../../../tools/showcase_review/motion_test.py) with five seconds of continuous rotation followed by five seconds of free-camera navigation. Rotation improved from 64.66 to 76.50 FPS, free navigation from 88.62 to 89.86. Frame starts include Editor and presentation costs. Pass timestamps were collected later with no missing GPU timers. [Baseline](../../../logs/pre_editor/unified-showcase/stage3a/original/day/summary.json) · [Candidate](../../../logs/pre_editor/unified-showcase/stage3a/release/day/summary.json) · [All five scenes and input hashes](../../../logs/pre_editor/unified-showcase/stage3a/release-motion.json)
- **Identical poses** used two private observer builds linked with the corresponding production rendering objects. Both took the nearest recorded pose every 40 ms in Day and every 80 ms elsewhere, following 16 warmups. Captures, picking readbacks and synchronous invocation queries were separate from the timed motion. The [comparison record](../../../logs/pre_editor/unified-showcase/stage3a/comparison.json) confirms identical pose lists and records image differences separately. The delivery executable contains no pose observer.
- **Net cost** includes the added coverage draw. Mean / P95 summed scene GPU time changed from 13.71 / 22.98 to 12.29 / 16.51. At 3.92–4.44 s, mean masked time fell from 15.86 to 4.70, scene GPU from 23.82 to 13.40 and whole frame from 24.23 to 13.33. The sum excludes UI and presentation. Asynchronous GPU work and frame starts need not line up one for one. The 10,125 logical masked draws matched pose by pose. Total submitted triangles including replays rose from 938.64 to 946.02 million. [Baseline](../../../logs/pre_editor/unified-showcase/stage3a/control/day/results.json) · [Candidate](../../../logs/pre_editor/unified-showcase/stage3a/final/day/results.json) · [Tree view](../../../logs/pre_editor/unified-showcase/stage3a/final/day/view-9.png)
- The [earlier motion study](SHOWCASE_FRAME_PACING_AND_MOTION.md) reported 72.63 FPS, P95 22.95 and P99 26.31 with a masked peak of 18.30. The new controls reproduce the expensive camera region. Clock, temperature and the number of live frames per angle vary. The repeated-pose evidence carries more weight for attributing the improvement.

## Why this implementation

The existing baked receiver already split coverage from lighting. [Three ordinary unbaked tree draws](../../../logs/pre_editor/unified-showcase/stage3a/alpha/day/draws.csv), each with 22,555 triangles, bypassed that split. The [pre-implementation audit](ARCHITECTURE_PLAN.md#material-audit-before-3a-and-work-reserved-for-3d) identified different alpha sampling frequencies and derivative requirements. Simply copying the baked sampling pattern would change coverage.

| Day experiment | Mean masked GPU in the tree views | Decision |
| --- | ---: | --- |
| [Baked coverage only](../../../logs/pre_editor/unified-showcase/stage3a/trial/day/results.json) | 15.76 → 15.48 or 15.53 | Direct foliage still dominated. |
| [Depth offset or stencil](../../../logs/pre_editor/unified-showcase/stage3a/depth/day/results.json) | 15.52 → 10.50 or 10.58 | Roughly 7.8 million direct fragment invocations remained. |
| [Primitive owners without replay alpha](../../../logs/pre_editor/unified-showcase/stage3a/winners/day/results.json) | 15.57 → 4.46 | Rejected. Five foliage captures changed by over 100,000 pixels each. |
| [Primitive owners with original alpha test](../../../logs/pre_editor/unified-showcase/stage3a/alpha/day/results.json) | 15.90 → 4.60 | Selected. All 12 paired Day images matched. The final build independently confirmed the gain. |

The [isolated fragment queries](../../../logs/pre_editor/unified-showcase/stage3a/alpha/day/queries.csv) count shader invocations, including coverage. They were taken on the paired implementation before final cleanup with `GL_FRAGMENT_SHADER_INVOCATIONS_ARB`. These are diagnostic counts, distinct from production pass timings. The historical 0.83 to 18.51 million range was computed from the [fastest and slowest tenths](../../../logs/pre_editor/unified-showcase/motion/detail/day/costs.json). Of 42 evenly spaced probes here, the four cheapest and four most expensive baseline positions averaged 0.82 and 22.67 million. Those same positions measured 0.31 and 18.47 million after the change.

| Mean invocations in 15 additional tree probes, millions | Control | Selected approach |
| --- | ---: | ---: |
| Full material and lighting paths, direct plus replay | 15.81 | 0.88 |
| Coverage record | 6.58 | 17.30 |
| Total | 22.39 | 18.19 |

The main gain comes from **94% fewer expensive invocations**. Counting all invocations gives a 19% reduction. The cheap pass still evaluates filtered alpha. Rasterizing the same foliage twice costs less here because hidden samples skip full lighting.

[Frame submission](../../../GEngine/src/Renderer/FrameSubmission.cpp) extends Stage 2A's [compact visibility recipe](../../../GEngine/src/Renderer/CompactVisibility.inl) and existing 4× owner attachment. The [coverage shader](../../../GEngine/include/GEngine/Assets/Shaders/compact_visibility.frag) preserves the forward pixel UV or, for baked sides, the four filtered sample UVs. Ordered LESS writes depth and the primitive owner for covered samples. [Read-only EQUAL replay](../../../GEngine/src/Renderer/SceneRenderResources.cpp) uses early tests and verifies each owner to resolve ties. It retains the original alpha test, derivative context, material, shadow and lighting code. No additional render target, history or material reconstruction pass is required.

Front-to-back reordering risks changing coplanar winners and cannot resolve overdraw inside a tree draw. Existing conservative bounds and opaque depth rejection stay active. Completely culling partly visible trees or trusting prior-frame occlusion would risk holes during motion. The [decision record](ARCHITECTURE_DECISIONS.md#stage-3a-selection) details admission and fallbacks. An early [build error](../../../logs/pre_editor/unified-showcase/stage3a/Resources1/resources.log) in the shader recipe binding was corrected before testing.

## Other scenes and memory

The same 10-second Release motion test ran in all five scenes. Times below are whole Editor frame intervals. Memory is sampled board usage across the whole run, in MiB.

| Scene | FPS | P95 | P99 | Worst | Peak used | Minimum free |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Bistro Day | 76.64 → 83.18 | 21.78 → 15.84 | 24.87 → 18.11 | 25.67 → 19.60 | 5729 → 5692 | 2289 → 2326 |
| Sponza | 106.66 → 110.24 | 11.08 → 11.07 | 11.87 → 11.93 | 20.69 → 17.57 | 5879 → 5877 | 2139 → 2141 |
| Bistro Night | 34.07 → 34.27 | 33.25 → 33.21 | 34.19 → 34.12 | 35.12 → 34.88 | 6856 → 6852 | 1162 → 1166 |
| Sun Temple | 77.05 → 78.57 | 14.89 → 14.68 | 15.62 → 15.38 | 19.76 → 17.32 | 3942 → 3944 | 4076 → 4074 |
| Warehouse | 234.88 → 249.92 | 6.66 → 6.50 | 7.10 → 7.02 | 8.66 → 8.06 | 1600 → 1601 | 6418 → 6417 |

No material slowdown appeared on the live comparison routes. The short 125-pose checks showed some tail variation. Sun Temple P99 rose from 15.78 to 16.58 and Warehouse from 6.32 to 6.84. Their mean scene GPU times changed by +0.03 and −0.01 respectively. A Warehouse repeat also showed a higher frame P99, 5.91 to 6.61, with no masked groups. These small runs cannot establish a universal frame-time bound.

Night retained [VDC3 and 32 probes](../../../logs/pre_editor/unified-showcase/stage3a/release/night/GEngine.log). Its stationary café measured 30.46 → 30.43 FPS and 10 of 341 candidate motion intervals exceeded 33.33 ms. The prior 28.58 FPS café result, lighting budget and final qualification stay open. Day's worst replay interval moved to 8.96 s with 3.76 ms masked. Other remaining slow poses at 2.32–2.44 s spent about 10 ms opaque plus 1.73–3.09 ms on directional shadows.

The RTX 3070 Laptop has 8 GiB of VRAM and ran driver 610.88. Day averaged 1396 → 1424 MHz in live motion and 1399 → 1378 MHz in the replay. All ten timed Release runs exited cleanly with zero allocation refusals and zero managed bytes live at exit. Board memory was sampled about every 50 ms. The 1,024 MiB reserve, admission margins and existing pressure response remain in force. No forced exhaustion or independent qualification of every AA mode was performed. The 20 GiB system-drive floor held.

## Lighting, coverage and motion

The [cross-stage quality requirements](ARCHITECTURE_PLAN.md#mandatory-lighting-and-view-consistency-in-3a-3b-3c-3d-and-4) apply at every stage through integrated qualification. At each scene's fixed exposure, the [surface check](../../../logs/pre_editor/unified-showcase/stage3a/surfaces.py) reconstructed 26 world points from the initial view-projection matrix and picking depth. It reprojected them through rotation, translation and return, rejecting off-screen or occluded samples with a normalized depth discrepancy above 0.006. All **200 accepted observations** had identical coordinates, depth checks and 11×11 mean RGB values between builds. The table gives representative ranges of weighted display code values on a 0–255 scale.

| Scene and native view | Exposure setting | Example surface | Range | Exact RGBA pairs | Pixels changed on return, each build |
| --- | ---: | --- | ---: | ---: | ---: |
| [Bistro Day](../../../logs/pre_editor/unified-showcase/stage3a/final/day/view-0.png) | 0.5 | [Paving](../../../logs/pre_editor/unified-showcase/stage3a/final/day/samples.json) | 180.90–182.17 | 12/12 | 12 |
| [Bistro Night](../../../logs/pre_editor/unified-showcase/stage3a/final/night/view-0.png) | 8 | [Door](../../../logs/pre_editor/unified-showcase/stage3a/final/night/samples.json) | 31.33–31.59 | 9/9 | 0 |
| [Sponza](../../../logs/pre_editor/unified-showcase/stage3a/final/sponza/view-0.png) | 1.75 | [Wall](../../../logs/pre_editor/unified-showcase/stage3a/final/sponza/samples.json) | 23.10–23.18 | 9/9 | 0 |
| [Sun Temple](../../../logs/pre_editor/unified-showcase/stage3a/final/temple/view-0.png) | 0 | [Wall](../../../logs/pre_editor/unified-showcase/stage3a/final/temple/samples.json) | 31.37–31.60 | 9/9 | 56 |
| [Warehouse](../../../logs/pre_editor/unified-showcase/stage3a/final/warehouse/view-4.png) | 0 | [Container](../../../logs/pre_editor/unified-showcase/stage3a/final/warehouse/samples.json) | 85.86–86.20 | 2/9, repeat 9/9 | 22 |

All 48 original pose pairs matched camera matrices and picking depth. [Warehouse repeats](../../../logs/pre_editor/unified-showcase/stage3a/warehouse-repeat.json) investigated localized differences on a lamp edge and crate. Initially 0–100 of 2,073,600 pixels differed per view. The largest channel difference of 137 also appeared between two control runs. Both repeated runs matched each other at all nine poses. Warehouse recorded zero masked groups. Small run-to-run differences remain observable. The return column counts RGB differences within each run between first and last shots. Maximum return differences were 12, 16 and 18 codes in Day, Temple and Warehouse respectively. The return matrices and picking depths matched exactly.

The controls and candidate show the same response on Day foliage, pavement and scooter, Night glazing and the temple floor. Glazing varied from 18.91 to 22.49 and returned to 19.33, consistent with a changing reflection and pixel footprint. Preserving that variation matters. No new coherent shadow boundary, light leak, seam, bright strip, probe change, foliage loss or change in surface lighting was apparent at the checked views. These resolved images cannot isolate diffuse, indirect, specular and shadow terms. Picking depth is single-sample. Sparse checks cannot rule out transient flicker between captures or certify every cascade, cache or planar transition.

## Material findings reserved for Stage 3D

The alpha experiment exposed sensitivity to the order of the forward discard and implicit texture derivatives. Preserve that test when changing normals, roughness filtering or UV offsets. Mask coverage, packed scalar data and emissive gradients have different semantics. The [pavement view](../../../logs/pre_editor/unified-showcase/stage3a/final/day/view-4.png) supplies a reference for joint depth, grazing highlights and physical texture scale. Verify normal and bump conventions, microdetail, roughness and specular stability in motion on architectural surfaces. The [material audit and reading list](ARCHITECTURE_PLAN.md#material-audit-before-3a-and-work-reserved-for-3d) specify how to assess adaptive parallax occlusion mapping and selective displacement against visible errors, shadow agreement and measured cost. No relief or BRDF changes were made.

## Local delivery and preservation

- The [entry snapshot](../../../logs/pre_editor/unified-showcase/stage3a/entry.json) binds the [accepted FramePacing identity](STAGE_2C_UNIFIED_SHOWCASE_RELEASE_01.json) and [Owner decision](../active/STAGE_2C_UNIFIED_SHOWCASE_OWNER_ACCEPTANCE_01.json). The [Release x64 executable](../../../runtime/UnifiedShowcase/Stage3A/Release/GEngineEditor/GEngineEditor.exe) is a separate local link using the accepted host, the two rebuilt renderer units and [verified package](../../../runtime/UnifiedShowcase/Stage3A/build.json). Its SHA-256 is `33212efa07369e2ed04774a550ad30444b4887715da3f6d9734546183ea909bd`. Of 74 packaged shaders, only `compact_visibility.frag` has new bytes. The other shader changes are generated by the compiled C++ recipe.
- The launcher now selects `--stage3a` and Bistro Day in the existing project. `tools/showcase_review/review.py --pacing` retains the Stage 2C path. Motion tests used a separate uncapped profile with VSync off. The [live Editor](../../../logs/pre_editor/unified-showcase/open-20261219-161510/editor.png) retained the saved 60 FPS limiter and [confirmed](../../../logs/pre_editor/unified-showcase/open-20261219-161510/confirmed.json) zero refusals. Native 1920 × 1080, 4× MSAA, other AA options, Full detail, 16× AF, High shadows, pacing, probe and planar logic remain in place.
- The four inactive scene thumbnails still show **Stale** in the [Day session](../../../logs/pre_editor/unified-showcase/open-20261219-161510/opening.csv). Each refreshed when opened. Their [cached shader revisions](../../../logs/pre_editor/unified-showcase/stage3a/thumbnail-revisions.json) differ from Day's. The Editor retains the image and marks it stale on a [recipe mismatch](../../../GEngineEditor/src/ThumbnailDiskCache.h). The live render and cached preview have separate lifetimes. Cache validation remains unchanged.
- No rebake, shared immutable asset edits, external SSD writes, destructive cleanup, remote publication or Phase 43 approval. The original six-pass reference, prior recovery artifacts and unpublished source history remain available. Owner manual inspection is pending. Work stops at Stage 3A.
