# Phase 36 · Per-viewport Render Resolution

**The integrated ordinary Editor is available for Owner inspection.** Open a scene viewport’s **Options → Render Resolution**. Match Viewport uses the physical panel dimensions by default. Render Scale offers 50%, 75%, 100%, 125%, 150% and 200%. Fixed Resolution offers 720p, 1080p, 1440p and 2160p. Custom Resolution applies width and height together. Effective Render Resolution reads the allocated scene target. [Editor contract](EDITOR_UX_DESIGN_CONTRACT.md) · [Actual menu](../../logs/pre_editor/phase-36/render-resolution-01/workspace/menu.png)

| Ordinary delivery | Identity or result |
| --- | --- |
| Release x64 Editor | `C:/dev/GEngine-pre-editor/bin/Release/GEngineEditor/GEngineEditor.exe` |
| Release SHA-256 | `535d64bc7beeebe4fbb31920a35b29362090f7397c87090b9ee2d3a2bede9cba` |
| Final Release build, GEngineEditor and RigidBodySimulation | 0 warnings, 0 errors |
| Final Debug build, same targets | 290 external C4996 warnings, 0 actionable first-party warnings, 0 errors |
| Shared BaseApp compatibility | Release RBS opened the Jolt distance-chain scene, responded to close and exited 0 |

The Debug diagnostics originate in MSVC’s STL4043 deprecation of checked iterators instantiated by the bundled spdlog/fmt headers. The broader initial Debug build reported 696 instances of the same warning. Both Debug logs and the intermediate Release builds are retained. [Final Release build](../../logs/pre_editor/phase-36/render-resolution-01/release-final.log) · [Final Debug build](../../logs/pre_editor/phase-36/render-resolution-01/debug-final.log) · [RBS smoke](../../logs/pre_editor/phase-36/render-resolution-01/rbs-compatibility/smoke.json) · [Binary and source identities](../../logs/pre_editor/phase-36/render-resolution-01/delivery.json)

## What changed

Each open viewport stores its resolution choice in the existing Editor workspace file alongside its camera. Version 1 preferences open in Match Viewport. Version 2 retains each panel’s mode, scale, fixed preset and custom dimensions. A restored hidden panel keeps its preference until it can allocate. The ordinary test opened a version 1 workspace and reopened two different version 2 settings after a process restart. [Viewport preferences and menu](../../GEngineEditor/src/SceneViewportWorkspace.inl) · [Saved preferences](../../logs/pre_editor/phase-36/render-resolution-01/workspace/scene-views.txt)

One centered image rectangle maps logical pointer coordinates onto physical render pixels. The camera projection uses the allocated pixel aspect. Picking, marquee, placement, selection outlines and Transform Gizmos consume the fitted image geometry. Moving the image invalidates picking for that view. Scale rounds each physical axis to its nearest pixel. In fixed mode a panel resize changes the display rectangle and leaves the framebuffer pair in place. [Resolution choices and image fitting](../../GEngineEditor/src/SceneViewport.inl) · [Editor image, camera and input integration](../../GEngineEditor/src/ProjectEditorHost.cpp)

Target replacement runs on the graphics owner. It prepares picking storage, then admits the scene and resolve attachments through the existing transactional render target. A failed request retains the previous allocation and committed preference. Admission checks the engine’s 8192-pixel edge limit, the actual framebuffer capabilities, a **3 GiB shared logical viewport replacement budget**, and available device memory when the driver exposes it. This budget includes resident view targets, reported selection scratch and the temporary replacement allocation. A global MSAA edit also checks the temporary cost across the allocated views. The 3 GiB limit is an implementation choice for viewport storage. Shader, texture and shadow ownership continue under their existing budgets. [Admission and rollback](../../GEngineEditor/src/SceneViewportWorkspace.inl) · [Primary viewport declaration](../../GEngineEditor/src/ProjectEditorHost.h) · [BaseApp size interface](../../GEngine/include/GEngine/Core/BaseApp.h) · [BaseApp size implementation](../../GEngine/src/Core/BaseApp.cpp)

## Ordinary Editor checks

| Check | Observed result |
| --- | --- |
| Match and scale | A 1451 × 674 panel rendered at 1451 × 674 in Match mode and 1088 × 506 at 75%. [Scale menu and readback](../../logs/pre_editor/phase-36/render-resolution-01/workspace/fixed-options.png) |
| Picking and bars | At fixed 1280 × 720, a click selected and outlined **Container D2 / 1**. Clicking the pillarbox kept it selected. A square custom view displayed 44 individually selected entities after a marquee. [Pick](../../logs/pre_editor/phase-36/render-resolution-01/workspace/picking.png) · [Bar click](../../logs/pre_editor/phase-36/render-resolution-01/workspace/bar-click.png) · [Marquee](../../logs/pre_editor/phase-36/render-resolution-01/workspace/square-marquee.png) |
| Apply and failure recovery | Editing both fields left the existing allocation in place until Apply. On the final Editor, applying 8192 × 8192 at 16× MSAA displayed the budget error and retained 960 × 960. Subsequent picking and transforms worked. [Unapplied fields](../../logs/pre_editor/phase-36/render-resolution-01/workspace/unapplied.png) · [Final Editor rejection](../../logs/pre_editor/phase-36/render-resolution-01/reopen/allocation-refused.png) |
| Independent views and persistence | A 960 × 960 perspective view and a 1920 × 1080 orthographic view reopened together. Selecting 3840 × 2160 for the second view left the first at 960 × 960. [Reopened workspace](../../logs/pre_editor/phase-36/render-resolution-01/reopen/restored.png) · [4K readback](../../logs/pre_editor/phase-36/render-resolution-01/reopen/4k-allocation.png) |
| Fixed target reuse | Across a splitter drag, the 1080p scene/resolve/picking identities stayed **56 / 57 / 55**. The final Editor’s 4K identities stayed **49 / 50 / 48** while the displayed image height changed from about 460 to 401 pixels. [4K before](../../logs/pre_editor/phase-36/render-resolution-01/reopen/4k-allocation.png) · [4K after](../../logs/pre_editor/phase-36/render-resolution-01/reopen/4k-resized.png) |
| Gizmos and Undo | The move gizmo appeared on **Container C2 / 2** in the square view. A 1 m X move changed its position from −7.55 to −6.55 m. Undo restored −7.55 m. [Gizmo](../../logs/pre_editor/phase-36/render-resolution-01/reopen/transform-tool.png) · [Move](../../logs/pre_editor/phase-36/render-resolution-01/reopen/transformed.png) · [Undo](../../logs/pre_editor/phase-36/render-resolution-01/reopen/undo.png) |
| Scheduling and independent quality | At rest, Adaptive rendered one view and reused one. On Demand reused both. All Live rendered both with one scene preparation. Switching 16× → 8× → 16× MSAA retained both resolutions. Both UI sessions exited normally with the original Warehouse scene hash. [On Demand](../../logs/pre_editor/phase-36/render-resolution-01/reopen/on-demand.png) · [All Live](../../logs/pre_editor/phase-36/render-resolution-01/reopen/all-live.png) · [8×](../../logs/pre_editor/phase-36/render-resolution-01/reopen/samples-8.png) · [16×](../../logs/pre_editor/phase-36/render-resolution-01/reopen/samples-16.png) |

The first UI session used integration build `1733ab89…11012`. The final build added the shared MSAA budget check and wrapped the rejection message to keep the menu in place. The reopened-workspace results, 4K resize, budget refusal, transform, scheduling and MSAA checks above used the delivered executable. Live checks used the existing Warehouse fixture and the current display DPI. Other DPI configurations and a forced native driver allocation failure were outside this run. [Session identities, captures and measured bar extents](../../logs/pre_editor/phase-36/render-resolution-01/interaction-evidence.json)

## Default-resolution performance

One before/after pair used the same 274-entity Industrial Warehouse, camera, 1451 × 674 viewport, 16× MSAA, 16× AF, High shadows and uncapped ordinary Editor. The 2560 × 1440 internal and 3840 × 2160 external displays both ran at 60 Hz. All **865,480 reference scene pixels** matched exactly. The Inspector and toolbar are outside that comparison crop. [Entry image](../../logs/pre_editor/phase-36/render-resolution-01/default-entry/reference.png) · [Delivery image](../../logs/pre_editor/phase-36/render-resolution-01/default-delivery/reference.png)

| Workload | Build | FPS | Frame P95 / P99, ms | Opaque GPU P50 / P95 / P99, ms | Opaque CPU P95, ms | Present CPU P95, ms | Opaque draws |
| --- | --- | ---: | --- | --- | ---: | ---: | --- |
| Stationary | Entry | 133.84 | 14.030 / 14.069 | 4.104 / 4.360 / 4.514 | 0.668 | 0.051 | 70 |
| Stationary | Delivery | 134.28 | 14.027 / 14.058 | 4.146 / 4.417 / 4.588 | 0.632 | 0.050 | 70 |
| Camera motion | Entry | 133.86 | 14.026 / 15.180 | 4.413 / 4.775 / 5.002 | 0.366 | 11.334 | 70–72¹ |
| Camera motion | Delivery | 133.02 | 14.024 / 15.956 | 4.465 / 4.826 / 5.040 | 0.361 | 11.651 | 70–72¹ |

¹ Opaque draws show the median through maximum. Stationary shadow maps remained cached in both processes. First opaque CPU submission measured 416.816 ms at entry and 418.314 ms on delivery. The corresponding GPU timestamp intervals were 209.175 and 210.696 ms. Those timestamps span the submitted queue interval. [Raw sessions, sample coverage, power and timing percentiles](../../logs/pre_editor/phase-36/render-resolution-01/default-comparison.json)

Moving frame P99 increased by **0.776 ms**. Delivery ran hotter and at lower clocks. Stationary entry/delivery medians were 64/70 °C, 1613/1553 MHz and 85.7/85.6 W. Motion medians were 67/72.5 °C, 1545/1508 MHz and 89.4/88.4 W. Both temperature differences exceeded the established 3 °C hardware-admission window. Strict default-resolution and whole-frame performance parity remain **INCONCLUSIVE**. The two processes establish equivalent image output and draw work. [Hardware admission protocol](../../logs/pre_editor/phase-36/receiver-final-03/matched-plan.json) · [Observed board and pass data](../../logs/pre_editor/phase-36/render-resolution-01/default-comparison.json)

## Phase disposition

The Owner accepted the established warm opaque GPU results for stationary and moving Warehouse and stationary four-owner PCF. Supplementary moving four-owner PCF admitted two of three hardware pairs. The Profile/Complete receiver, constant filter tables, material bindings and single-pass adapter retain their recorded source identities. Both installed shader copies match SHA-256 `cec0118d07f0195b083813fb50ce26edd1e3d048b646c67a72fbd54e382f39be`. [Receiver evidence](PHASE_36_FINAL_RECEIVER_REVIEW.md) · [Verified inputs](../../logs/pre_editor/phase-36/render-resolution-01/delivery.json)

**Phase 36 remains unapproved.** Cold first-submission and first-presentation parity, four-owner PCF CPU tails and whole-frame repeatability remain open. Historical Phase 35 strict single-view and whole-frame findings and OD-11 remain **INCONCLUSIVE**. Formal performance qualification remains **SUSPENDED**. The Owner’s sequencing decision authorized the controls while retaining these gates. [Historical disposition](../../logs/pre_editor/phase-36/receiver-final-03/disposition.json)

## Owner inspection

1. Launch the ordinary Release Editor and open Industrial Warehouse in `C:/dev/GEngine-LocalProjects/RenderingShowcase/RenderingShowcase.geproject`. Under **Options → Render Resolution**, try 75% and then fixed 1280 × 720. Check the effective dimensions, click a container and click the adjacent bar.
2. Choose **View → Viewport Layout → Two Views**. Set one viewport to custom 960 × 960 with **Apply** and the other to fixed 1920 × 1080. Drag the divider and inspect the image proportions. **Diagnostics → Scene Viewports** shows the allocated sizes. Hover each view’s size to see its framebuffer identities.
3. Close and reopen the Editor to inspect the restored settings. Select **Match Viewport** in each panel to return to native resolution.
