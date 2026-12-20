# Global Shadow Filter remediation

20 December 2026 · Integrated Stage 3B · Ordinary GEngineEditor Release x64

## Why a new scene ignored the world filter

World Settings already submitted the chosen filter through the rendering quality transaction. The document stored it in `view.shadowFilter`. Light placement used the regular component defaults. Render extraction copied each light's shadow settings, and frame submission already gave named world filters precedence.

The gap was in the Editor. Both the initial view and subsequent frames copied the world filter **only inside `SceneDocument::ApplyLocalProbe`**. A plain scene without a local probe or an indirect receiver skipped that call. Its frame descriptor retained Per Light, so editing the individual light worked while changing the world did nothing. Reloading the same scene took the same path. No shader or stale shadow texture was needed to explain the failure.

## Behavior and persistence

Both Editor paths now supply the filter with resolution and memory budget. The document still validates rendering changes before committing them. Resolution, depth admission, shadow bias, resource retirement, masked replay and shader algorithms retain their existing contracts.

| World setting | Light set to Use World | Explicit Force option |
| --- | --- | --- |
| Per Light | Existing `light.shadow.filter`, default Profile | Selected light mode |
| PCF, Contact Hardening or Hard | Named world mode, including on older lights | Selected light mode |

Properties and frame submission use the same component function. **Effective filter** drives the source and kernel controls. **Advanced → Submitted filter** comes from the active owner's packed shader input. A change of owner or filter logs the selected mode, depth map size, updated projections and lit receiver paths bound in that view. This is submission evidence, separate from the captured image.

The optional `light.shadow.filterOverride` is written only for a forced mode. Returning to Use World removes the exception. The original filter survives both operations. The 79 protected scenes contain 33 stored light filters (25 PCF, 8 Contact Hardening). Only Night supplies a named world setting and it has no dynamic lights. The serializer retains the legacy fields and the existing lightmap normalization excludes receiver filtering.

## Production changes in this correction

| File | Change |
| --- | --- |
| `GEngine/include/GEngine/Component/RenderComponents.h` | Optional exception, validation and shared resolution |
| `GEngine/src/Project/SceneDocument.cpp` | Read and write the optional light mode |
| `GEngine/src/Project/SceneDocumentResources.cpp` | Remove world filter ownership from probe setup |
| `GEngineEditor/src/OpeningViewport.inl` | Supply the setting to the first frame |
| `GEngineEditor/src/ProjectEditorHost.cpp` | Live views, world help, single and group Properties, submission diagnostics |
| `GEngine/include/GEngine/Renderer/FrameSubmission.h` | Owner filter and lit receiver statistics |
| `GEngine/src/Renderer/FrameSubmission.cpp` | Resolve precedence before packing and report the shader inputs and receiver paths |

The [integrated manifest](../../../pre-editor-checkpoints/stage-3b-integrated-checkpoint.json) covers the wider Stage 3B production changes, including the Sandbox and the VDC3 implementation.

## Focused ordinary Editor checks

The repository's window tools drove mouse and keyboard input in the ordinary [Release process](../../../logs/pre_editor/unified-showcase/stage3b/shadow/start.json), launched through `Open-GEngine-Showcase.cmd` with only the project argument. The [empty Sandbox](../../../logs/pre_editor/unified-showcase/stage3b/shadow/empty.png) had no probe or indirect field. Cube and Plane came from Basic Shapes. World Settings selected Contact Hardening before creating Directional, Point and Spot from Lights. Enabling Cast Shadow admitted all three immediately with Use World. The test used an 11° sun and radii of 0.34 m and 0.32 m to make the penumbrae visible.

| World selection | Submitted Directional / Point / Spot | Bound lit path for this scene |
| --- | --- | --- |
| Hard | Hard / Hard / Hard | Profile |
| Per Light | Profile / Profile / Profile | Profile |
| PCF | PCF / PCF / PCF | Profile |
| Contact Hardening | Contact Hardening on all three | Complete |
| PCF with Directional forced Hard | Hard / PCF / PCF | Profile |
| Contact Hardening with that override | Hard / Contact Hardening / Contact Hardening | Complete |

The [Editor log](../../../logs/pre_editor/unified-showcase/stage3b/shadow/GEngine.log) records owner slots 0, 2 and 4 at 4096, 4096 and 1024 px. All switches on stationary geometry reported zero updated projections. The active shader receives the mode in the frame block. The profile program can execute several kernels. In `pbr_cascade_shadow.frag`, Profile and PCF share the Directional 3×3 kernel and the Spot kernel radius. Point uses 20 samples for Profile and 8 for PCF. Hard uses one comparison. Contact Hardening uses blocker search and a finite source, with hard behavior at zero size.

### What changed on screen

Compared lossless 2560 × 1360 client captures at fixed view and exposure, with a native 1920 × 1080 render target, 4× MSAA and 16× AF. [Pixel comparisons](../../../logs/pre_editor/unified-showcase/stage3b/shadow/matched.json) count any RGB change after viewport presentation. The two crops exclude the toolbar, cursor and light gizmos.

| Comparison | Changed pixels | Peak channel difference |
| --- | ---: | ---: |
| Directional [Hard](../../../logs/pre_editor/unified-showcase/stage3b/shadow/sunHard.png) → [Contact Hardening](../../../logs/pre_editor/unified-showcase/stage3b/shadow/sunReturn.png) | 3,369 / 77,700 | 68 |
| Directional PCF → Hard | 722 / 77,700 | 49 |
| Directional Profile → PCF | 0 / 77,700 | 0 |
| All three Hard → Contact Hardening | 7,157 / 174,460 | 58 |
| All three Profile → PCF | 592 / 174,460 | 7 |
| Directional override removed after reopen | 3,295 / 174,460 | 58 |

The directional shadow softened toward the end of the cube's shadow. Returning to the original filter matched exactly. The three-light comparison used the unselected return image, excluding the first frame with the selected Spot cone overlay.

**Save and reopen passed.** Undo and Redo reproduced the inherited and forced crops exactly. Ctrl+S created `ShadowFilterVerification.gescene` with ID `52bc51a695e91e8c`, five entities and exactly one exception. After New Scene and Ctrl+O, the [reopened Properties](../../../logs/pre_editor/unified-showcase/stage3b/shadow/reopenDetails.png) showed Force Hard, effective Hard and submitted Hard against a Contact Hardening world. The other two owners submitted Contact Hardening. The saved and reopened shadow regions matched exactly. [Use World](../../../logs/pre_editor/unified-showcase/stage3b/shadow/restored.png) restored the current world mode immediately and the next save omitted all exceptions.

## Showcase compatibility and delivery

- **Bistro Day** opened by double-click as `c0495a0b1b16fccd` with 1,304 entities, `terrace-index.gehf` and a 4096 px sun. Moving from [Per Light](../../../logs/pre_editor/unified-showcase/stage3b/shadow/dayControls.png) to [Contact Hardening](../../../logs/pre_editor/unified-showcase/stage3b/shadow/dayContact.png) selected finite-sun masked replay for 17 ordinary UV groups and retained 322 static draws. The frame log reported zero updated projections. The viewport crop changed at 36,469 of 671,830 pixels. Dropping Night prompted [Save, Discard and Cancel](../../../logs/pre_editor/unified-showcase/stage3b/shadow/unsavedDay.png). Only the temporary Day setting was discarded.
- **Bistro Night** opened as `b157d18e00002026` with 1,319 entities and `Bistro Night.gehf`. The [viewport](../../../logs/pre_editor/unified-showcase/stage3b/shadow/Night.png) showed the illuminated café and colored string lights. Compact visibility submitted 1,591 draws. VDC3 and hybrid reflections with 32 local probes and planar visibility were active. Night has zero dynamic shadow owners.
- Both scenes presented with zero allocation refusals. Lowest sampled free GPU memory during opening was 2,234 MiB for Day and 1,581 MiB for Night. The 1,024 MiB reserve stayed enabled. Shutdown retired 181,671,072 compact bytes and 2,614 handles and returned exit code 0. C: had about 63 GiB free.
- [Integrity checks](../../../logs/pre_editor/unified-showcase/stage3b/shadow/integrity.json) matched all 79 original scenes, 20 lighting and visibility files, 74 runtime shaders, 12 libraries and the AgX table. The pre-existing extra `basic.gescene` remained untouched. Only the disposable test scene and its preview were removed after checking hashes, ID and URI. The launcher reopened an [empty editable Sandbox](../../../logs/pre_editor/unified-showcase/stage3b/shadowReview/owner.png) with Basic Shapes visible.

## Build identity and limits

Visual Studio 2022 MSBuild built `GEngine.sln /t:GEngineEditor /p:Configuration=Release /p:Platform=x64` with [zero errors and zero warnings](../../../logs/pre_editor/unified-showcase/stage3b/shadow-build.log). The VS debugger uses `$(TargetPath)`. The command file and both test launches used `bin/Development/Release/GEngineEditor/GEngineEditor.exe`. No measurement switches were set. The saved limit was 60 FPS and swap interval 0. No display preference was changed.

**Final executable SHA-256** `cc014c3996b44496ac64c930f816f1d423ae4728ceaebdf38a2dc7113ca4937e` (9,464,320 bytes). The [acceptance record](../active/STAGE_3B_INTEGRATED_OWNER_ACCEPTANCE_01.json) separates prior review builds and this remediated binary.

This was a functional check of live rendering, serialization and scene replacement. The log observes frame submission and program selection on the CPU. The image comparison verifies the displayed result. Individual GLSL instructions were not traced. Single-light overrides were exercised in Properties. Group selection uses the same resolver and edit transaction and was not separately exercised. No old scene was saved, no lighting was regenerated, and performance qualification was not repeated. The [remaining targets](ARCHITECTURE_PLAN.md) include lighting cost and frame-time tails. Stage 3C is unstarted. Phase 43 remains **REJECTED & UNPUBLISHED**.
