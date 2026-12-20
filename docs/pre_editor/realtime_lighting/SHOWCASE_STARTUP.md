# Open Showcase without a scene

**Historical build.** The [editable Sandbox](SHOWCASE_EDITABLE_SANDBOX_REPORT.md) supersedes this workflow and its profile. The screenshots, hashes and results below describe the earlier build.

20 December 2026 · Owner-directed workflow update following Stage 3B acceptance

The canonical project is `C:\dev\GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject`. Its [Editor profile](Showcase/GEngine%20Showcase.geproject.editor.json) now specifies `startupFolder` as `project://Assets/Scenes/Showcase`. Opening the project stops after descriptor validation and folder enumeration, before document creation, scene resources or view restoration. The authored descriptor is unchanged. Projects without this option keep their existing startup rules.

The neutral viewport, empty Hierarchy and Properties, and scene cards share the Editor dock layout. The browser reads checksummed cached preview images without following their dependencies. A missing image shows a scene icon. Selecting a card does not admit a scene. Double-click, **Open Scene** and explicit scene URIs use the normal opening transaction. Cancellation or a failed first scene request leaves the folder available. The existing session handles subsequent switches, unsaved edits and recovery.

## Ordinary Release x64

[Solution build](../../../logs/pre_editor/unified-showcase/stage3b/startup/layout.log) · [Executable and input identities](../../../logs/pre_editor/unified-showcase/stage3b/folder/identity.json) · [Launch instructions](SHOWCASE_PROFILE.md)

| Item | SHA-256 |
| --- | --- |
| [GEngineEditor.exe](../../../bin/Development/Release/GEngineEditor/GEngineEditor.exe) | `27deac4a57914aeb8ce6cebbae41b2f8c643c5cc7b7c86596218085a2d7c51d6` |
| Canonical Editor profile | `23e093755f2b1c5a48e07f488ec5727b718fe083e16ed1e0a1e0bb3edd6c8293` |
| Project descriptor | `2e40a02663aa89d3a0792553d9fd77815096477852b8d03b2bcb867c0f6ce039` |
| Preserved Stage 3B review executable | `dce11acb4904d008dd3ef3a5cfe9b8d901a49e54634279ab3fdd88cf88c43d00` |

The Visual Studio solution built the standard GEngineEditor target with zero warnings and errors. The incoming ordinary executable had SHA-256 `acc9ba88b1528b946276dac9b21f710fc4f6fe4d1b26ef6f344ab65fadfcd772`. The historical Stage 3B release records remain unchanged. All 79 scenes, 20 lighting and visibility files, 74 staged shaders, 12 runtime libraries and the AgX table match the previous delivery. No rendering code or lighting assets changed.

## Focused verification

- [The launcher](../../../logs/pre_editor/unified-showcase/stage3b/folder/start.json) opened the [five named cards at 1280 × 810](../../../logs/pre_editor/unified-showcase/stage3b/folder/empty.png). The [project log](../../../logs/pre_editor/unified-showcase/stage3b/folder/empty.log) recorded zero managed GPU bytes before thumbnail display. The five 512 × 288 RGBA previews occupied 2,949,120 managed bytes at the first explicit request.
- [Open Scene on the Night card](../../../logs/pre_editor/unified-showcase/stage3b/folder/wideMenu.png) presented [Bistro Night](../../../logs/pre_editor/unified-showcase/stage3b/folder/night.png) with ID `b157d18e00002026`. The [log](../../../logs/pre_editor/unified-showcase/stage3b/folder/GEngine.log) records the Night High Fidelity field, compact visibility, VDC3 lighting, 32 hybrid reflection probes, native 1920 × 1080, 4× MSAA, 16× AF and zero allocation refusals. Closing retired all 2,148 compact handles.
- After restart, [Recent Projects](../../../logs/pre_editor/unified-showcase/stage3b/restart/recent.png) reopened the same canonical descriptor. The [viewport](../../../logs/pre_editor/unified-showcase/stage3b/restart/empty.png) and [log](../../../logs/pre_editor/unified-showcase/stage3b/restart/empty.log) confirm no document and no automatic Night restoration.
- Double-click opening was exercised on the [first build](../../../logs/pre_editor/unified-showcase/stage3b/startup/night.png) before the card sizing adjustment. The final run used the launcher and the ordinary no-argument executable. Visual Studio key commands and the native Open Project dialog were not separately exercised. They feed the same project-opening code. No performance qualification was repeated.

## Updated build inputs

| Source | SHA-256 |
| --- | --- |
| `GEngineEditor/src/ProjectAssetBrowser.cpp` | `d33a458514b04b7892248bfee4f2d29a046d9c6bcab257d237991458b23b861e` |
| `GEngineEditor/src/ProjectEditorHost.cpp` | `5947225f99a7f2e9247827ec0da57e458038b2d3fce856205ff5b9817aeb442c` |
| `GEngineEditor/src/ProjectEditorHost.h` | `320330baf640e9bcb50ecb843131c6471aee7158e872b09058599059ab1fba55` |
| `GEngineEditor/src/SceneLibrary.inl` | `1331279623d01a65c08a80c73cd22234f69486ee5175e1a0a7ae661b6298ec38` |
| `GEngineEditor/src/ThumbnailDiskCache.h` | `34a92252491b97ebe0302a4937c730c85681a2b1c3301f425c1dd89c61fceeb2` |
| `GEngine/include/GEngine/Project/ProjectDescriptor.h` | `4c8104241133e66ee1cde88decb6d9e2343f65eebd370efc3768d2bb4435c9a0` |
| `GEngine/src/Project/ProjectDescriptor.cpp` | `3f48f4ffca46d2c67bc6073b2b7c16cb0b6a2263e1530a3ff9ee21f0aee7e3dd` |
