# Phase 35 Pilot Camera viewport layout

**READY_FOR_OWNER_REVIEW** for the Pilot Camera correction.

Selecting **Review Camera** in Pokémon Gallery added a taller button after the placement tools. Starting the pilot added a second row for Commit and Cancel. ImGui deducted both from the scene image. In the previous Release Editor its visible height fell from 673 to 670 pixels on selection, then to 616 while piloting. [Before selection](../../runtime/save/phase35/pilot-layout-review/before-single-empty.png) · [Before, while piloting](../../runtime/save/phase35/pilot-layout-review/before-single-piloting.png)

The wide toolbar now reserves 102 × 23 logical pixels. **Pilot Camera** is disabled until an eligible camera is selected. **Stop Piloting** occupies the same space and keeps the pose. Narrow panes use the existing **Camera View** menu. **Cancel Camera Changes** or Escape discards the pilot edit. Entering and leaving pilot mode refresh the owning view so its camera, grid and lighting update. [Camera toolbar](../../GEngineEditor/src/SceneViewportWorkspace.inl) · [Viewport and pilot lifecycle](../../GEngineEditor/src/ProjectEditorHost.cpp) · [Toolbar declaration](../../GEngineEditor/src/ProjectEditorHost.h)

## Ordinary Editor verification

The image edges stayed fixed through selection, piloting, stopping and deselection. All four panes kept their framebuffer allocations. The last row below follows a deliberate splitter resize. Each row covers the transitions at that dock size. [Selected camera](../../runtime/save/phase35/pilot-layout-review/single-selected-targets.png) · [While piloting](../../runtime/save/phase35/pilot-layout-review/single-piloting.png) · [Four Views](../../runtime/save/phase35/pilot-layout-review/four-piloting.png) · [Narrow camera menu](../../runtime/save/phase35/pilot-layout-review/narrower-menu.png)

| Layout | Drawable pixels | Scene / resolve / picking allocation IDs |
| --- | ---: | --- |
| Single View | 1451 × 674 | 29 / 30 / 31 |
| Four Views, pilot pane | 689 × 237 | 36 / 37 / 38 |
| Four Views, narrowed pilot pane | 453 × 237 | 734 / 735 / 736 |

Matched uncapped Single View samples recorded 1,041 presentations each. Baseline and candidate averaged 260.44 and 260.36 FPS. Frame P95 was 6.114 and 6.184 ms, and P99 was 8.064 and 8.041 ms. Both issued 31 draws per sampled frame. With Four Views on demand and the pilot stationary, 622 presentations reused cached images with zero scene draws or shadow updates. Strict single-view performance, whole-frame selection and OD-11 remain **INCONCLUSIVE**. Formal qualification remains suspended. [Baseline](../../logs/pre_editor/phase-35/pilot-layout-01/pilot-control/view-results.json) · [Candidate](../../logs/pre_editor/phase-35/pilot-layout-01/pilot-delivery/view-results.json)

Both x64 Editor builds succeeded. Release recorded zero warnings and errors. Debug recorded zero errors and 290 external C4996 warnings from bundled spdlog/fmt. Both recorded zero actionable first-party warnings. [Release build](../../logs/pre_editor/phase-35/pilot-layout-01/editor-release.log) · [Debug build](../../logs/pre_editor/phase-35/pilot-layout-01/editor-debug.log)

**Release SHA-256** `de9c2ce8d3aac44749844932d64f5088988b6996459b9dd21a6f3c58d43f283d`. [Ordinary Editor](../../bin/Release/GEngineEditor/GEngineEditor.exe) · [Verification record](../../logs/pre_editor/phase-35/pilot-layout-01/review.json)

**Owner inspection**

1. Open Pokémon Gallery in Single View. Select **Review Camera**, click **Pilot Camera**, then **Stop Piloting**. Deselect it and watch the toolbar control disable in place.
2. Switch to Four Views and narrow the Top pane. Start piloting from its **Camera View** menu, navigate, then press Escape. Check the restored Top view and the image edges in all four panes.
