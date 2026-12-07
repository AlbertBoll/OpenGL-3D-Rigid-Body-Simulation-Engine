# Post-Phase-41 Editor UX follow-up

**Ready for renewed Owner inspection.** The ordinary Release x64 Editor has SHA-256 `4b035ab462494f6d2a651093ee81ed5271f73a5edbe81c79f4a83b98c05d7ebb`. The Release Editor target built with zero warnings and zero errors. The comparison binary is the previous responsiveness handoff, `6e286ec706abd15ab0a127a682607962569eae58ffbd0852f71c8cfc2cf3a41c`. [Release Editor](../../bin/Release/GEngineEditor/GEngineEditor.exe) · [Design contract](EDITOR_UX_DESIGN_CONTRACT.md) · [Measurements, artifacts and source identities](post_phase_41_editor_ux/owner_followup/evidence.json)

## Owner inspection

1. Open RenderingShowcase from Recent Projects or its project descriptor. World Settings identifies **Work Lamp**. Open **Environment Asset** immediately and choose Night Bridge. To see its sky or lighting, choose **Skybox** or enable **IBL**. Switch to Studio Small 03 and orbit while it prepares. Discard these test edits when leaving if you want to keep Work Lamp as authored.
2. Choose **Simulation** in the middle of the scene image. Press Start, Pause, Resume, Stop and Reset. Choose **Edit** in the same selector to resume authoring. Toggle the four-square **Construction grid** button beside Maximize. Camera, Snapping and Gizmos each open separately.
3. Search Content Browser for **Environment Showcase** and double-click the scene of that exact name. Its World Settings should show **Venice Sunset** and its preview. A fresh project open still selects its configured Work Lamp scene. [Actual authored scene](post_phase_41_editor_ux/owner_followup/authored-scene.jpg)

## Startup and transport

The actual project descriptor and the Owner’s saved camera record both name Work Lamp. It contains eleven authored entities, a gradient background, disabled IBL and no environment assignment. The previous picker could show only **None** and empty section headings while the browser indexed 6,056 descriptors. The scene and its assigned assets now take opening priority. The existing worker validates the standard environment folder at the start of inventory and publishes those choices with the first catalog section. World Settings displays the active scene name and uses a saved assignment’s admitted descriptor immediately. All four project HDR environments were available on the first inspected dropdown after startup. Unassigned scenes retain their authored state. The project descriptor, 24 scenes and four environment descriptors matched their pre-run hashes after the checks. [Inspected startup](post_phase_41_editor_ux/owner_followup/startup-before.jpg) · [Corrected startup](post_phase_41_editor_ux/owner_followup/startup-choices.jpg)

The centered selector uses the same simulation state as the application menu and other scene viewports. Selecting Simulation arms it. Pause holds the current pose, Resume continues, Stop leaves it ready in Simulation and Reset calls the working-pose reset. Edit pauses and returns to authoring. These controls and the grid were exercised with native input. The toolbar audit found Construction Grid was the sole action behind Settings at normal widths. Camera and projection, coordinate and pivot modes, snapping and placement, and the supported transform, light, camera, bounds and collider visualizations have their own existing controls. Compact overflow contains the actions that no longer fit. Inspection lighting remains available through View and Preferences. [Transport sequence](post_phase_41_editor_ux/owner_followup/transport.jpg) · [Grid on](post_phase_41_editor_ux/owner_followup/grid-on.jpg) · [Grid off](post_phase_41_editor_ux/owner_followup/grid-off.jpg) · [Camera](post_phase_41_editor_ux/owner_followup/camera.jpg) · [Snapping](post_phase_41_editor_ux/owner_followup/snapping.jpg) · [Gizmos](post_phase_41_editor_ux/owner_followup/gizmos.jpg)

## Selection to visible environment

| RenderingShowcase action | Inspected Release | Corrected Release |
| --- | ---: | ---: |
| First Night Bridge, source bake | 2,989.10 ms | 1,166.28 ms |
| First Studio Small 03, source bake | 2,758.85 ms | 1,022.40 ms |
| Night Bridge after restart, verified derived product | 1,520.17 ms | 819.39 ms |
| Night Bridge again in the same scene | 114.81 ms | 114.17 ms |

Each number runs from mouse release on the real menu row to a change in the composited scene image. One sample per case used the same RTX 3070 Laptop GPU, 1920 × 1080 Editor client, Work Lamp camera, Match Viewport setting, quality, HDR, MSAA, Bloom and Owner presentation settings. Skybox and IBL were enabled temporarily in both arms. Twelve initial and final scene pixel samples matched across binaries for each case. The largest sampling interval was 36 ms. An additional corrected restart with the original higher-resolution docking file measured 736.11 ms. The table uses the saved restart layout with matching scene pixels. The resident results fall within that observation interval of each other. [Night Bridge](post_phase_41_editor_ux/owner_followup/night-bridge.jpg) · [Studio Small 03](post_phase_41_editor_ux/owner_followup/studio-small.jpg)

On cold Night Bridge the first worker queue wait measured 0 ms before and 0 ms after. Source preparation took 123 and 114 ms. The old two-slot transfer ring and many small, fenced GPU batches spread the work across presentation frames. Panorama upload went from 1067 to 280 ms. Sky conversion went from 416 to 117 ms. Prefiltering through registration went from 645 to 247 ms. The restore upload went from 1100 to 499 ms. Both disk runs verified the original source and derived product. Same-session reselection initiated zero new environment jobs.

The corrected path admits up to four 512 KiB transfer slots, with the smaller ring available under pressure. It groups adjacent rows of the original shader work, yields on pending GPU work or the cooperative CPU budget, and publishes after the required completion fence. The requested name and Preparing status appear while the previous valid generation is displayed. On a separate cold Sunny Country Road choice, the first orbit started 128 ms after release and the first detected scene motion followed 89 ms later. Replacement registration came at 1968 ms. Pan and wheel zoom also changed the view. [Selection during the first orbit](post_phase_41_editor_ux/owner_followup/selection-pending.jpg)

Opening an authored scene had an additional wait for derived-cache export. A private saved-scene thumbnail could also bake its lighting and release it before the explicit scene open. Completed HDR generations now use the existing bounded project cache and an independently retained registry lease. Scene opening verifies source and recipe compatibility before reuse and can publish as soon as its complete sky and lighting are ready. Environment cards retry temporary queue-capacity refusals. In the final search-and-open sequence, the scene card baked Venice once. Opening the 28-entity Environment Showcase then reused it, displayed its saved assignment and published its preview BMP. From confirming the scene switch to its first presented frame took 534 ms. [Visible result](post_phase_41_editor_ux/owner_followup/authored-scene.jpg)

## Scope and limits

Eight of the twenty-two admitted production files changed in this follow-up.

| Owner | Changed files |
| --- | --- |
| Scene workspace, opening and shared transport | `GEngineEditor/src/ProjectEditorHost.cpp`, `GEngineEditor/src/ProjectEditorHost.h` |
| Inventory, World Settings and scene admission | `GEngineEditor/src/ProjectAssetBrowser.cpp`, `GEngineEditor/src/AssetImport.inl` |
| Environment handoff and preview-card scheduling | `GEngineEditor/src/EnvironmentStudio.inl`, `GEngineEditor/src/ThumbnailService.cpp` |
| Bounded GPU preparation and scene-generation invalidation | `GEngine/src/Renderer/EnvironmentProcessing.cpp`, `GEngine/src/Project/SceneDocumentResources.cpp` |

The cold measurements include a full-quality bake. A cold generation retained from a thumbnail may be memory-only until an explicit bake saves it. The full inventory still completes in the background. Source-file OS caching was uncontrolled. The longest observed presentation interval during the two stationary cold selections was 27.2 ms before and 43.0 ms after. A repeat cold Night Bridge selection with the same final executable took 1,165 ms and its longest interval was 41.6 ms. A cold switch can still miss the historical frame-time objective. These are short, capped interaction samples. Both reviewed processes reported zero GPU admission refusals and zero live charged GPU bytes at exit. Historical frame-time failures, expensive cold scene-card hitches, Phase 40 and 41 exceptions, and Phase 43 carry-forward findings retain their recorded dispositions. [Prior inspection and performance record](POST_PHASE_41_EDITOR_UX_RESPONSIVENESS_REVIEW.md)

The checkpoint remains at its reviewed, unpublished stage. Integrated visual, functional and performance acceptance belongs to the Owner.
