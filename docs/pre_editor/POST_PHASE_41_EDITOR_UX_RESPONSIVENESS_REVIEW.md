# Post-Phase-41 Editor responsiveness review

**One integrated Owner visual, functional and performance decision is pending.** The ordinary Release x64 Editor has SHA-256 `6e286ec706abd15ab0a127a682607962569eae58ffbd0852f71c8cfc2cf3a41c`. MSBuild completed the Editor target with zero warnings and zero errors. The Owner-inspected comparison has SHA-256 `a87b456196189f5347d6fe31ea87d88c653884769bd43da62f0f2541544994e8`. The checkpoint is unpublished. [Release Editor](../../bin/Release/GEngineEditor/GEngineEditor.exe) · [Design contract](EDITOR_UX_DESIGN_CONTRACT.md) · [Evidence, source hashes and raw-run identities](post_phase_41_editor_ux/responsiveness/evidence.json)

## What to inspect

1. Open a project in the reviewed Editor. A customized layout opens as saved. To adopt the new default, choose **Edit → Reset Layout**. Close World Settings, reopen it from **View**, select Performance Profiler and use **Collapse bottom tools** and **Show bottom tools** on the bottom left. Restart with the tools collapsed to check persistence.
2. In the image's upper-right group, open the magnet for **Snapping and placement** and the three-axis icon for **Gizmos**. Toggle **Camera icons**, dismiss with Escape and try an orbit between groups. Use the separate camera selector for projection. Resize the center to try the compact controls.
3. In the disposable Bloom References scene, turn on **Skybox visibility** and **Enable IBL**. Select **Night Bridge**, begin navigating immediately, then select **Source** and return to Night Bridge. For the dedicated studio, search for **Studio Small 03** in Content Browser and double-click its card. For the larger browsing case, open **Sponza Day** in RenderingShowcase and scroll the **Scenes** folder. Include any visible pauses in the integrated decision. [Disposable environment project](../../runtime/tmp/post41ux/response/env/Bloom%20References.geproject) · [Sponza review project](../../runtime/tmp/post41ux/response/large/RenderingShowcase.geproject)

## Workspace and overlays

| Reference | Ordinary Release observation |
| --- | --- |
| D · default layout | The Owner's saved 90% profile split the remaining workspace horizontally before creating the right-hand pane. Content Browser consequently extended under World Settings. Opening a copy reproduced that arrangement. Resetting it produced full-height left and right columns, with Content Browser, Performance Profiler and Diagnostics in one central group. In the 1920-wide restored profile the three widths were 345, 1149 and 422 physical pixels. The center split measured 764/241 and the left split 401/604. [Saved layout](post_phase_41_editor_ux/responsiveness/saved-layout.jpg) · [Reset at 1920 × 1080](post_phase_41_editor_ux/responsiveness/reset-1920.jpg) · [Reset at 2560 × 1440](post_phase_41_editor_ux/responsiveness/reset-2560.jpg) |
| E · World Settings | The right column retains its independent vertical scroll and shared form controls. Narrow layouts stack labels, including the environment controls. At a 905-pixel client width, the dock shortens tab titles and the longest World Settings subgroup heading runs past the right edge. The project supplies the actual settings, scene lighting and available components. [Normal](post_phase_41_editor_ux/responsiveness/environment-source.jpg) · [Narrow](post_phase_41_editor_ux/responsiveness/narrow.jpg) |
| F · released space | Closing World Settings expanded the two central panes to the right. Collapsing bottom tools enlarged the central Viewport. Reopening the Editor preserved the collapsed state. Restoring tools returned the selected tab, including Performance Profiler when selected. A fixed 16:9 render target can letterbox in its enlarged dock. [World Settings closed](post_phase_41_editor_ux/responsiveness/world-hidden.jpg) · [Bottom collapsed](post_phase_41_editor_ux/responsiveness/bottom-collapsed.jpg) · [Bottom restored](post_phase_41_editor_ux/responsiveness/bottom-restored.jpg) |
| G · in-image tools | Transform, globally centered simulation and configuration remain anchored to the fitted image. Camera/projection, the magnet, Gizmos, other settings and maximize have distinct actions. Each popup takes its width from the application client. At this monitor's 150% DPI, 304 logical pixels produce about 456 physical pixels. Both menus extend over the neighboring dock. I toggled camera icons off and on in the image and reopened Snapping to verify the changed translation toggle. [Inspected build](post_phase_41_editor_ux/responsiveness/inspected-workspace.jpg) · [Current overlay](post_phase_41_editor_ux/responsiveness/overlay.png) · [Gizmos](post_phase_41_editor_ux/responsiveness/gizmos.png) · [Snapping](post_phase_41_editor_ux/responsiveness/snapping.png) |

The seven private references and their README were inspected locally. A and B informed the floating groups and workspace density. C records the earlier Editor. The native camera labels, frame-time readout, signed axes and true scene lighting account for visible differences from the mockups. The earlier review retains the actual checks for the eleven UI scales, embedded settings, object and world ownership, T/R/S, first-character entry, multiple viewports, simulation and Undo. The current run re-exercised the changed controls, camera, docking, disk restoration and studio navigation. [Earlier functional evidence](POST_PHASE_41_EDITOR_UX_CORRECTIONS_REVIEW.md)

## Selecting and opening environments

| Action in the ordinary Editor | Phase 41 source build | Owner-inspected | Corrected |
| --- | ---: | ---: | ---: |
| Select cold Night Bridge and see it in the scene | 4630 ms | 4805 ms | **726 ms** |
| Switch back to resident Source | 14 ms | 20 ms | **21 ms** |
| Switch again to resident Night Bridge | 16 ms | 20 ms | **15 ms** |
| Select Night Bridge after restart with a valid derived cache | — | — | **445 ms** |
| Open Studio Small 03 and draw its panorama, cold / resident | — | — | **486 / 5.6 ms** |

Scene timing starts at physical mouse release on the asset selector and ends at the first observed change in twelve composited scene pixels with the camera held still. The largest sampling gap on the comparison runs was 38 ms. Studio timing starts at the second physical press of the double-click and ends at the first panorama draw. Its two opens registered one complete environment. Cold means the profile had no matching derived products. Windows file caching was available. An earlier 6413 ms inspected run coincided with compilation and a slower screen probe. The uncontended 4805 ms run supplies the inspected comparison. [Source visible](post_phase_41_editor_ux/responsiveness/environment-source.jpg) · [Night Bridge visible](post_phase_41_editor_ux/responsiveness/environment-night.jpg) · [Dedicated Environment Editor](post_phase_41_editor_ux/responsiveness/environment-editor.jpg)

Interactive preparation previously advanced one GPU operation per Editor frame and held complete lighting behind an optional cache export. Closing the asset studio could also discard a compatible published generation. The corrected path advances up to 32 small operations inside a cooperative 2 ms interval on the existing graphics owner. It yields on unfinished fences and binds the complete sky and IBL at the first opportunity after the required final fence. One optional background export can then populate the existing derived store. Scene and studio reuse compatible products through the bounded resident cache. An explicit choice supersedes an obsolete request. The previous complete environment stays visible through preparation or failure.

Night Bridge reached complete resource registration in **680 ms**. The worker queue wait was 0.02 ms. Reading, validating and decoding the 24.6 MB source took 146 ms. A separate warm file read took 15 ms. The render-context stages spent 177 ms uploading, 70 ms on cubemap conversion, 36 ms on sky mips, 15 ms on irradiance, 102 ms on specular prefiltering and 28 ms on BRDF integration. These wall intervals include time between frames. The raw trace also records allocation, program setup, panorama preview and publication.

After restart, the existing derived path spent 53 ms verifying the source and 126 ms checking cached products. A larger restore ring produced a 47.3 ms frame during development, also reproduced with screen sampling disabled. Two 512 KiB interactive transfer slots limited the longest measured restore frame to **8.7 ms** on the delivered binary. The cold-source run had a **31.8 ms** worst frame. The earlier, larger transfers restored in 342 ms overall. The smaller transfers exchanged some total latency for shorter frames. All final sampled processes exited with zero live logical GPU bytes. The environment run recorded zero GPU resource refusals.

The first eligible orbit began 127 ms after the selection. The camera moved visible scene pixels at 150 ms, before replacement registration at 680 ms. Captures also show the following pan and zoom. [Native actions, sampling and resource traces](post_phase_41_editor_ux/responsiveness/evidence.json)

## Seeing thumbnails

| Card and timing origin | Cold source | Verified disk restore | Resident revisit |
| --- | ---: | ---: | ---: |
| Saved HDR scene, visible demand to published pixels | 255 ms | 17 ms | 3.0–4.1 ms from folder press to native draw |
| Gloss dielectric, visible demand to published pixels | 18.4 ms | 9.1 ms | — |
| Matte dielectric, visible demand to published pixels | 32.6 ms | 17.3 ms | — |

The saved HDR scene's folder press to publication took 259 ms cold and 21 ms after restart. Restoration reused 12 dependency proofs and hashed one 14,569-byte file. Each material produced one source preparation on first visit, one verified disk hit after restart and one GPU publication per visit. The earlier path rehashed unchanged dependencies, and a verified visible scene miss waited behind unrelated cache probes. Visible cards now use the validated dependency signature cache and can proceed as soon as their own lookup completes. Scrolled-out work can retire, and resident cards remain available immediately. [Saved scene card](post_phase_41_editor_ux/responsiveness/scene-card.jpg) · [Material cards](post_phase_41_editor_ux/responsiveness/material-cards.jpg)

Fresh-project indexing had a separate cost. Searching for **Capacity Overflow 257** during a 6,056-descriptor first visit took **2.86 s** before batching. Its source preparation waited behind the full inventory. The same cold card took **344 ms** on the delivered build and appeared before indexing finished. Inventory validation now yields the existing worker after at most 64 descriptors. In these two runs total indexing time went from 3.85 s to 4.86 s as it shared time with visible work. Both runs processed all 6,056 entries. [Native actions, sampling and resource traces](post_phase_41_editor_ux/responsiveness/evidence.json)

## Uncapped interaction on Sponza Day

All three ordinary Release builds used the same scene bytes, camera gesture, target of 1920 × 1080 physical pixels, 1920 × 1080 client, 4× MSAA, HDR, high shadows, authored Bloom policy, disabled VSync and zero manual cap. The scene contains 156 entities and the project inventory contains 6,056 entries. The hardware was an RTX 3070 Laptop GPU with 8 GiB and driver 610.88. The Phase 41 comparator was built from the exact published source because its historical executable was unavailable. Its measured SHA-256 is `7f9fb25221306b10bd4a5aa909d1f2e5876708477b6333fa543b183646216d7b`. The historical and source-rebuilt executable identities are recorded separately. [Sponza browser](post_phase_41_editor_ux/responsiveness/sponza-browser.jpg) · [Per-frame intervals and UI CPU](post_phase_41_editor_ux/responsiveness/interactive.csv)

| Workload | Build | Frames | FPS | P95 ms | P99 ms | Worst ms | UI CPU mean ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Stationary | Phase 41 source build | 278 | 125.8 | 9.13 | 9.70 | 9.84 | 0.399 |
| Stationary | Owner-inspected | 295 | 134.1 | 8.30 | 8.86 | 22.80 | 0.551 |
| Stationary | Corrected | 299 | 135.6 | 8.08 | 8.76 | 24.59 | 0.568 |
| Orbit | Phase 41 source build | 471 | 119.0 | 9.98 | 10.56 | 11.17 | 0.484 |
| Orbit | Owner-inspected | 510 | 128.6 | 9.15 | 10.09 | 10.74 | 0.497 |
| Orbit | Corrected | 513 | 130.4 | 9.12 | 9.88 | 12.57 | 0.482 |
| Scroll and change folders | Phase 41 source build | 424 | 117.2 | 11.70 | 19.61 | 119.72 | 0.514 |
| Scroll and change folders | Owner-inspected | 462 | 127.5 | 9.70 | 18.33 | 113.01 | 0.458 |
| Scroll and change folders | Corrected | 491 | 137.1 | 8.20 | 9.06 | 11.09 | 0.455 |
| Open and dismiss Camera View | Phase 41 source build | 448 | 125.8 | 9.06 | 9.55 | 10.81 | 0.407 |
| Open and dismiss Camera View | Owner-inspected | 490 | 135.2 | 8.16 | 8.64 | 9.57 | 0.422 |
| Open and dismiss Camera View | Corrected | 490 | 137.5 | 8.13 | 8.57 | 9.04 | 0.416 |

The corrected scrolling runs measured **9.06 and 9.84 ms P99**, with worst frames of **11.09 and 27.65 ms**. Before scroll-aware scheduling, two development runs measured 34.64 and 21.32 ms P99 with 106.67 and 133.66 ms worst. The inspected build's repeat measured 20.45 ms P99 and 133.09 ms worst. The observation windows exclude project opening. The final Sponza profiles reused existing geometry texture mips and started with empty metadata and thumbnail caches.

Two duration-only attribution runs isolated a repeated browser stall. Submitting the **Capacity Overflow 257** cold thumbnail took 125.66 ms on the graphics thread. During wheel or scrollbar movement the Editor now continues to restore verified pixels and defers cold scene-card generation until the list has been stationary for 400 ms. The expensive card moved out of view in both final scroll runs and required zero cold submissions there. Explicit asset opens still start immediately.

A stationary search after indexing kept that same card visible. Its first publication took **351 ms**, including a **114.1 ms** worst frame. During fresh indexing its worst frame was **109.3 ms**. This hitch remains possible on first visit to an expensive saved scene. Its existing private thumbnail renderer submits one complete scene on the owning context. Splitting that draw would require a separate renderer change. [Native actions, sampling and resource traces](post_phase_41_editor_ux/responsiveness/evidence.json)

The one-GPU comparison covers short workloads. The ordinary Sponza camera, browser, popup and stationary samples met the 60 FPS, P95 ≤ 16.67 ms and P99 ≤ 20 ms objectives. The cold 257-light card missed the P99 objective. General performance qualification remains open. Phase 41 recorded 15 of 84 relative crossings, 34 absolute misses and the failed Bistro Interior crossover. D0 repeatability and OD-11 attribution remain inconclusive. The earlier capped Work Lamp misses and Phase 40 exceptions retain their original evidence. Phase 43 carries integrated performance convergence, visual realism, adaptive high-resolution thumbnails and final material presentation. [Phase 41 disposition](../../logs/pre_editor/phase-41/publication-01/owner-acceptance.json) · [Earlier capped sample](POST_PHASE_41_EDITOR_UX_CORRECTIONS_REVIEW.md)

## Named production ownership

| Responsibility | Directory and files |
| --- | --- |
| Shared theme, metrics, icons, widgets, default docking and popup presentation | `GEngineEditorCore/include/GEngineEditorCore/` · `EditorDesign.h`, `EditorWidgets.h`. `GEngineEditorCore/src/` · `EditorDesign.cpp`, `EditorPanels.cpp`. |
| Scene host, stored layout, panel visibility, properties, image overlay and input | `GEngineEditor/src/` · `ProjectEditorHost.cpp`, `ProjectEditorHost.h`, `SceneViewport.inl`, `SceneViewportWorkspace.inl`. |
| Asset browser and existing workspaces | `GEngineEditor/src/` · `ProjectAssetBrowser.cpp`, `AssetImport.inl`, `EnvironmentStudio.inl`, `EnvironmentWorkspace.inl`, `MaterialWorkspace.inl`, `ModelWorkspace.inl`, `StudioSettings.inl`. |
| Card scheduling, dependency validation, GPU publication and environment priority | `GEngineEditor/src/` · `ThumbnailService.cpp`, `ThumbnailService.h`, `ThumbnailPreparation.h`. |
| Scene history and compatible resident resources | `GEngine/include/GEngine/Project/SceneDocument.h` and `GEngine/src/Project/SceneDocumentResources.cpp`. |
| Complete environment generation, restore staging and optional export | `GEngine/src/Renderer/` · `EnvironmentProcessing.cpp`, `EnvironmentProcessing.h`. |

The production scope grew from nineteen to twenty-two paths. The processor header and implementation expose the fence-complete lighting milestone and size the existing restore ring. The thumbnail preparation header applies the existing validated signature lookup to ordinary cards. The evidence index identifies the precise source bytes. Phase 41 predecessor `27b7895f7c4651851fa212c0be43d3766d51e84b`, its annotated tag, remote references and publication receipt were verified. Publication requires the Owner's decision and a fresh full predecessor-seeded disposable-index preflight of the approved bytes. [Source identities](post_phase_41_editor_ux/responsiveness/evidence.json) · [Predecessor publication](../../logs/pre_editor/phase-41/publication-01/publication-receipt.json)
