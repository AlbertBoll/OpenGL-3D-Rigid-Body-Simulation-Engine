# Editable Showcase Sandbox

20 December 2026 · Local Release x64 · Stage 3B remains Owner-accepted

Opening [GEngine Showcase](SHOWCASE_PROFILE.md) now starts a real **Untitled Sandbox** with an empty Hierarchy. Drag a shape from **Basic Shapes** onto the grid to begin. Use **Lights** or **Showcase** on the same toolbar to change folders.

![Ordinary Editor after restart with the expanded Engine Content tree and all ten shapes](../../../logs/pre_editor/unified-showcase/stage3b/sandboxRestart/owner.png)

## Project and document lifecycle

The [profile](Showcase/GEngine%20Showcase.geproject.editor.json) beside `C:\dev\GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject` opts in with `startupSandbox: true`. The `startupFolder` URI pins `project://Assets/Scenes/Showcase`. The descriptor and unrelated projects retain their own startup settings. An explicit URI wins over the default.

Project open and **New Scene** (Ctrl+N) give the existing document system a fresh scene ID, empty contents and no file URI. They follow normal world initialization, admission, viewport presentation and retirement. Neither operation restores the last document or writes a scene. The observation camera, grid, orientation axes and inspection lighting stay in the Editor. The existing docking, hierarchy, properties, gizmos, snapping and edit history remain in use.

**Save** (Ctrl+S) prompts for a name on first use. **Save As** (Ctrl+Shift+S) creates a new `.gescene` under **Project Assets / Scenes**. The serializer publishes a complete file without replacing an existing name. The first save retains the live scene ID. A named copy gets a new scene ID and keeps its object references. Ordinary saves retain external-change and lighting checks.

## Content Browser

| Source | Viewport action |
| --- | --- |
| Engine Content / Basic Shapes | Place Cube, Plane, Quad, Grid, Sphere, Cylinder, Cone, Capsule, Torus or Diamond with the existing geometry providers. Cube uses the unit Box representation. |
| Engine Content / Lights | Create a Directional, Point or Spot light. |
| Project Assets / Models | Place a compatible model through the existing placement command. |
| Project Assets / Materials | Assign a material to a compatible mesh or material slot. |
| Project Assets / Textures | Browse the existing texture registry and use supported material slots. |
| Project Assets / Scenes, including Showcase | Open the full document. Double-click, context **Open Scene**, the Properties action and viewport drops submit the scene URI. **File → Open Scene** (Ctrl+O) uses the project-local picker. |

The same inventory supplies engine materials and environments, installed collections and project-local folders. Built-in shapes require no new project assets. Saved scene previews use the existing cache. A card can show **Stale preview** while retaining its last image. The normal validation and refresh rules remain active. Browsing does not instantiate a Showcase world. Scene drops use the project identity and validated replacement transaction with unsaved-change confirmation, cancellation and recovery. They never add models to the receiving world.

## Focused checks in the ordinary Editor

The repository's window test tools drove actual mouse and keyboard interactions and captured the client area. No measurement switches or special Editor executable were used.

### A · Author, save and reopen

The [first build](../../../logs/pre_editor/unified-showcase/stage3b/sandbox-build.log) launched through the command file with [zero authored entities](../../../logs/pre_editor/unified-showcase/stage3b/sandbox/start.log). Dragging [Cube and Plane](../../../logs/pre_editor/unified-showcase/stage3b/sandbox/shapes.png) and a [Point light](../../../logs/pre_editor/unified-showcase/stage3b/sandbox/point.png) created three distinct entities. The Point light's Y translation changed from 10.45 m to 2.45 m. [Undo](../../../logs/pre_editor/unified-showcase/stage3b/sandbox/undoReal.png) restored 10.45 m and [Redo](../../../logs/pre_editor/unified-showcase/stage3b/sandbox/redoReal.png) restored 2.45 m. A Night drop on the modified Sandbox showed [Save, Discard and Cancel](../../../logs/pre_editor/unified-showcase/stage3b/sandbox/guard.png). [Cancel](../../../logs/pre_editor/unified-showcase/stage3b/sandbox/cancelled.png) kept all edits.

Ctrl+S opened [Save Scene As](../../../logs/pre_editor/unified-showcase/stage3b/sandbox/saveAs.png). An empty name was rejected. The [saved file](../../../logs/pre_editor/unified-showcase/stage3b/sandbox/savedScene.png) contained only the three authored entities and no assemblies. The first picker attempt [rejected the valid file](../../../logs/pre_editor/unified-showcase/stage3b/sandbox/reopened.png) because the relative Windows path contained backslashes. The correction uses generic UTF-8 separators before URI validation and clears old name errors on edit.

The [final solution build](../../../logs/pre_editor/unified-showcase/stage3b/sandbox-picker.log) opened an [empty Sandbox](../../../logs/pre_editor/unified-showcase/stage3b/sandboxFinal/empty.png). Ctrl+O and the [native picker](../../../logs/pre_editor/unified-showcase/stage3b/sandboxFinal/picker.png) then opened the same 5,248-byte file. Scene ID `bcfe3e29ee786a67`, all three entities and the 2.45 m translation matched. A subsequent Ctrl+S preserved the file hash. [Save As with the same name](../../../logs/pre_editor/unified-showcase/stage3b/sandboxFinal/noOverwrite.png) failed safely. Only [SandboxVerification.gescene](../../../logs/pre_editor/unified-showcase/stage3b/sandbox/created.json) and its matching generated thumbnail were removed after checking their identities.

![Reopened file with Cube, Plane and the selected Point light at Y 2.45 m](../../../logs/pre_editor/unified-showcase/stage3b/sandboxFinal/reopen.png)

### B · Open complete scenes

[New Scene](../../../logs/pre_editor/unified-showcase/stage3b/sandboxFinal/newScene.png) created ID `6a76ade152ce2c5b` with zero entities. From [Showcase](../../../logs/pre_editor/unified-showcase/stage3b/sandboxFinal/showcase.png), dragging Bistro Night onto the viewport started the [normal loading transaction](../../../logs/pre_editor/unified-showcase/stage3b/sandboxFinal/openingNight.png). The [session log](../../../logs/pre_editor/unified-showcase/stage3b/sandboxFinal/GEngine.log) and completed viewport frames establish the following results.

| Observation | Bistro Night · drag | Bistro Day · double-click |
| --- | --- | --- |
| Document under `project://Assets/Scenes/Showcase/` | `Bistro Night.gescene` | `Bistro Day.gescene` |
| Scene ID | `b157d18e00002026` | `c0495a0b1b16fccd` |
| Entities / model instances | 1,319 / 1,296 | 1,304 / 1,296 |
| Verified High Fidelity field | Bistro Night.gehf | terrace-index.gehf |
| Field GPU bytes | 1,502,263,840 | 419,045,136 |
| Managed GPU bytes at presentation | 5,805,217,838 | 5,284,212,154 |
| Allocation refusals | 0 | 0 |

Night showed illuminated shopfronts, colored lamps, café tables, the scooter and reflections. The log records 1,591 compact draws, 2,832,120 triangles, VDC3 at 76,185,632 bytes and hybrid reflections with 32 local probes. Switching to Day retired 181,671,072 visibility bytes and all 2,148 Night handles. Day showed direct sunlight, the bright pavement, blue scooter and shadowed storefront. Masked replay reported 17 ordinary UV groups. The Editor [exited normally](../../../logs/pre_editor/unified-showcase/stage3b/sandboxFinal/exit.json).

| Night after loading | Day after replacement |
| --- | --- |
| ![Night](../../../logs/pre_editor/unified-showcase/stage3b/sandboxFinal/NightReady.png) | ![Day](../../../logs/pre_editor/unified-showcase/stage3b/sandboxFinal/DayReady.png) |

### C · Restart

The same executable started [without arguments](../../../logs/pre_editor/unified-showcase/stage3b/sandboxRestart/start.json). Selecting the canonical [Recent Projects entry](../../../logs/pre_editor/unified-showcase/stage3b/sandboxRestart/recent.png) opened a [fresh Sandbox](../../../logs/pre_editor/unified-showcase/stage3b/sandboxRestart/small.png), ID `41e91c5ef3e429db`. The [restart log](../../../logs/pre_editor/unified-showcase/stage3b/sandboxRestart/owner.log) records an empty scene, zero managed texture and shadow bytes at presentation and no scene field. Neither Bistro scene reopened. Both [Showcase cards](../../../logs/pre_editor/unified-showcase/stage3b/sandboxRestart/cards.png) and [Basic Shapes](../../../logs/pre_editor/unified-showcase/stage3b/sandboxRestart/owner.png) were accessible. One ordinary Editor was left open with Engine Content expanded.

## Release and preservation

- [GEngineEditor.exe](../../../bin/Development/Release/GEngineEditor/GEngineEditor.exe) · 9,462,272 bytes · SHA-256 `0ec877947a7cf23cc57656374583fde3dede4756c24bd101a12b47c2b762b881`
- Visual Studio 2022 MSBuild built `GEngine.sln /t:GEngineEditor /p:Configuration=Release /p:Platform=x64` with zero warnings and errors. The Release project uses `$(TargetPath)` and `$(TargetDir)`. The [launcher](../../../logs/pre_editor/unified-showcase/stage3b/sandboxFinal/start.json) ran the same hash as the restart. The earlier authoring run used `9bbd679a951f00d795e9fe0cfa6a40f125efd46b7cdd89de07c32a7087474a50`.
- [Integrity record](../../../logs/pre_editor/unified-showcase/stage3b/sandboxFinal/identity.json) · all 79 original scenes, 20 lighting and visibility assets, 74 staged shaders, 12 libraries and the AgX table matched the [accepted Stage 3B delivery](STAGE_3B_RELEASE_02.json). The descriptor and review executable retained hashes `2e40a02663aa89d3a0792553d9fd77815096477852b8d03b2bcb867c0f6ce039` and `dce11acb4904d008dd3ef3a5cfe9b8d901a49e54634279ab3fdd88cf88c43d00`.
- Native 1920 × 1080, 4× MSAA, 16× AF, swap interval 0 and the existing 60 FPS cap were observed. The cap is a setting. No frame-rate qualification was run. The GPU reserve stayed at 1,024 MiB. The minimum free memory among [Night loading samples](../../../logs/pre_editor/unified-showcase/stage3b/sandboxFinal/NightMemory.json), [Night presentation samples](../../../logs/pre_editor/unified-showcase/stage3b/sandboxFinal/NightMore.json) and [Day samples](../../../logs/pre_editor/unified-showcase/stage3b/sandboxFinal/DayMemory.json) was 1,651 MiB. These samples are discontinuous. The final integrity check recorded 63.06 GiB free on the system drive.
- The branch HEAD and annotated Stage 3A tag still resolve to `001c7a0380805bbc09252a4e901cfaed816f366c`. No renderer or lighting data changes, rebake, publication, Phase 43 approval or Stage 3C work.

### Scope of verification

The final build repeated the affected picker and save checks and completed switching and restart. The initial creation gestures, transform history and dirty cancellation were exercised before the picker correction. The native Open Project dialog, Visual Studio hotkeys, model drops and material drops were checked in code only. The live run sampled two primitives, one light and the requested scenes. The five [restart cards](../../../logs/pre_editor/unified-showcase/stage3b/sandboxRestart/cards.png) displayed their cached images with **Stale preview** labels. These indicate thumbnail freshness. The Night and Day checks above use the presented viewport and active document log.

### Changed production inputs

The superseded standalone browser `GEngineEditor/src/SceneLibrary.inl` was removed. Its previous SHA-256 was `1331279623d01a65c08a80c73cd22234f69486ee5175e1a0a7ae661b6298ec38`. The external profile and repository copy match.

| File | SHA-256 |
| --- | --- |
| `GEngine/include/GEngine/Project/ProjectDescriptor.h` | `3574855f38bd1ac13ca39a2d7522862a36ba1ec3b1e9f474b861c59783e5fd0a` |
| `GEngine/include/GEngine/Project/SceneDocument.h` | `158e1def07849b1bf9bb0882612bb4b3ca7b63f94eb8ba0d7fdb15636a06fe3b` |
| `GEngine/src/Project/ProjectDescriptor.cpp` | `b666aeab774e4333408d0efe4c49402028689fe00f1918307a4a6598e9a3cd12` |
| `GEngine/src/Project/ProjectJson.h` | `1ef154b05c74ca8ae85f7d46610f30b54887c91640c467e27556293bd27783e8` |
| `GEngine/src/Project/SceneDocument.cpp` | `5cf67f18aa9d821ea47b22fdd46bea57ca115c7ac097190fbc04ef429d7144d4` |
| `GEngineEditor/src/OpeningViewport.inl` | `e783ce1930ee6df11e9f64000254c3bc88c0943a325ee16ec448755008e2390d` |
| `GEngineEditor/src/ProjectAssetBrowser.cpp` | `eab00c349a0e8e5ee15aa1bc39bb25572763fda80d23e0c3eb71dab8a05e6d75` |
| `GEngineEditor/src/ProjectBrowser.cpp` | `32bafcead2a1f0f837dac45f45a0c9ba73831264726050d658183e29049d0da3` |
| `GEngineEditor/src/ProjectEditorHost.cpp` | `ff4f9e14cbb0991d4be19a7a3ab53a50b487339c0ecf7bfcfb38fe14ac661ba6` |
| `GEngineEditor/src/ProjectEditorHost.h` | `51cebbb4a40f58fe58cabc6e55cff4e6394e41b7d3ad5fc62e2d6b0ea1208a61` |
| `GEngineEditor/src/SceneThumbnails.inl` | `4f5ebab73646eb82db206cf6cf24511f13f4e23edd4612f22edd8b1b5861f718` |
| `GEngineEditor/src/SceneViewportWorkspace.inl` | `19799483da10cf738ce6e5ae04356f2e55acb909b339a090f6cab4f92c76f64b` |
| `docs/pre_editor/realtime_lighting/Showcase/GEngine Showcase.geproject.editor.json` | `ad7ec5664bf494509acbddf07cca523d1bf88f2d06d29cd76219f988e955cf90` |
