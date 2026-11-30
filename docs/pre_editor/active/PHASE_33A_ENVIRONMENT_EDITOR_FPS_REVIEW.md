# Phase 33A published Environment Editor review

The Owner rejected IntegratedImport after opening the published **Source** environment in Pokémon Battle Sandbox. The floating inspector reproduced in the identified executable. On this machine the rejected build remained near the display's 60 Hz refresh rate throughout the recorded interaction. The trace establishes avoidable rendering work and resource churn. The cause of the more severe FPS instability seen by the Owner remains unconfirmed.

## Release and Owner inspection

[Open the EnvironmentEditor Release x64 package](../../../bin/Release/EnvironmentEditor-x64/application/GEngineEditor.exe) · [Build identity](../../../logs/pre_editor/phase-33/environment-editor-fps-01/package-183.json)

SHA-256 `b3462670db6dd07d4b98202c09cc4f26ec5f6df0353c371f76ac598bc0f4f740`

1. Open `C:/dev/GEngine-LocalProjects/PokemonBattleSandbox/PokemonBattleSandbox.geproject`. In the bottom Content Browser, open **Project Assets → Environments** and double-click **Source**.
2. Drag the central sky to look around. Try **Rotation** or **Intensity**, select a face in the bottom strip and expand **Source dependencies**. The header identifies the asset and offers a return to its originating workspace. The preview settings belong to this viewer.
3. Choose **Scene Editor** and compare the Gallery camera, authored gradient and bottom browser folder. Reopen and return three times to check responsiveness on your own display. The separate six-face import form is under **Import → Import Environment**.

[Rejected floating inspector, local capture](<C:/Users/alber/AppData/Local/Temp/GEngine-EnvironmentEditor-Review-01/stock/floating-before.png>) · [Full-window Environment Editor](../../../logs/pre_editor/phase-33/environment-editor-fps-01/screenshots/environment-editor.png) · [Individual face and source dependencies](../../../logs/pre_editor/phase-33/environment-editor-fps-01/screenshots/source-face-and-dependencies.png) · [Published environment UX contract](../EDITOR_UX_DESIGN_CONTRACT.md#published-environment-editor)

## Production changes and attribution

- **Workspace ownership.** The old browser called a movable ImGui inspector inside the Scene Editor. The host therefore continued submitting the Gallery behind the sky. The new published document enters the same exclusive workspace path as Model and Material. The existing host keeps the scene dock alive, routes input to the visible document, and continues its usual update and simulation scheduling. [Workspace dispatch](../../../GEngineEditor/src/MaterialWorkspace.inl) · [Host and scene dock](../../../GEngineEditor/src/ProjectEditorHost.cpp)
- **Presentation and navigation.** The existing asset-card, Properties and import-result commands open the main-window environment document. It remembers its originating scene, material, model or import job. The top return action restores the available document and its existing edit state. Preview Settings in the Model and Material editors opens the selected sky. The right-hand inspector and bottom face strip adapt to the available space. [Browser](../../../GEngineEditor/src/ProjectAssetBrowser.cpp) · [Environment Editor](../../../GEngineEditor/src/EnvironmentWorkspace.inl) · [Return routing](../../../GEngineEditor/src/AssetImport.inl) · [Studio settings](../../../GEngineEditor/src/StudioSettings.inl)
- **Preview lifetime.** The old viewer released the sky render and resolve targets when opened and closed. It allocated five of each across four openings. The studio now keeps one resolved published preview and its targets per project. Matching asset, camera and size reuse that image. A face-only or inactive viewer makes no look-around request. Display and status access check the requested identity. Unpublished import cancellation still uses its staged-resource retirement path. [Preview requests](../../../GEngineEditor/src/EnvironmentImport.inl) · [Studio resource lifetime](../../../GEngineEditor/src/EnvironmentStudio.inl) · [Service interface](../../../GEngineEditor/src/ThumbnailService.h)
- **Return to scene.** The first embedded build briefly requested a 769-pixel-high scene target on every return. The dock used ImGui's work area from the preceding workspace, before the scene bars had reserved their space. The corrected host lays out the scene against this frame's reserved work rectangle. The intermediate trace is retained. [Intermediate measurements](../../../logs/pre_editor/phase-33/environment-editor-fps-01/candidate/summary.json)

## Measurement conditions

The exact project, startup Gallery, camera, stopped simulation and project rendering configuration were used in each run. The foreground Editor used an RTX 3070 Laptop GPU on AC power, driver 610.88, a 2560 × 1440 display at 60 Hz and a maximized 2560 × 1360 client. Quality was High, effective scene MSAA was 16×, effective swap interval was 1 and the configured 165 FPS manual limiter was inactive. Separate temporary profiles started with copies of the Owner's display, scale and docking settings.

The primary comparison uses the existing Pokémon Release observer with the same engine frame clock, real Windows mouse events, synchronous CPU boundary timings and delayed GPU query results joined by frame. Each run includes the first cubemap load in that process and three reopens. The intervals include presentation and pacing. Values use nearest-rank percentiles of complete frames within the marked interaction. GPU figures identify the timed passes or preview boundary. OS file caching was left in its ordinary state.

## Frame intervals

Each pair is rejected / corrected. Both runs held the 1544 × 673, 16× scene target through all four opens and returns. The gallery camera stayed at (5, 4, 8). The complete-sequence row includes the intervals crossing the individual stage boundaries.

| Interaction | Frames before / after | P50 ms | P95 ms | P99 ms | Maximum ms | Over 25 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Entire sequence, including transitions | 1970 / 1971 | 16.68 / 16.69 | 17.66 / 17.62 | 18.16 / 18.12 | 21.89 / 20.69 | 0 / 0 |
| Settled Gallery | 239 / 239 | 16.67 / 16.70 | 17.90 / 17.62 | 18.35 / 18.20 | 18.66 / 18.31 | 0 / 0 |
| First open, nonresident cubemap | 81 / 81 | 16.71 / 16.66 | 17.66 / 18.08 | 21.89 / 20.69 | 21.89 / 20.69 | 0 / 0 |
| Idle Environment Editor | 209 / 209 | 16.74 / 16.69 | 17.97 / 17.86 | 18.27 / 18.13 | 18.29 / 18.27 | 0 / 0 |
| Interactive orbit | 260 / 260 | 16.68 / 16.67 | 17.25 / 17.42 | 17.92 / 18.11 | 18.48 / 18.14 | 0 / 0 |
| First return | 61 / 61 | 16.73 / 16.73 | 17.43 / 17.73 | 17.75 / 18.40 | 17.75 / 18.40 | 0 / 0 |
| Three reopens, opening intervals | 232 / 232 | 16.68 / 16.66 | 17.50 / 17.59 | 18.04 / 17.92 | 18.62 / 18.14 | 0 / 0 |
| Three reopens, idle intervals | 241 / 243 | 16.68 / 16.66 | 17.49 / 17.38 | 17.99 / 18.10 | 18.38 / 18.35 | 0 / 0 |
| Three reopens, return intervals | 182 / 180 | 16.70 / 16.70 | 17.47 / 17.44 | 18.21 / 18.04 | 18.73 / 18.18 | 0 / 0 |
| Gallery after last return | 180 / 180 | 16.66 / 16.67 | 17.54 / 17.59 | 18.06 / 17.93 | 18.92 / 18.19 | 0 / 0 |

The Gallery settled after every return. Its maximum frame interval after the three reopens was 17.87, 18.29 and 18.19 ms, respectively. All 1,971 corrected intervals and 1,970 control intervals were in the foreground. Both sequences had zero intervals over 33.33 ms. On this display, eliminating the hidden draws freed rendering time while total frame intervals remained near one refresh. [Engine-clock summary](../../../logs/pre_editor/phase-33/environment-editor-fps-01/continuous.json) · [Control stages and costs](../../../logs/pre_editor/phase-33/environment-editor-fps-01/control/summary.json) · [Corrected stages and costs](../../../logs/pre_editor/phase-33/environment-editor-fps-01/candidate-final/summary.json)

## Attribution and resource reuse

| Measured operation | Rejected | Corrected |
| --- | ---: | ---: |
| Idle Gallery draws per preview frame | 31 | 0 |
| Idle Gallery submission CPU / exclusive timed scene passes GPU, P50 | 0.770 / 1.840 ms | Scene submission skipped |
| Idle Editor UI CPU, P50 | 0.527 ms | 0.471 ms |
| Cold open, peak CPU time in preview preparation | 10.883 ms | 9.565 ms |
| Orbit, GPU time between preview-preparation timestamps on redraws, P50 | 0.881 ms | 0.282 ms |
| Preview target / resolve allocations across all four opens | 5 / 5 | 1 / 1 |
| Cubemap decode requests / upload chunks / publications | 1 / 6 / 1 | 1 / 6 / 1 |
| Three reopens, peak preview-preparation CPU | 1.531 ms | 0.025 ms |
| Sky redraws on those three reopens | 3 | 0 |

The corrected first open produced one sky image. The three camera drags produced 83 redraws, with zero target allocations, decodes or uploads during motion. Both implementations reused the resolved image at idle. Opening the larger final preview cost 2.418 ms between the GPU timestamps around its first redraw. This boundary can include GPU idle time. Whole-frame GPU time, driver-internal stalls and per-frame GPU clocks were outside this capture. [Raw corrected frames](../../../logs/pre_editor/phase-33/environment-editor-fps-01/candidate-final/frames.csv) · [Delayed query and allocation records](../../../logs/pre_editor/phase-33/environment-editor-fps-01/candidate-final/sky.csv)

Under swap interval 1, substantial elapsed time was observable inside the SDL swap-interval query or Present. During the first idle interval, median query time was 14.745 ms before and 16.002 ms after, with median Present CPU time 0.039 ms in each. After the final return the query measured 0.002 ms and Present about 15.1 ms in both builds. Adding those waits to the scene GPU pass sum would misattribute display pacing to rendering. The visual quality settings and the application's frame-rate policy were unchanged. [Display conditions](../../../logs/pre_editor/phase-33/environment-editor-fps-01/candidate-final/display.txt)

**Packaged-executable check.** Both shipping binaries also exercised the same four openings after the sky had been opened once. The existing pass exporter flushed once per Present. A separate observer sampled the file length at approximately 1 ms and matched final byte positions to consecutive engine Present IDs after shutdown. Every stage had 100% consecutive-ID coverage. Estimated P99 before / after was 18.04 / 18.11 ms idle, 18.05 / 18.75 ms during orbit, and 18.03 / 18.30 ms in the Gallery after the last return. No sampled interval exceeded 25 ms. This observation corroborates the engine-clock comparison at coarser timing precision. The shipping trace also recorded zero opaque Gallery passes during the final idle and orbit intervals, then opaque passes on all 179 final Gallery frames. [Rejected shipping trace summary](../../../logs/pre_editor/phase-33/environment-editor-fps-01/native-before/native-summary.json) · [Final shipping trace summary](../../../logs/pre_editor/phase-33/environment-editor-fps-01/release-final/native-summary.json)

## Visual and integrity checks

- The actual Scene → Environment → Scene route returned to the same Gallery, gradient and Environments folder. The Model Editor returned to the Painted Wooden Bench's Materials page with its Daylight preview. The Material Editor round trip retained its Cube and Daylight preview, and the integrated Import Assets workspace opened and cancelled normally. The Material and import checks used build 182. Its only subsequent production change was the scene dock work rectangle. [Resized read-only engine sky opened from Model Editor](../../../logs/pre_editor/phase-33/environment-editor-fps-01/screenshots/resized-engine-environment.png)
- The maximized and resized final screenshots each had a single visible top-level native window titled **GEngine Editor**. The project sky showed six 512 × 512 sRGB sources. The assembled preview samples the full cubemap. Individual project-face inspection uses the existing 192 × 192 overview per face for orientation and dependency inspection. [Native window record](../../../logs/pre_editor/phase-33/environment-editor-fps-01/release-final/environment-editor.json)
- All 199 project asset/descriptor files and the four checked Owner preference files matched their pre-run SHA-256 values. Both identified baseline executables matched. The independent Release package contains the reviewed executable and 1,860 verified runtime files. All review-owned Editor processes exited with code 0. [Preservation and exit records](../../../logs/pre_editor/phase-33/environment-editor-fps-01/verification.json) · [Runtime package resources](../../../logs/pre_editor/phase-33/environment-editor-fps-01/resources.json)

**READY_FOR_OWNER_REQUALITY_REVIEW**
