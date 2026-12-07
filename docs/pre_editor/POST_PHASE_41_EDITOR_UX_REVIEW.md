# Post-Phase-41 Editor UI/UX modernization

**Ready for integrated Owner visual and functional acceptance.** The ordinary Release x64 Editor uses a neutral-dark Scene workspace with full-height side columns, one viewport toolbar and a center-only Content Browser. The final build completed with zero warnings and zero errors. Its SHA-256 is `8065b9384ac2748fca0bef3eda5a6509b9875a155f58112f73bcedff06731973`. [Release executable](../../bin/Release/GEngineEditor/GEngineEditor.exe) · [Editor design contract](EDITOR_UX_DESIGN_CONTRACT.md) · [Build and evidence identities](post_phase_41_editor_ux/evidence.json)

## Actual Release captures

All full-window images below are native Editor client captures. The two matched pairs use the same Work Lamp scene, camera, selection, fixed 1920 × 1080 physical render target and window size. The Scene Workspace pair uses **Match Viewport** to show the usable authoring area. The toolbar, Properties and Content Browser details are lossless crops of the corresponding full captures.

| Client or workspace | Published Phase 41 | Modernized Editor |
| --- | --- | --- |
| 1920 × 1080 | [Before](post_phase_41_editor_ux/before-1920.png) | [Matched after](post_phase_41_editor_ux/matched-1920.png) · [Scene Workspace](post_phase_41_editor_ux/scene-1920.png) |
| 2560 × 1440 | [Before](post_phase_41_editor_ux/before-2560.png) | [Matched after](post_phase_41_editor_ux/matched-2560.png) · [Scene Workspace](post_phase_41_editor_ux/scene-2560.png) |
| World Settings | | [Full-height, populated](post_phase_41_editor_ux/world-environment.png) · [Narrow environment](post_phase_41_editor_ux/world-narrow.png) · [Narrow rendering](post_phase_41_editor_ux/rendering-narrow.png) · [Hidden, center expanded](post_phase_41_editor_ux/world-hidden.png) |
| Scene tools | | [Toolbar](post_phase_41_editor_ux/toolbar.png) · [Hierarchy and Properties](post_phase_41_editor_ux/properties.png) · [Multi-selection](post_phase_41_editor_ux/multi-selection.png) |
| Content Browser | | [Workspace](post_phase_41_editor_ux/content-browser.png) · [Navigation and material cards](post_phase_41_editor_ux/content-detail.png) |
| Asset workspaces | | [Model Editor](post_phase_41_editor_ux/model-editor.png) · [Material Editor](post_phase_41_editor_ux/material-editor.png) · [Environment Editor](post_phase_41_editor_ux/environment-editor.png) |

### Comparison with the Owner references

All six private images and their README were opened locally. A and B informed the compact tool strip, subdued surfaces, selected tree rows and asset presentation. C and the independently captured Phase 41 executable establish the earlier two-toolbar workspace with its lower panel extending beneath World Settings. Only actual GEngine captures appear in this review.

- **D, default Scene.** The saved default dock allocated 460, 1533 and 563 physical pixels to the three columns at a 2560-pixel client width, plus splitters. The Hierarchy takes 40% of the left split and the Viewport takes 76% of the center split. At that size, the matched scene image grew from approximately 1030 × 580 to 1510 × 850 displayed pixels at the same physical render resolution. The inspected Work Lamp is a model instance with Transform, Model and Materials. Its available operations, authored material assignments, selection outline and navigation overlay come from the real scene.
- **E, World Settings.** The environment thumbnail, selector and editor link share a row. A gradient and a hidden skybox left Sunny Country Road selected, IBL enabled and the chrome sphere reflecting its environment. At narrow widths labels stack above controls, vector axes can occupy separate rows, and the environment link shortens. Shadows, Physics World and Display remain reachable by scrolling. Framebuffer and timing details live in Diagnostics. A cold installed environment uses its type icon until its thumbnail becomes available.
- **F, World Settings hidden.** Closing the panel expands both the Viewport and the bottom tools to the right edge. The left column keeps its width. Reopening World Settings restores its dock. At 150% Windows scaling the 1080p client shows fewer rows than the design mockup. Inspectors scroll and reflow, and long asset captions expose their full text on hover or in List view.

## Functional observations

| Operation | Observed result |
| --- | --- |
| Docking and persistence | A Phase 41 saved layout reopened with its original lower strip. Reset Layout applied the new proportions. A user-narrowed right splitter survived a fresh process. Diagnostics docked independently beside World Settings. Maximizing and restoring a viewport used the existing camera. |
| Selection and transport | Picking selected the lamp, Ctrl-selection exposed two entities and their shared Transform, and T, R, S and Escape visibly changed the active tool. Toggling mesh visibility preserved the entity count. Starting in Viewport 2 updated both transports. P paused or resumed the session and stopping from Viewport 1 stopped it. |
| Numeric controls and history | Mouse drag changed Bloom strength. Double-click precise entry yielded 0.137, Escape discarded a typed 0.321, and right-click reset yielded 0.040. Undo returned 0.137 and Redo returned 0.040. On background intensity, the same pointer travel moved 1.00 to 4.60 normally and to 1.04 with Alt. |
| Assets | WorkLamp opened in the Model Editor, Opal luminaire in the Material Editor, and Sunny Country Road in the Environment Editor. Grid and List displayed the same project assets. Dragging the model into the viewport changed the count from 11 to 12. Undo restored 11, Redo restored 12, and the final Undo restored the original scene. |
| Independent viewport authoring | The disposable Bloom scene saved strengths of 0.083 and 0.191 in its two viewport slots. Both values survived process restart. Viewport 2's temporary simulated SDR at 70% left Viewport 1 at HDR and 100%. Reopening restored Viewport 2 to HDR and 100%. [Viewport 1](post_phase_41_editor_ux/view-1.png) · [Viewport 2](post_phase_41_editor_ux/view-2.png) · [Reopened](post_phase_41_editor_ux/reopened-view-2.png) |
| Environment card | With World Settings initially hidden, the Editor opened an assigned six-face LDR scene. The panel displayed and resized its face preview while Windows denied all reads of all six source copies. HDR environments can use their published thumbnail BMP. [Cold-card capture](post_phase_41_editor_ux/resident-ldr-card.png) |
| Scale and shutdown | The Editor's 100%, 125% and 150% preferences were inspected on a monitor reporting 150% Windows scaling. Direct launch resolved assets relative to the executable. The final Release processes exited with code 0. Separate physical Windows settings of 100% and 125% were outside this run. |

The published after captures, timing sample, cold-card check and two-viewport readback all identify the final executable above. The evidence index also identifies the earlier executable used for layout migration, desktop scale, asset-drop history and Alt-drag checks. The subsequent source change was confined to environment thumbnail lookup and shared code that draws a resident card. [Capture hashes and tested executables](post_phase_41_editor_ux/evidence.json)

## Matched performance

Two settled, stationary 12-second samples used the existing native frame clock and Editor UI CPU pass with the Work Lamp selected, 16× MSAA, HDR, Bloom off and a 60 FPS cap. The 2560 × 1440 clients rendered the same 1920 × 1080 target. Percentiles use nearest rank on consecutive frame starts within the sampling markers. [Per-frame measurements](post_phase_41_editor_ux/matched-timing.csv)

| Measurement | Published Phase 41 | Modernized Release |
| --- | ---: | ---: |
| Frame intervals | 720 | 719 |
| FPS | 59.99967 | 59.99987 |
| Frame P95 | 17.7586 ms | 17.7910 ms |
| Frame P99 | 18.2855 ms | 18.1891 ms |
| Editor UI CPU mean | 0.5435 ms | 0.5245 ms |
| Editor UI CPU P95 | 0.6940 ms | 0.6242 ms |

Both samples met P99 ≤ 20 ms. Both exceeded P95 ≤ 16.67 ms and fell fractionally below 60 FPS before rounding. Final frame P95 increased 0.0324 ms and P99 decreased 0.0964 ms. This sample covers the stationary Work Lamp case. Formal performance qualification remains suspended.

The verified predecessor is commit `27b7895f7c4651851fa212c0be43d3766d51e84b`, tree `eb9a4e0726b50b23f80ff793624e2d3abda5dfeb`. The annotated tag `pre-editor-phase-41-approved` is object `ef9f4192611c719a7595f32926186d1fccb45e1c`. The remote branch and peeled tag matched the commit. The COMPLETE publication journal, public receipt and actual Owner record agree. The Phase 41 Owner accepted 15 of 84 relative crossings, 34 absolute misses and the failed Bistro Interior crossover. D0 repeatability and OD-11 attribution remain inconclusive. Phase 43 retains integrated performance convergence, visual realism, adaptive high-resolution thumbnails and material presentation, together with the recorded Phase 40 exceptions. [Phase 41 receipt](../../pre-editor-checkpoints/phase-41.json) · [Phase 41 Owner record](../../logs/pre_editor/phase-41/publication-01/owner-acceptance.json)

## Named production ownership

| Package | Production files | Responsibility |
| --- | --- | --- |
| UX-A | `GEngineEditorCore/include/GEngineEditorCore/EditorDesign.h`, `GEngineEditorCore/src/EditorDesign.cpp`, `GEngineEditorCore/include/GEngineEditorCore/EditorWidgets.h`, `GEngineEditorCore/src/EditorPanels.cpp` | Shared palette, typography, metrics, icons, responsive property rows and default docking. |
| UX-B and UX-C | `GEngineEditor/src/ProjectEditorHost.h`, `GEngineEditor/src/ProjectEditorHost.cpp`, `GEngineEditor/src/SceneViewportWorkspace.inl` | Workspace menus and persistence, viewport tools and shared transport, Hierarchy, Properties, World Settings and Diagnostics. |
| UX-C and UX-D | `GEngineEditor/src/ProjectAssetBrowser.cpp`, `GEngineEditor/src/StudioSettings.inl`, `GEngineEditor/src/ModelWorkspace.inl`, `GEngineEditor/src/MaterialWorkspace.inl`, `GEngineEditor/src/EnvironmentWorkspace.inl` | Asset navigation, cards, grid/list presentation, environment authoring, studio controls and the existing asset editors. |
| UX-D cache correction | `GEngineEditor/src/ThumbnailService.h`, `GEngineEditor/src/ThumbnailService.cpp` | Read-only resident-card lookup and shared image drawing. The two additional paths were admitted together after the cold-source case was identified. |

The existing rendering, simulation, physics, serialization and thumbnail-generation providers supply the scene data. The design contract records the layout, colors, typography, responsive controls and future workspace requirements for Animation, Material Graph, Audio, Gameplay, Cinematic and AI Agent.

## Owner inspection

1. Launch the Release executable from this worktree with the Work Lamp project. Use **Edit → Reset Layout** to inspect the new topology in a profile that already has a saved layout. Reset replaces that profile's current dock arrangement.
2. Compare both client sizes with the captures. Resize World Settings, close it and reopen it from **View**. Select and Ctrl-select entities, try T/R/S, maximize the viewport, and start, pause and stop the simulation.
3. Browse or drag an asset, undo the placement, then open the three asset workspaces. In a disposable scene, try numeric entry, cancellation, reset and history. Use **View → Open New Viewport** to compare the HDR, authored Bloom and temporary preview controls.
4. Record one visual and functional acceptance against the executable hash above, including your disposition of the measured performance result. Dedicated checkpoint publication follows that acceptance. The Phase 42 predecessor pin depends on the verified published checkpoint.

```powershell
& .\bin\Release\GEngineEditor\GEngineEditor.exe --project "C:\dev\GEngine-LocalProjects\RenderingShowcase\RenderingShowcase.geproject"
```
