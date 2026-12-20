# Unified Showcase in the ordinary GEngine Editor

**19 December 2026 · Release x64 · Local review**

The normal Editor now loads the Showcase configuration from the selected project. [Bistro Day](../../../logs/pre_editor/unified-showcase/normal-editor/manual/inspection.png) is the opening scene. Stage 3A remains pending Owner manual acceptance.

## Using Visual Studio

1. Open [GEngine.sln](../../../GEngine.sln). Select **Release x64** and **GEngineEditor** as the startup project.
2. Build and press **F5** or **Ctrl+F5**. In **Recent Projects** or **Open Project**, choose `C:\dev\GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject`. An older project under `runtime\LocalRelease` has the same display name.
3. Double-click a scene in **Project Assets / Scenes / Showcase**. The other scene folders remain available under **Scenes**.

[Open-GEngine-Showcase.cmd](../../../Open-GEngine-Showcase.cmd) starts this same [Release executable](../../../bin/Development/Release/GEngineEditor/GEngineEditor.exe) with `--project`. It retains local launch checks for another Editor, C: space and NVIDIA headroom when the utility is present. F5 and Ctrl+F5 use the normal Editor and Windows preferences without any private launcher or rendering switches.

## What changed

- **Project choice.** [ProjectDescriptor.cpp](../../../GEngine/src/Project/ProjectDescriptor.cpp) reads an optional [companion file](../../../logs/pre_editor/unified-showcase/normal-editor/GEngine%20Showcase.geproject.editor.json) installed as `GEngine Showcase.geproject.editor.json` beside the actual project. Format, version, project ID, in-project scene URI, type and size checks precede applying any settings. Missing profiles use ordinary defaults. Invalid profiles issue a warning. The profile requests compact rendering and a 1920 × 1080 initial viewport. An explicit scene selection takes priority over its startup scene. No settings are keyed to a scene name.
- **One opening path.** [ProjectEditorHost.cpp](../../../GEngineEditor/src/ProjectEditorHost.cpp) uses the same descriptor for the browser and direct launches. The Content Browser starts in the chosen scene's folder. The [viewport workspace](../../../GEngineEditor/src/SceneViewportWorkspace.inl) persists the project layout and resolution separately from the ordinary workspace. Existing display preferences still control the limiter, VSync, panels and authoring overlays.
- **Renderer.** [SceneDocumentResources.cpp](../../../GEngine/src/Project/SceneDocumentResources.cpp) passes the project preference to material preparation and frame submission. [Compact visibility and lighting](../../../GEngine/src/Renderer/CompactVisibility.inl), [hybrid reflections](../../../GEngine/src/Renderer/CompactReflections.inl) and [masked replay](../../../GEngine/src/Renderer/FrameSubmission.cpp) keep their compatibility, hardware, sample, resource and budget checks. The masked path still requires compatible High Fidelity data and at least eight eligible baked groups. Unprofiled projects keep their previous defaults. Existing diagnostics remain optional.
- **Switches.** The Editor waits for outgoing GPU work and drops preview and view-cache readers before it checks retirement. On a clean same-project switch with a large lighting field, it can release the old document first and request the saved source again on cancellation or failure. The decision uses the field size and device headroom. Edited assets, dirty documents, changed working poses and pilot sessions keep the transactional path. Showcase scratch writes protect the 20 GiB floor plus 256 MiB.
- **Build and assets.** The existing solution, dependency graph, executable-relative asset initialization and Visual Studio debugger targets already point to the ordinary build. All 328 files in the Stage 3A runtime manifest matched, including 74 shaders. The Editor uses the existing project lighting files in place. No shader fork, lighting generation or asset migration was needed.

## Verification

Visual Studio 2022 MSBuild built `GEngine.sln /t:GEngineEditor /p:Configuration=Release /p:Platform=x64` successfully. [Build log](../../../logs/pre_editor/unified-showcase/normal-editor/editor2.log) · [Build and project identities](../../../logs/pre_editor/unified-showcase/normal-editor/integration.json) · [Original inputs](../../../logs/pre_editor/unified-showcase/normal-editor/entry.json)

The [no-argument Editor process](../../../logs/pre_editor/unified-showcase/normal-editor/switch1/start.json) started in its executable directory. The test selected the [exact project in Recent Projects](../../../logs/pre_editor/unified-showcase/normal-editor/switch1/recent.png), then opened scenes through the Content Browser. The test used an isolated measurement profile, the existing camera route and timing observers. It cleared all rendering overrides. The project browser, scene switching and actual rendering ran in the ordinary executable. The desktop connector was unavailable, so the IDE keystrokes and debugger attachment were not exercised directly. The Release debugger uses `$(TargetPath)` and `$(TargetDir)`.

### Active paths

[Runtime log](../../../logs/pre_editor/unified-showcase/normal-editor/switch1/GEngine.log) · [Opening and retirement trace](../../../logs/pre_editor/unified-showcase/normal-editor/switch1/opening.csv) · [GPU accounting](../../../logs/pre_editor/unified-showcase/normal-editor/switch1/gpu-memory.csv)

| Scene | Directional draws bound | High Fidelity GPU bytes / stores | Observed behavior |
| --- | ---: | ---: | --- |
| [Bistro Day](../../../logs/pre_editor/unified-showcase/normal-editor/switch1/day1.png) | 322 | 419,045,136 / 3 | Compact masked replay shaded 17 ordinary UV groups on first open and return |
| [Bistro Night](../../../logs/pre_editor/unified-showcase/normal-editor/switch1/night1.png) | 1,591 | 2,073,651,532 / 3 | Compact visibility and materials, VDC3 lighting, 96-column stripe, 32 local probes with 5 levels |
| [Sponza](../../../logs/pre_editor/unified-showcase/normal-editor/switch1/sponza1.png) | 401 | 147,416,256 / 3 | Compatible High Fidelity stores and directional binding |
| [Sun Temple](../../../logs/pre_editor/unified-showcase/normal-editor/switch1/temple1.png) | 1,040 | 496,675,044 / 2 | Compatible High Fidelity stores and authored shadows |
| [Warehouse](../../../logs/pre_editor/unified-showcase/normal-editor/switch1/warehouse1.png) | 151 | Standard | Authored directional path retained |

All five presented at native 1920 × 1080, 4× MSAA and 16× AF. The existing Full texture detail, High shadow settings and alternative AA choices remain intact. Night's hybrid path retains up to four current-frame planar views and tests 96 then 64 columns with the 1,024 MiB reserve, 64 MiB transient and 64 MiB driver allowances. The timed run admitted 96. The 64-column fallback was not forced. This check did not count individual reflected views.

The route returned from Warehouse to [Bistro Day](../../../logs/pre_editor/unified-showcase/normal-editor/switch1/day2.png). Night released 181,671,072 bytes and all 2,148 compact handles before Sponza. The [50 ms board sample](../../../logs/pre_editor/unified-showcase/normal-editor/switch1/resources.json) peaked at 6,867 MiB used with 1,151 MiB free. Tracked allocations peaked at 6,561,231,162 bytes with zero refusals and zero live bytes at process exit.

### Measured performance

Fixed native 1080p and 4× MSAA on the RTX 3070 Laptop, driver 610.88. The [same live route](../../../tools/showcase_review/motion_test.py) used five seconds of rotation and five seconds of free navigation in each scene, uncapped with VSync off. Measurements include Editor frame starts. The [Stage 3A runs](../../../logs/pre_editor/unified-showcase/stage3a/release/) used individual launches. The [integrated run](../../../logs/pre_editor/unified-showcase/normal-editor/switch1/summary.json) visited all five in one process. Each pair shows **Stage 3A → ordinary Release**. Tail and worst times are in ms.

| Scene | Average FPS | P95 | P99 | Worst | Mean GPU MHz |
| --- | ---: | ---: | ---: | ---: | ---: |
| Bistro Day | 83.18 → 81.85 | 15.84 → 16.34 | 18.11 → 17.97 | 19.60 → 22.12 | 1,424 → 1,365 |
| Bistro Night | 34.27 → 34.21 | 33.21 → 33.24 | 34.12 → 34.34 | 34.88 → 35.44 | 1,477 → 1,488 |
| Sponza | 110.24 → 105.04 | 11.06 → 11.32 | 11.93 → 12.27 | 17.57 → 13.63 | 1,439 → 1,371 |
| Sun Temple | 78.57 → 71.57 | 14.68 → 15.64 | 15.38 → 16.31 | 17.32 → 17.17 | 1,335 → 1,259 |
| Warehouse | 249.92 → 239.14 | 6.50 → 6.56 | 7.02 → 6.93 | 8.06 → 8.38 | 1,476 → 1,394 |

Day averaged 2.67 ms in the masked pass versus 2.56 ms in Stage 3A. Day's worst interval rose 2.52 ms. Night averaged 30.33 FPS stationary and 34.21 FPS moving. Sun Temple had the largest first-run FPS drop. A [focused repeat](../../../logs/pre_editor/unified-showcase/normal-editor/focused/summary.json) at closer GPU clocks yielded 76.50 FPS, 14.93 ms P95 and 15.65 ms P99 in Sun Temple at 1,351 MHz, and 109.72 FPS, 11.03 ms P95 and 11.97 ms P99 in Sponza at 1,427 MHz. These short runs show variation with clock and sequence. They do not establish exact performance parity or a universal frame-time bound.

### Visual comparison and saved settings

- Compared each authored opening view with its [Stage 3A native reference](../../../logs/pre_editor/unified-showcase/stage3a/final/). The comparison accounts for the Editor fitting a 1920 × 1080 texture into a smaller panel. It samples every second pixel over the unobstructed client area x 430–1479, y 300–685 and bilinearly samples the corresponding reference positions. [Mean absolute RGB channel differences](../../../logs/pre_editor/unified-showcase/normal-editor/matched.json) were 0.212–0.245 on a 0–255 scale. The 95th percentile stayed below 0.49 in all five and on the Day return. This checks the displayed views, without claiming full-frame or temporal identity.
- The [isolated 60 FPS preference](../../../logs/pre_editor/unified-showcase/normal-editor/limit60/display.txt) with VSync off produced [60.00 FPS over 211 intervals](../../../logs/pre_editor/unified-showcase/normal-editor/limit60/summary.json) and persisted on exit. The ordinary Windows profile retained VSync on, its saved 165 FPS manual selection and existing authoring overlays. VSync takes priority over manual pacing. The saved global display and ordinary scene workspace files were preserved.
- The [shortcut process](../../../logs/pre_editor/unified-showcase/normal-editor/manual/start.json) ran the same executable with the normal Windows account and no GEngine environment overrides. Its [log](../../../logs/pre_editor/unified-showcase/normal-editor/manual/user.log) confirms successful presentation of [Night](../../../logs/pre_editor/unified-showcase/normal-editor/manual/user-night.png), [Sponza](../../../logs/pre_editor/unified-showcase/normal-editor/manual/user-sponza.png), [Sun Temple](../../../logs/pre_editor/unified-showcase/normal-editor/manual/user-temple.png), [Warehouse](../../../logs/pre_editor/unified-showcase/normal-editor/manual/user-warehouse.png) and the [return to Day](../../../logs/pre_editor/unified-showcase/normal-editor/manual/user-day.png). First use compiled missing shader variants in the normal account. Night again used 96 columns and hybrid reflections. The [100 ms board sample](../../../logs/pre_editor/unified-showcase/normal-editor/manual/user-memory.json) had 1,155 MiB free at minimum. C: retained over 30 GiB free. The correct project is first in Recent Projects and the ordinary Editor was left open for inspection.

## Preservation and scope

The project descriptor and all 79 original scene files matched their entry hashes, as did 11 GELM, 4 GEHF and 5 GERV files. Only the five representative scenes were opened for these checks. All 79 keep their individual settings, including scenes with other sample counts. The launch profile is the only new project file required for this integration. Keep it beside the descriptor if the project moves.

The original [Stage 3A Release identity](STAGE_3A_RELEASE_01.json) describes the private candidate with SHA-256 `33212efa07369e2ed04774a550ad30444b4887715da3f6d9734546183ea909bd`. Its executable, the accepted FramePacing and earlier review packages, the published Release and the [immutable six-pass Night reference](../BISTRO_NIGHT_OWNER_VISUAL_ACCEPTANCE.md) remain in place. The [original launcher](../../../logs/pre_editor/unified-showcase/normal-editor/before/Open-GEngine-Showcase.cmd), pre-build [development executable](../../../logs/pre_editor/unified-showcase/normal-editor/before/GEngineEditor.exe), source snapshots and normal preference backups are retained. The new development executable has SHA-256 `bf83aaf8dbd73341d5410f3b7fff61aa8afafd88c10ba6e711ff56ff794a0d08`.

No subsequent stage started. No remote publication, Phase 43 approval, lighting bake, destructive cleanup or external SSD write was performed.
