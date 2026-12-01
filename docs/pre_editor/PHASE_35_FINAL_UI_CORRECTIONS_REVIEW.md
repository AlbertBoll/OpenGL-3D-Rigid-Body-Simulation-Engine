# Phase 35 main-menu dismissal and camera shortcuts

**READY_FOR_OWNER_REVIEW** for the two UI corrections. The ordinary Editor now dismisses a main-menu chain with one Escape or a click on the native window caption. Each scene viewport accepts keypad and laptop shortcuts for its own observation camera. The previous whole-frame and strict single-view findings and OD-11 retain their **INCONCLUSIVE** dispositions. Formal performance qualification remains suspended. Phase 35 awaits Owner acceptance.

## What caused the menu defect

In the reviewed Editor, clicking the native caption left File visibly open. SDL 2.0.20 translates client mouse-button messages into SDL input. Windows handles a caption press as a non-client message, including when the same window keeps focus. ImGui consequently received neither a button press nor a focus change in this case. The single-level File menu already closed with Escape. In **View → Viewport Layout**, the bundled ImGui cancel path closed one level, and the hovered submenu immediately opened again. A third case reproduced when moving from File to View. Hover opened View, then the click toggled it closed. The same header, empty menu bar and ordinary outside clicks already dismissed the menu. [Reviewed Editor](PHASE_35_MULTI_VIEWPORT_CAMERA_REVIEW.md) · [SDL 2.0.20 Windows event delivery](https://github.com/libsdl-org/SDL/blob/release-2.0.20/src/video/windows/SDL_windowsevents.c#L576-L592) · [Bundled ImGui cancel handling](../../GEngine/include/external/imgui/imgui.cpp#L11172) · [Bundled header toggling](../../GEngine/include/external/imgui/imgui_widgets.cpp#L7023)

The project host recognizes the popup chain rooted in the ordinary main bar. While it is open, an SDL event watch observes presses on this window's non-client area and window focus loss. It records the dismissal for the UI thread and leaves Windows in charge of the caption action. Closing the menu removes the watch and restores the previous SDL system-event setting. Escape closes the complete main-menu chain. Clicking a sibling opened by hover selects that header, and its next click closes it. The dismissal gesture remains owned by the menu through that frame. Modals and text fields retain their own Escape handling.

In the delivered Editor, File closed on a second header click, a blank bar click, an outside client click and a native caption click. Moving from File to View and clicking left View open. Escape closed the nested Viewport Layout menu with the pointer still over its parent. The selected Charizard stayed in Properties through all of these actions and a window minimize/restore. The tested caption point returned Windows `HTCAPTION`. Two successive caption double-clicks restored the window and maximized it again. After dismissal, a viewport click selected Lucario. [Caption before](../../runtime/save/phase35/final-ui-review/before-file-caption.png) · [Caption after](../../runtime/save/phase35/final-ui-review/file-caption.png) · [Sibling menu](../../runtime/save/phase35/final-ui-review/file-to-view.png) · [Submenu after Escape](../../runtime/save/phase35/final-ui-review/submenu-escape.png) · [Subsequent viewport pick](../../runtime/save/phase35/final-ui-review/resumed-lucario.png) · [Native window observations](../../logs/pre_editor/phase-35/final-ui-01/ui-delivery/commands.json)

## Camera controls

The existing Camera View menu displays both bindings in ImGui's shortcut column. **Num** identifies the numeric keypad. The laptop bindings use the number row and left Alt. Right Alt remains available for AltGr text entry.

| Command | Keypad | Laptop |
| --- | --- | --- |
| Front | Num 1 | Ctrl+Alt+1 |
| Back | Ctrl+Num 1 | Ctrl+Alt+2 |
| Right | Num 3 | Ctrl+Alt+3 |
| Left | Ctrl+Num 3 | Ctrl+Alt+4 |
| Top | Num 7 | Ctrl+Alt+7 |
| Bottom | Ctrl+Num 7 | Ctrl+Alt+8 |
| Front Left | Num 4 | Ctrl+Alt+Shift+1 |
| Front Right | Num 6 | Ctrl+Alt+Shift+3 |
| Back Left | Ctrl+Num 4 | Ctrl+Alt+Shift+7 |
| Back Right | Ctrl+Num 6 | Ctrl+Alt+Shift+9 |
| Elevated Diagonal | Num 9 | Ctrl+Alt+9 |
| Toggle Perspective / Orthographic | Num 5 | Ctrl+Alt+5 |
| Restore Previous View | Num 0 | Ctrl+Alt+0 |

Four keypad bindings differ from the proposal. With Num Lock off, Shift+Num 1/3/7/9 worked. With Num Lock on, those same physical chords selected Front, Right, Top and Elevated Diagonal. The foreground Hierarchy search field independently confirmed the lock state by showing whether keypad 1 typed a digit. The delivered diagonals use Num 4/6 with Ctrl for the back pair. The four additional laptop chords cover the same diagonals. [Observed Windows conflict](../../logs/pre_editor/phase-35/final-ui-01/ui-ownership/visible-readback.json)

The existing Editor dispatches shortcuts directly. Key matching uses SDL physical scancodes and event-time modifiers through the viewport input route. Native key repeats are discarded. The focused scene panel, active widget, pending focus transfer, popup, text input, camera pilot and captured gesture determine eligibility. An armed transform gizmo retains its established numeric-prefix keys. [Actual Camera View menu](../../runtime/save/phase35/final-ui-review/camera-menu.png)

The keyboard, Camera View menu, projection selector and signed orientation endpoints use one camera-command method. It delegates to the existing orientation, projection and bookmark operations. A repeated direction exits before marking the view dirty. The code changes are confined to the project host and its two existing viewport includes. [Popup lifecycle](../../GEngineEditor/src/ProjectEditorHost.cpp#L516) · [Focused key routing](../../GEngineEditor/src/ProjectEditorHost.cpp#L1233) · [Physical bindings](../../GEngineEditor/src/SceneViewport.inl#L21) · [Camera command](../../GEngineEditor/src/SceneViewport.inl#L122) · [Camera menu](../../GEngineEditor/src/SceneViewportWorkspace.inl#L136) · [Editor UX contract](EDITOR_UX_DESIGN_CONTRACT.md)

All 13 keypad commands produced the expected visible result with Num Lock off and on. The initial off state was restored. All 13 laptop chords also matched. Holding the projection key through five repeated key-downs toggled once. Restore returned to Free View and the original perspective lens. While File, the Camera View popup, Hierarchy search or a numeric Properties field owned input, the camera retained its direction. Right Alt with Ctrl and a number also left the camera untouched. Choosing Top from the menu and clicking the negative Y gizmo endpoint produced Top and Bottom respectively. The project and saved scene matched their pre-run hashes. [Visible toolbar and field readings](../../logs/pre_editor/phase-35/final-ui-01/ui-delivery/visible-readback.json) · [Num Lock off](../../runtime/save/phase35/final-ui-review/lock-a-text-after-pad1.png) · [Num Lock on](../../runtime/save/phase35/final-ui-review/lock-b-text-after-pad1.png) · [Numeric field](../../runtime/save/phase35/final-ui-review/numeric-owns-keys.png) · [Project and scene identities](../../logs/pre_editor/phase-35/final-ui-01/ui-delivery/session.json)

## Ordinary builds

| Configuration | Target | Elapsed | Warnings | Errors |
| --- | --- | ---: | ---: | ---: |
| Release x64 | Root solution, including GEngineEditor and PhysicsTests | 22.52 s | 0 | 0 |
| Debug x64 | GEngineEditor and its dependencies | 19.21 s | 58 external C4996 | 0 |

Both final builds used the ordinary Visual Studio 2022 solution and its 64-bit toolchain. The incremental Release build included the up-to-date PhysicsTests target. The Debug warnings trace to bundled spdlog/fmt instantiating MSVC's deprecated checked array iterator, matching the reviewed Debug build. Both configurations had zero actionable first-party warnings. PhysicsTests was last executed during the selection and fixture work. [Release solution log](../../logs/pre_editor/phase-35/final-ui-01/solution-release-02.log) · [Debug Editor log](../../logs/pre_editor/phase-35/final-ui-01/editor-debug-02.log)

The ordinary Release Editor is `C:/dev/GEngine-pre-editor/bin/Release/GEngineEditor/GEngineEditor.exe`, SHA-256 `2ac9bacd762a8b05e10591ce1dba3a84456b7c742b5d7943e1bbf287a56f949b`. The preserved comparison Editor has SHA-256 `703bacecc98c152d412d3a21c7774b005d673f5dd0d696bb004df9b071dd08ba`. [Final Editor](../../bin/Release/GEngineEditor/GEngineEditor.exe) · [Preserved Editor](../../runtime/tmp/phase35/final-ui-01/baseline/GEngineEditor.exe)

## Gallery performance

Charizard was selected in the same 1451 × 674 physical viewport, with High quality, 16× MSAA, 16× anisotropy, VSync off and unlimited FPS. The internal 2560 × 1440 and external 3840 × 2160 displays both ran at 60 Hz. The ten-second windows used the ordinary pass exporter. The RTX 3070 Laptop GPU held a median 1,785 MHz in both. Median temperatures were 70 / 69 °C, board power was 78.54 / 78.77 W and utilization was 83% / 84% (preserved / final).

| Single View | Frames | FPS | Frame P95 | Frame P99 | Timed CPU P95 | Scene GPU P95 | Median draws |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Preserved Editor | 2,370 | 237.05 | 7.992 ms | 8.075 ms | 1.642 ms | 1.209 ms | 32 |
| Final Editor | 2,438 | 243.97 | 8.010 ms | 8.084 ms | 1.364 ms | 1.208 ms | 32 |

Every sampled presentation submitted one opaque pass and reused its shadow depth. The observer resolved 2,308 / 2,182 individual frame intervals for the tail estimates. Frame P99 rose 0.009 ms against the existing approximately 0.404 ms Gallery band. Timed CPU and scene GPU P95 fell 0.278 and 0.001 ms. Opaque GPU P95 was 0.679 / 0.688 ms and present CPU P95 was 5.911 / 5.985 ms. The 630,259-pixel scene interior matched the preserved image exactly. These results support non-regression for this focused UI change. The earlier strict single-view and whole-frame findings retain their original dispositions. [Preserved readings](../../logs/pre_editor/phase-35/final-ui-01/ui-base/view-results.json) · [Final readings](../../logs/pre_editor/phase-35/final-ui-01/ui-delivery/view-results.json) · [Visible image comparison](../../logs/pre_editor/phase-35/final-ui-01/ui-delivery/visible-readback.json)

In Four Views with Adaptive enabled, three shortcuts changed only the active orthographic camera. Every one of 410 presentations rendered one view and reused three. Three presentations issued one shadow update each. The other 407 reused the shadow depth. Frame P95 / P99 was 6.050 / 6.123 ms. The active image region changed by 104,160 pixels. The corresponding comparison regions in the other three views were byte-identical. Repeating the current direction under On Demand produced zero scene renders and zero shadow updates across 714 presentations. [Before switching](../../runtime/save/phase35/final-ui-review/four-before.png) · [After switching](../../runtime/save/phase35/final-ui-review/four-after.png) · [Repeated direction](../../runtime/save/phase35/final-ui-review/same-camera.png) · [Evidence and build identities](../../logs/pre_editor/phase-35/final-ui-01/review.json)

## Owner inspection

The captures show the ordinary Windows Editor and stay with the private local review files. This check covers the tested Windows keyboard layout and display configuration. A system-wide utility can reserve a shortcut before it reaches SDL. Owner manual acceptance is pending. [Scoped interaction evidence](../../logs/pre_editor/phase-35/final-ui-01/matrix-review.json)

1. Open Pokémon Gallery and select Charizard. Open **View → Viewport Layout**, leave the pointer on the submenu and press Escape once. Open File and click the white Windows caption. The dropdown should close in both cases and Charizard should remain selected. Switch from File to Edit, then click Edit again.
2. Click the scene image and open **Camera View** to inspect its bindings. Close the menu. Try Num 1, Ctrl+Num 1, Num 6, Num 5 and Num 0. Restore should return to the original framing and projection. Repeat with Num Lock toggled or use the number-row alternatives in the table.
3. Choose **View → Viewport Layout → Four Views** and click inside Top. Switch that camera to Right, then toggle projection. The other three panels should retain their views. Repeat with the Hierarchy search field or a dropdown open and check that its input stays local.
