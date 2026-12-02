# Phase 36 final UI corrections and scene defaults

**Phase 36 feature scope is frozen for Owner inspection.** The ordinary Release Editor is `C:/dev/GEngine-pre-editor/bin/Release/GEngineEditor/GEngineEditor.exe`, SHA-256 `7c444c93ce01b39b5c61afc434f04ce1b7a020e8f7b617649f0cad4203758abf`. The Owner accepted the preceding resolution UI and MSAA comparison. Phase 36 approval remains pending. [Prior comparison](PHASE_36_RENDERING_UI_AND_MSAA_REVIEW.md) · [Delivery identities](../../logs/pre_editor/phase-36/final-ui-default-01/delivery.json)

**The stationary whole-frame non-regression requirement remains unmet.** Two 16× comparisons recorded higher stationary frame P95 and P99 on the delivery. Opaque GPU P95 and draw counts held steady in both. The measured CPU submission and presentation differences are reproducible here. Their cause remains unresolved. [Original pair](../../logs/pre_editor/phase-36/final-ui-default-01/default-comparison.json) · [Foreground follow-up](../../logs/pre_editor/phase-36/final-ui-default-01/stationary-followup.json)

## Scene compatibility

| Ordinary Editor workload | File on disk | World Settings |
| --- | --- | --- |
| New Sandbox created through Project Browser | Explicit 4 in the newly generated scene | [4×, Match Viewport](../../logs/pre_editor/phase-36/final-ui-default-01/fresh/new-scene.png) |
| Existing Warehouse with an authored 8× setting | Explicit 8 | [8×](../../logs/pre_editor/phase-36/final-ui-default-01/explicit/historical-explicit.png) |
| Original Warehouse scene bytes | View block with no sample count | [16×](../../logs/pre_editor/phase-36/final-ui-default-01/workspace/world-caption.png) |
| Historical Sandbox scene bytes | Entire view block absent | [16×](../../logs/pre_editor/phase-36/final-ui-default-01/legacy-empty/no-view.png) |

The in-memory authoring default and installed Sandbox template request 4×. The scene reader initializes older files at 16× before applying any serialized fields and validating their values. Each existing scene had the same hash before and after opening. All four fresh preference directories recorded Match Viewport at 100%, and both ordinary build outputs staged the source template byte for byte. The Editor still offers Disabled, 2×, 4×, 8× and 16×. [Authoring default](../../GEngine/include/GEngine/Project/SceneDocument.h) · [Read/write path](../../GEngine/src/Project/SceneDocument.cpp) · [Template](../../GEngineEditor/templates/Sandbox/Scenes/Main.gescene) · [Available options](../../logs/pre_editor/phase-36/final-ui-default-01/fresh/new-options.png)

## Popup ownership

The Phase 35 native watcher recognized only child menus rooted in the main menu bar. It lived in the project session, so it also missed the initial Project Browser. Ordinary ImGui Escape handling can close the top popup during navigation while a dialog underneath still sees the same key press.

The Editor host now uses its existing SDL window watcher for a transient popup in any panel or workspace. At input dispatch, the popup claims one Escape press, its repeats and its release. After the widgets process their pending edits, ImGui closes the non-modal chain above the deepest modal. A bare modal or focused field retains its own Escape behavior. The native callback observes the window action and lets Windows handle it. The idle path uses the existing popup test. The change adds no rendering pass, GPU allocation, readback or synchronization. [Editor host](../../GEngineEditor/src/ProjectEditorHost.cpp) · [Host lifetime](../../GEngineEditor/src/ProjectEditorHost.h) · [SDL event dispatch](../../GEngine/src/Managers/EventManager.cpp) · [Input routing](../../GEngine/src/Managers/InputManager.cpp) · [Routing state](../../GEngine/include/GEngine/Managers/InputManager.h)

| Actual Editor interaction | Observed result |
| --- | --- |
| Click the native caption over a nested World Settings resolution menu | [Both menu levels opened](../../logs/pre_editor/phase-36/final-ui-default-01/workspace/world-open.png) and [closed on one click](../../logs/pre_editor/phase-36/final-ui-default-01/workspace/world-caption.png). Match Viewport stayed selected. |
| Press Escape in the Viewport camera menu | The menu closed. Container D2 / 1 kept its selection, visible outline and Properties values. [Before](../../logs/pre_editor/phase-36/final-ui-default-01/workspace/selected-menu.png) · [After](../../logs/pre_editor/phase-36/final-ui-default-01/workspace/selection-after.png) |
| Click the caption over the Properties light-type list | Skylight sun remained selected and Directional. [Before](../../logs/pre_editor/phase-36/final-ui-default-01/workspace/properties-type.png) · [After](../../logs/pre_editor/phase-36/final-ui-default-01/workspace/properties-caption.png) |
| Press Escape in the Content Browser’s folder context menu | The menu closed and the same folder contents remained visible. [Before](../../logs/pre_editor/phase-36/final-ui-default-01/workspace/content-context.png) · [After](../../logs/pre_editor/phase-36/final-ui-default-01/workspace/content-escape.png) |
| Edit a material name and dismiss Preview Settings with the caption or Escape | Both routes retained the unsaved name. Closing the material still prompted to save. Cancelling returned to the same draft. [Open](../../logs/pre_editor/phase-36/final-ui-default-01/workspace/material-popup.png) · [Caption](../../logs/pre_editor/phase-36/final-ui-default-01/workspace/material-caption.png) · [Escape](../../logs/pre_editor/phase-36/final-ui-default-01/workspace/material-escape.png) · [Retained draft](../../logs/pre_editor/phase-36/final-ui-default-01/workspace/material-cancel-kept-draft.png) |
| Open the UI-scale list inside the Appearance dialog | Escape and the caption each closed the list while preserving the dialog at 100%. A separate Escape closed Appearance. [Open list](../../logs/pre_editor/phase-36/final-ui-default-01/workspace/modal-dropdown.png) · [After Escape](../../logs/pre_editor/phase-36/final-ui-default-01/workspace/modal-after-escape.png) · [After caption](../../logs/pre_editor/phase-36/final-ui-default-01/workspace/modal-after-caption.png) |

The six native clicks returned Windows hit-test code 2 (HTCAPTION). All four Editor processes exited normally. The selected entity’s Properties readback and the material draft field matched pixel for pixel across dismissal. The disposable material and original project material retained the same disk hash. These checks sampled representative panels and the Material Editor. Other asset workspaces use the same host route. [Interaction evidence and screenshot identities](../../logs/pre_editor/phase-36/final-ui-default-01/interaction-evidence.json)

## Original-quality Warehouse comparison

The preceding ordinary Editor and the delivery opened the same 274-entity Warehouse with its saved camera and identical workspace preferences. The physical scene image was 1451 × 674 in a 2560 × 1360 client at Match 100%, High shadows, 16× MSAA and 16× AF. VSync was off, FPS was unlimited and both displays operated at 60 Hz. These are the original acceptance settings. The new 1080p/4× benchmark profile was unused. [Input identities, display settings and frame series](../../logs/pre_editor/phase-36/final-ui-default-01/default-comparison.json)

| Metric | Stationary, entry → delivery | Camera motion, entry → delivery |
| --- | ---: | ---: |
| Observed frames | 819 → 802 | 553 → 592 |
| FPS | 136.70 → 133.92 | 125.30 → 133.99 |
| Frame interval P95 / P99 (ms) | 12.114 / 13.976 → 14.038 / 15.039 | 14.051 / 15.984 → 14.004 / 15.990 |
| Opaque GPU P95 (ms) | 4.471 → 4.448 | 4.722 → 4.862 |
| Opaque CPU submission P95 (ms) | 0.341 → 0.605 | 0.397 → 0.337 |
| Present CPU P95 (ms) | 10.885 → 0.052 | 11.191 → 11.192 |
| Opaque draws, median / maximum | 70 / 70 → 70 / 70 | 70 / 72 → 70 / 72 |

The original stationary crop matched all 865,480 pixels. Stationary shadow maps stayed cached. The RTX 3070 Laptop GPU medians were 1545 → 1567.5 MHz, 64 → 66 °C and 85.5 → 85.6 W stationary. In motion they were 1560 → 1522.5 MHz, 66 → 68.5 °C and 88.3 → 88.6 W. Frame intervals use the existing foreground present-observation timestamps. Coverage was 100% except for the delivery’s stationary sample at 98.5%. Present includes waiting, and the counters do not identify where the stationary wait went. [Entry capture](../../logs/pre_editor/phase-36/final-ui-default-01/default-entry/reference.png) · [Delivery capture](../../logs/pre_editor/phase-36/final-ui-default-01/default-delivery/reference.png)

The stationary-only follow-up reversed launch order, verified foreground at both ends of the timed interval, and took the reference screenshot after timing. The same GPU ran at 1575 MHz in both processes, at 69.5 °C for entry and 69.0 °C for delivery. Stationary P95 increased by 1.914 ms and P99 increased by 1.577 ms. Present CPU P95 again fell to 0.052 ms while opaque CPU submission P95 increased by 0.301 ms. All 865,480 compared pixels matched again, the draw count stayed at 70, and both builds reused cached shadow maps. [Predeclared follow-up](../../logs/pre_editor/phase-36/final-ui-default-01/stationary-followup-plan.json) · [Per-frame evidence and hardware observations](../../logs/pre_editor/phase-36/final-ui-default-01/stationary-followup.json)

| Stationary follow-up | Preceding Editor | Delivery |
| --- | ---: | ---: |
| FPS and observed frames | 137.12, 822 | 135.14, 809 |
| Frame interval P95 / P99 (ms) | 12.108 / 12.483 | 14.022 / 14.060 |
| Opaque GPU P95 (ms) | 4.430 | 4.426 |
| Opaque CPU submission P95 (ms) | 0.315 | 0.616 |
| Present CPU P95 (ms) | 10.779 | 0.052 |
| Interval observation coverage | 100% | 97.8% |

Earlier Phase 36 builds also recorded both presentation timing patterns. For example, before these popup and default changes, the previous UI comparison recorded stationary Present P95 at 0.050 and 10.830 ms across its two binaries. These observations establish the limits of the attribution. The bundle preserves the measured slowdown and prior performance findings separately. [Earlier equal-quality measurements](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/default-comparison.json)

## Build and Owner inspection

The ordinary root solution built GEngineEditor and RigidBodySimulation with their prerequisites in Release and Debug x64. Release reported 0 warnings and 0 errors in 6m 41s. Debug reported 870 warnings and 0 errors in 7m 04s. All Debug warnings were the existing MSVC C4996/STL4043 diagnostics from bundled spdlog/fmt. Neither configuration produced an actionable first-party warning. [Release log](../../logs/pre_editor/phase-36/final-ui-default-01/release-editor.log) · [Debug log](../../logs/pre_editor/phase-36/final-ui-default-01/debug-editor.log)

1. Create a Sandbox and open **World Settings → Rendering**. Check **MSAA 4×**, **16×** texture quality and **Match Viewport**. Open Industrial Warehouse in RenderingShowcase and check its historical **MSAA 16×**.
2. Select a container, open **Render Resolution → Fixed Resolution** and click the native title bar. Open **Camera View** and press Escape. The selected container should keep its outline and name.
3. In **Edit → Preferences → Appearance**, open the UI-scale list and press Escape. The dialog should stay open. A second Escape closes it. In a Material Editor draft, use the same gesture or title-bar click on **Preview Settings** and inspect the unsaved value.

Future large-scene benchmarks use fixed 1920 × 1080 at 4× MSAA. Existing comparisons keep their original viewport, sample count and quality settings. The warm receiver GPU results retain their Owner-accepted disposition. Cold first submission and first presentation remain open. Four-owner PCF CPU tails, strict single-view and whole-frame performance are inconclusive. OD-11 remains **INCONCLUSIVE** and formal performance qualification remains **SUSPENDED**. [Quality-default contract](active/MILESTONE_D_01/CONTRACT.md#phase-36-rendering-quality-defaults) · [Editor UX contract](EDITOR_UX_DESIGN_CONTRACT.md) · [Receiver findings](PHASE_36_FINAL_RECEIVER_REVIEW.md)
