# Local Release baseline integration

**14 December 2026 · Standard Release | x64 · Scoped Provisional Owner PASS**

## Owner decision

The Owner provisionally approved the standard Visual Studio Release | x64 Editor with SHA-256 `1396fdba8062d3f79883827c30eb28cb6063036f62bd10b28535ca1a63de39e3`. The ordinary integrated source tree and standard build are the current development baseline. The Owner authorized a commit, annotated tag `pre-editor-local-release-baseline-provisional` and push to `origin/pre-editor/refactor`. Phase 43 remains **rejected and unpublished**. No historical gate, failure, exception or separate acceptance has changed.

**Build identity.** The build record and the recorded session both identify the approved 8,700,416-byte executable from 15:21:31 local time. At publication the installed file had the same size, a later timestamp of 15:43:39 and SHA-256 `86c9840caf661c283ad75dddfa7a6c3e18be5853e9825844296dfe92f2c50f76`. The four libraries also changed. All 968 recorded source files, the solution and five project files, 12 DLLs and 281 staged asset and startup files still matched. The later executable is outside this PASS. No separate copy of the exact reviewed executable was located in the worktree. The source checkpoint preserves its recorded identity. Rebuilding does not guarantee byte-identical output.

The [controlling roadmap](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md#current-development-baseline) records the five proposed architecture requirements. All [open requirements](#open-requirements) remain in force. No accepted checks were rerun. The following findings refer to their original builds. Links to local logs, projects, private archives and captures require the retained external files.

## Reviewed result

**Two consecutive Sponza → Bistro → Sponza cycles completed in one Editor process.** All four scene drops reached a rendered frame. A separate Escape check restored Sponza. Switches took 64–79 seconds on this machine, and thumbnail rendering can still run out of room.

The Owner rejected the previous Local Release for intermittent scene drops. This review supersedes that handoff. The [scoped interaction PASS](EDITOR_INTERACTION_REGRESSION_OWNER_REVIEW.md#owner-decision) remains attached to its original candidate. Phase 43 remains rejected and unpublished.

The [standard installation path](../../bin/Development/Release/GEngineEditor/GEngineEditor.exe) is reused by subsequent Visual Studio builds.

## Open the local baseline

In Visual Studio select **GEngineEditor** and **Release | x64**, or start `bin/Development/Release/GEngineEditor/GEngineEditor.exe`. The [Project Browser](../../logs/pre_editor/local-release-baseline/browser/home.png) opens without arguments. Select **Open Project** and choose [GEngine Showcase.geproject](../../runtime/LocalRelease/GEngine%20Showcase/GEngine%20Showcase.geproject). The equivalent direct launch from this worktree is

```powershell
& ".\bin\Development\Release\GEngineEditor\GEngineEditor.exe" --project ".\runtime\LocalRelease\GEngine Showcase\GEngine Showcase.geproject"
```

This is a separate writable project. Sponza opens first. In the Content Browser, drag **Project Assets → Scenes → Bistro → Integrated Appearance** into Sponza's viewport. For the return, drag **Project Assets → Scenes → Sponza → Atrium - Native Reference** into the viewport. You can drag while a preview is loading or unavailable. The loading screen shows the target scene and when Escape can cancel. Camera positions and panel layouts follow your profile. **Gizmo visibility → Transform gizmos** defaults on. An existing off preference disables handles and their shortcuts. No preferences were reset. The first visit may need to generate several GiB of texture data.

## Why the earlier build sometimes ignored a scene drop

The [Owner's log](../../logs/pre_editor/scene-switching/entry/GEngine.log) showed Bistro binding 127 draws, then multiple preparations of the Sponza map without a corresponding 401-draw bind. Map loads can also belong to previews. Those log lines alone cannot identify which of the Owner's gestures reached the loader.

I reproduced the reverse path with the [installed Editor at entry](../../logs/pre_editor/scene-switching/entry.json), SHA-256 `c5a16d1c9bac32e5072f960b61c8b1a0983f09f31b3f7ef532e715c18ea507e7`. This executable differed from the preceding handoff. The 968 compared source files matched that handoff. In a detached copy I changed only the startup URI to begin in Bistro. The existing loading trace ran only for diagnosis. All [desktop actions](../../logs/pre_editor/scene-switching/repro/actions.csv), the [loader trace](../../logs/pre_editor/scene-switching/repro/opening.csv), [console](../../logs/pre_editor/scene-switching/repro/console.log) and [exit](../../logs/pre_editor/scene-switching/repro/run.json) are retained.

| Local time | Attempt on the rejected build | Outcome |
|---|---|---|
| 15:05:11 | Drag [Sponza while its preview was loading](../../logs/pre_editor/scene-switching/repro/card1.png) | No request marker. [Bistro remained visible](../../logs/pre_editor/scene-switching/repro/action1.png). Preview lightmap preparation alone took 2.69 s on the UI thread, spanning the gesture. |
| 15:05:31 | Drag again with the [preview partly uploaded](../../logs/pre_editor/scene-switching/repro/card2.png) | [Accepted](../../logs/pre_editor/scene-switching/repro/action2.png). [Static-lighting admission failed](../../logs/pre_editor/scene-switching/repro/refusal2.png) before deserialization completed. The old scene remained usable. |
| 15:06:13 | Drag from the previous coordinates after the refusal | [Diagnostics had replaced the Content Browser](../../logs/pre_editor/scene-switching/repro/afterError.png). This motion started outside a card. No request was expected or counted as an accepted drop. |
| 15:07:18 | Reselect Content Browser, wait for the preview to reach its own memory limit, then drag the [unavailable preview](../../logs/pre_editor/scene-switching/repro/failedCard.png) | The same card was [accepted](../../logs/pre_editor/scene-switching/repro/afterDrag.png) with the preview released. [Sponza rendered](../../logs/pre_editor/scene-switching/repro/afterReverse.png) after 97.4 s. The loader backed up 173 outgoing images and published the new scene. |

On the second attempt, the trace's preview release marker still showed 6,499,033,674 managed bytes. The previous scene alone used 4,770,058,020. The loader had moved the partial preview document into a donor to reuse textures. That kept about 1.61 GiB and a second lightmap alive while the new document asked for a third lighting generation. The allocator correctly required room for the payload, its transient upload and the device reserve. Outgoing shadow retirement previously ran only on a later material request. The first refusal happened earlier. The diagnostic run found no first-viewport failure or indefinite resource leak in this path.

## Corrections in the ordinary Editor

* [Scene cards](../../GEngineEditor/src/ProjectAssetBrowser.cpp) still use project-scoped identities. A drop now accepts a real left-button release on the first frame over the image. ImGui normally requires a previous frame over the same target. If the event queue delivered the whole motion and release before a payload existed, only the deactivated scene card can finish the gesture on an unobstructed image after the drag threshold. Existing edit-mode, toolbar, project, file and unsaved-change checks apply. An already-open scene or invalid destination now gives feedback.
* [Thumbnail preparation](../../GEngineEditor/src/ThumbnailPreparation.h) reads, hashes and validates baked inputs on the existing cancellable worker. The [map reader](../../GEngine/src/Renderer/DirectionalLightmap.inl) hands off validated data once. Graphics publication checks identity, combined allowance, current device headroom and storage as before. The thumbnail job uses the existing 256 MiB maximum job envelope. The regular scene loader reads its own current inputs. A card can still report that it could not render its own preview. Its tooltip now explains how to open the scene.
* [Preview retirement](../../GEngineEditor/src/ThumbnailService.cpp) cancels and drains scene-card work. It releases the partial document and private preview renderer before explicit admission. [Scene opening](../../GEngineEditor/src/SceneOpening.inl) still retains verified matching textures from the live document. [Frame submission](../../GEngine/src/Renderer/FrameSubmission.cpp) releases the outgoing redrawable shadow depths and per-view selection scratch under the loading screen before loading the map. Rollback redraws using the normal shared workspace. The opening Spot page is reserved once while pending environment work yields.
* [The host](../../GEngineEditor/src/ProjectEditorHost.cpp) names the scene, shows the current stage, uploaded and rollback MiB, and when Escape is available. A failed or cancelled switch identifies the retained scene and returns to its cards. The ordinary log distinguishes opening, restoration, refusal and presentation. The latter follows the frame swap, with the current managed GPU totals. No fault injection, executable overlay or custom renderer is involved.
* Existing 3 GiB rollback storage, verified exact-byte transfers, allocator limits, lighting headroom, HDR environment products, High shadows, authored 4× MSAA, baked validity checks and physics backends remain in place. The same rules apply to all projects and scenes.

## Two consecutive round trips on the reviewed Release

I used [one ordinary Editor process](../../logs/pre_editor/scene-switching/cycles/run.json), PID 17292, with an empty cache profile, copies of the Owner's display and workspace preferences and the detached Showcase with its original Sponza startup. No product environment overrides were set. I used the physical [mouse and keyboard](../../logs/pre_editor/scene-switching/cycles/actions.csv) and compared viewport captures with the [runtime log](../../logs/pre_editor/scene-switching/cycles/console.log). A switch is counted as complete only after the new viewport rendered and the frame was presented. These are all five scene drags in the new process. No failed switch was discarded or retried.

| Start → end | Scene and request state | Result | Managed MiB at presentation | Peak sampled rollback GiB |
|---|---|---|---:|---:|
| 15:21:43 → 15:22:46 | [Cold startup](../../logs/pre_editor/scene-switching/cycles/cold.png), no drag | [Sponza](../../logs/pre_editor/scene-switching/cycles/s0.png), 401 baked draws | 6,004.07 | 0 |
| 15:23:34 → 15:23:43 | [Bistro loading preview](../../logs/pre_editor/scene-switching/cycles/cancelCard.png), Escape during [opening](../../logs/pre_editor/scene-switching/cycles/pendingCancel.png) | [Cancelled as requested](../../logs/pre_editor/scene-switching/cycles/cancelUI.png), Sponza retained | — | 0.06 |
| 15:24:39 → 15:25:58 | 1 · Sponza → Bistro, quick drag from [unavailable preview](../../logs/pre_editor/scene-switching/cycles/b1card.png) | [Bistro](../../logs/pre_editor/scene-switching/cycles/b1.png), 127 draws in 79 s | 4,572.41 | 2.71 |
| 15:26:48 → 15:27:58 | 1 · Bistro → Sponza, [loading preview](../../logs/pre_editor/scene-switching/cycles/cardS1.png) | [Sponza](../../logs/pre_editor/scene-switching/cycles/s1.png), 401 draws in 70 s | 5,998.60 | 2.73 |
| 15:28:16 → 15:29:20 | 2 · Sponza → Bistro, fast release during [preview preparation](../../logs/pre_editor/scene-switching/cycles/cardB2.png) | [Bistro](../../logs/pre_editor/scene-switching/cycles/b2.png), 127 draws in 64 s | 4,547.96 | 2.71 |
| 15:29:50 → 15:30:59 | 2 · Bistro → Sponza, [partially loaded preview](../../logs/pre_editor/scene-switching/cycles/cardS2.png) after about 14 s | [Sponza](../../logs/pre_editor/scene-switching/cycles/s2.png), 401 draws in 69 s | 5,998.60 | 2.55 |

* **Rollback and input.** Escape was sent with [two files open](../../logs/pre_editor/scene-switching/cycles/cancel-park.json). The one-second sampler caught one before closure. [The restored view](../../logs/pre_editor/scene-switching/cycles/afterCancel.png) matched the startup image in all 473,000 compared scene pixels. The [scene cards returned](../../logs/pre_editor/scene-switching/cycles/tab.png). Focusing the Content Browser still [clears the selected object](../../logs/pre_editor/scene-switching/cycles/focusBefore.png) under the existing independent-panel rule. I selected the decal again and verified the [contour](../../logs/pre_editor/scene-switching/cycles/reselected.png) and [Properties](../../logs/pre_editor/scene-switching/cycles/reselectName.png) before switching. The final return also allowed [selection](../../logs/pre_editor/scene-switching/cycles/selectedS2.png) and [inspection](../../logs/pre_editor/scene-switching/cycles/propertiesS2.png).
* **Editing and validity.** In Bistro I [picked the scooter](../../logs/pre_editor/scene-switching/cycles/select1.png), used T with 0.10 on X, then Undo, Redo and Undo. Properties showed [0.00](../../logs/pre_editor/scene-switching/cycles/baseT.png), [6.25 local units](../../logs/pre_editor/scene-switching/cycles/editT.png) after Redo and [0.00 again](../../logs/pre_editor/scene-switching/cycles/restoredT.png). The parent scale is 0.016, giving 0.10 m in the world. The [moved gizmo](../../logs/pre_editor/scene-switching/cycles/moved1.png) and [stale warning](../../logs/pre_editor/scene-switching/cycles/stale.png) appeared. Both Undo operations restored the 127 bound draws. No edit was saved.
* **Image and allocation checks.** [Comparisons](../../logs/pre_editor/scene-switching/validation.json) used a fixed 473,000-pixel region away from the FPS text. The two Bistro views matched exactly, as did the [selected scooter](../../logs/pre_editor/scene-switching/cycles/select2.png) in a separate 142,072-pixel region. Four pixels on the first Sponza return and 23 on the second differed from startup by at most one code value. The shadow allocation stayed at 320 MiB. Material textures were 5,120.00 MiB in Sponza and 3,680.17 MiB in Bistro on every visit. The process-wide refusal counter rose from zero to one by the first Bistro presentation, in the interval that included the unavailable preview, and stayed at one. It does not identify the individual allocation. No scene request on this build was refused.
* **Remaining limits.** The [loading screen](../../logs/pre_editor/scene-switching/cycles/progressB1.png) shows data moving, but these are still long operations. The full scene's initial baked input check can occupy the graphics thread for about two seconds before transfers. A preview may remain unavailable if two large scenes cannot coexist. Explicit opening can still fail safely if the actual stores or verified rollback files cannot fit. This run checked cancellation and normal handoff. I did not force disk failure, a driver reset or a first-frame failure. Two cycles show no accumulating managed memory at presentation. They do not establish long-run reliability on every adapter.

The [one-second storage samples](../../logs/pre_editor/scene-switching/cycles/storage.csv) reached a low of 83.22 GiB free. Temporary switch files returned to zero after cancellation and after every completed transition. Both Editor visits exited with code zero.

## Build and preservation

Visual Studio 2022 Community MSBuild 17.14.51 [rebuilt the standard Editor target](../../logs/pre_editor/scene-switching/rebuild.log) and its dependencies in 9 min 25.97 s with **0 warnings and 0 errors**.

```powershell
MSBuild.exe GEngine.sln /t:GEngineEditor:Rebuild /p:Configuration=Release /p:Platform=x64 /m:4 /nr:false
```

The [installed build record](../../logs/pre_editor/scene-switching/install.json) identifies the executable, libraries and [15 changed source files](../../logs/pre_editor/scene-switching/install.diff) relative to the preceding local integration. The 12 Editor DLLs and 281 runtime assets and startup lists matched. The unmodified scene bindings below still apply. The [incoming installation and previous review](../../logs/pre_editor/scene-switching/entry/prior.zip), [source backup](../../logs/pre_editor/scene-switching/entry/sources.zip) and [submission sources](../../logs/pre_editor/scene-switching/entry/cache-source.zip) supplement the earlier recovery chain.

[Cleanup](../../logs/pre_editor/scene-switching/cleanup.json) reclaimed 13.53 GiB on C, from 86.11 to **99.64 GiB free**. The [verified inventory](../../logs/pre_editor/scene-switching/disposable.json) contained 5,015 disposable Showcase files, 981 files in two test profiles and 307 compiler intermediates. Every original Showcase file matched its recorded SHA-256. I rechecked the installed products, DLLs, asset bindings and changed sources after cleanup.

## Earlier Bistro and light editing review (superseded)

The following diagnosis, previous fixes, checks and disk figures belong to the rejected handoff from 14:25:12, SHA-256 `ab7b9afadb7dda9de3fddc4d48b9bf78fef0ab579ca34cfafe8bb11c73d48318`. It exercised a single forward switch. The round trips above replace its scene-switching evidence. The light dependency rule and the remaining lighting and shadow limitations still apply.

### Previous forward-switch failure

The Owner dragged **Project Assets → Scenes → Bistro → Integrated Appearance** into Sponza's viewport. The [Owner log](../../logs/pre_editor/bistro-scene-drop/entry/GEngine.log) recorded repeated resource preparation while Sponza remained active. The previous local review started Bistro directly and measured 127 bound draws. That left the transition untested. The [earlier interaction review](EDITOR_INTERACTION_REGRESSION_OWNER_REVIEW.md) checked Sponza editing under the explicit 64 MiB ceiling. The ordinary installation uses the automatic tier.

For reproduction I used the Editor installed at entry, SHA-256 `b9fe76f31a2d8b6313efb8cee6f055bc201d0a0c632f7f87304b3e68623fdfb5`. Its source inputs matched the previous integration. I used a detached copy of all 5,015 Showcase files and an isolated copy of the display, layout and camera settings. The [card drag](../../logs/pre_editor/bistro-scene-drop/repro/shown.png) reached the scene loader. After [loading began](../../logs/pre_editor/bistro-scene-drop/repro/loading.png), the allocator [refused storage for an image and its mip levels](../../logs/pre_editor/bistro-scene-drop/repro/refusal.png). [Sponza stayed active](../../logs/pre_editor/bistro-scene-drop/repro/still.png). The existing loading trace was enabled only for this reproduction.

* The [trace](../../logs/pre_editor/bistro-scene-drop/repro/opening.csv) recorded 6,422,455,538 managed bytes and 1,148,156 KiB of reported free video memory at planning time. The outgoing scene, preview and incoming document could overlap. The planner allowed about 1,121 MiB of growth. The allocator kept 1,024 MiB in reserve while more than 32 MiB of static lighting was live, leaving about 97 MiB at that sample. The texture path recorded one refusal before the planner requested outgoing storage retirement.
* The project-scoped payload in `ProjectContent::AcceptSceneDrop` reached the host's scene request and deserialization. Picking, transform handling and lightmap validity were outside the failing step. The [previously reviewed host](editor_interaction/source/GEngineEditor/src/ProjectEditorHost.cpp) matched the host at entry. No new input handler or special scene route was needed.
* [SceneOpening.inl](../../GEngineEditor/src/SceneOpening.inl) now plans and rechecks against `GpuMemoryCharge::AvailableForNewStore()`, including after each retirement. The existing allowance for the first Spot shadow page, shadow-cache retirement, bounded verified backing of exclusive outgoing images, rollback and final allocator admission remain in place. Shared images, selection workspace, physical rendering settings, lighting assets, Jolt and Native code are unchanged. Exceptional shortages can still reject a switch.

### Keeping the previous scene recoverable

The [first rebuild](../../logs/pre_editor/bistro-scene-drop/build.json) got past the original allocation failure, then [exhausted the rollback allowance](../../logs/pre_editor/bistro-scene-drop/release/result.png) as the incoming textures accumulated. Sponza was restored. The [Editor diagnostics](../../logs/pre_editor/bistro-scene-drop/release/memory.png) showed 5,120 MiB of Sponza material textures alone. The 72 large texture base cache entries had distinct pixel digests.

[SceneOpeningResidency.h](../../GEngineEditor/src/SceneOpeningResidency.h) now omits the fourth byte of a private rollback slice only when every RGBA texel in that slice has alpha 255. It reads back the file, expands the bytes and compares every byte with the GPU readback before exchanging that image. The restore path uses the same decoder. Other RGBA slices, two-channel material data and native blocks remain byte-for-byte copies. Each eligible slice takes 25% less space on disk. The 3 GiB limit, 2 MiB transfer slices, original GPU formats, mips, shared ownership guards and delete-on-close files are unchanged.

The next build got through the textures but [ran out of room for the sky](../../logs/pre_editor/bistro-scene-drop/adjusted/result.png) with [39 temporary files](../../logs/pre_editor/bistro-scene-drop/adjusted/switch-samples.csv). [Environment processing](../../GEngine/src/Renderer/EnvironmentProcessing.cpp#L399) allocates a six-face 2048² RGB16F cube with mips after the scene handoff. By then it was too late to release more outgoing images.

The [host](../../GEngineEditor/src/ProjectEditorHost.cpp) now calls `AdmitOpeningEnvironments` before that handoff. The existing worker reads the unique pending sky and local probe records. The estimate skips reusable HDR products with matching source revision and sizes. It includes persistent products with room for four-channel storage of RGB16F, lookup tables and the largest single transient source and transfer. It guides retirement only. Each actual allocation still has to pass the allocator's checks.

### When a light edit changes the bake

The [stored Sponza map](../../runtime/LocalRelease/GEngine%20Showcase/Assets/Directional%20Lightmaps/Atrium-contactF.gelm) records one contributing Daylight sun. All 23 Point Lights were disabled in its source. I reproduced the false invalidation with [lamp_light_1st_floor_01 disabled](../../logs/pre_editor/bistro-scene-drop/repro/point.png). Changing its intensity from 0.018 (shown as 0.02) to 0.24 [dropped the entire bake](../../logs/pre_editor/bistro-scene-drop/repro/stale.png). [Undo restored it](../../logs/pre_editor/bistro-scene-drop/repro/GEngine.log).

The previous comparison included unrelated authored light properties and transforms. The [baker](../../tools/irradiance_bake/snapshot.py#L337) evaluates the active static light set for bounced illumination. For a contributing Point Light, energy is `intensity × 4π × 80`. Range and fade start control attenuation. The renderer evaluates direct lighting and its shadow maps live.

The [document](../../GEngine/src/Project/SceneDocument.cpp#L470) now compares the effective inputs in the embedded and edited scenes by ID. A revision triggers that comparison. The input values determine validity. The [host](../../GEngineEditor/src/ProjectEditorHost.cpp) uses the same pose dependencies during a staged transform. The existing checks on external input hashes and draw geometry still apply. This rule uses no scene names, project IDs or light names.

| Change | Expected effect on a current bake |
|---|---|
| Disabled, zero-intensity, invisible, layer-excluded or movable light, including a Dynamic or Kinematic ancestor | Preserve while excluded. A change to the contributing set invalidates the map. A disabled light emits no live light. An enabled movable light can affect direct lighting while remaining outside the bake. |
| Active static Point, Spot or Directional | Color, intensity and the Cast Shadow flag feed transport. Enabling a previously absent static emitter or disabling a contributing one changes the result. |
| Point and Spot | Position, range and distance falloff matter. Spot direction and cone angles also matter. Point rotation alone is irrelevant. |
| Directional | Orientation and source angle matter. Position alone is irrelevant. |
| Runtime shadow tuning | Keep the bake for changes to quality, filtering, local source radius or Spot map resolution, bias and PCF radius. The Spot angular curve is also runtime-only. |
| Shared geometry or parent | Retain every transform component needed by static geometry or a contributing descendant. Restore a valid map when the inputs match again. |

### Live shadow changes under pressure

The first rebuild also accepted **Cast Shadow** on an active Point Light before trying to allocate its six 4096 × 4096 depth layers. The [allocation then failed](../../logs/pre_editor/bistro-scene-drop/release/shadowActive.png) and the viewport retained an old frame. [SceneDocumentResources.cpp](../../GEngine/src/Project/SceneDocumentResources.cpp), the Editor host, [FrameSubmission](../../GEngine/src/Renderer/FrameSubmission.cpp) and [ShadowPool](../../GEngine/src/Renderer/ShadowPool.cpp) now reserve the matching owner, resolution, layer count and, for Directional, view before publishing a new or resized shadow on a visible light. Matching storage is reused. A refused edit leaves the previous settings in place. No implicit lower resolution, disabled shadow, larger budget or reduced driver reserve was used.

### Validation on the previous build

I used [ordinary Release](../../logs/pre_editor/bistro-scene-drop/standard/run.json) with a detached Showcase copy, an isolated profile, real [mouse and keyboard input](../../logs/pre_editor/bistro-scene-drop/standard/actions.csv) and no product environment overrides. The [console log](../../logs/pre_editor/bistro-scene-drop/standard/console.log) records the stale warnings and bound draws. [Verification](../../logs/pre_editor/bistro-scene-drop/validation.json) covers binary identities, saved transforms, 20 image comparisons and clean exit codes. Pixel counts below use a difference greater than 8 out of 255 in any RGB channel. Identical means every channel matched exactly.

| Action | Observed result |
|---|---|
| Sponza navigation and object edit | Right mouse movement changed the [camera](../../logs/pre_editor/bistro-scene-drop/standard/cameraTwo.png). The [outline](../../logs/pre_editor/bistro-scene-drop/standard/outline.png) appeared. T and numeric input moved the selected column from [−8.08](../../logs/pre_editor/bistro-scene-drop/standard/col.png) to [−7.98](../../logs/pre_editor/bistro-scene-drop/standard/colMoved.png) on local X. The [stale warning](../../logs/pre_editor/bistro-scene-drop/standard/stale.png) appeared. [Undo](../../logs/pre_editor/bistro-scene-drop/standard/colUndo.png) restored −8.08 and 401 draws. |
| Disabled Point Light | Changing [0.018](../../logs/pre_editor/bistro-scene-drop/standard/point.png) to [0.24](../../logs/pre_editor/bistro-scene-drop/standard/offChanged.png) preserved 401 draws. All 634,942 pixels in the [original](../../logs/pre_editor/bistro-scene-drop/standard/offView.png) and [edited](../../logs/pre_editor/bistro-scene-drop/standard/offChangedView.png) viewport regions were identical. |
| Enabled Point Light | [Enabling it](../../logs/pre_editor/bistro-scene-drop/standard/on.png) added a static emitter outside the map. The stale warning was correct. [Raising 0.24 to 0.85](../../logs/pre_editor/bistro-scene-drop/standard/onChanged.png) changed 508,595 pixels with the same fallback lighting, confirming the live response. Undo restored the [0.24 view](../../logs/pre_editor/bistro-scene-drop/standard/onUndo.png) exactly. Undoing enable restored [the baked view](../../logs/pre_editor/bistro-scene-drop/standard/offUndo.png) exactly. |
| Sponza → Bistro | Dragged the [Bistro scene card](../../logs/pre_editor/bistro-scene-drop/standard/bistroCard.png) into the viewport. [Loading](../../logs/pre_editor/bistro-scene-drop/standard/opening.png) began at 14:27:03. At 14:28:16, [1,304 entities](../../logs/pre_editor/bistro-scene-drop/standard/loaded.png) and 127 static draws were ready. [Bistro rendered](../../logs/pre_editor/bistro-scene-drop/standard/bistro.png) and right mouse navigation changed the [view](../../logs/pre_editor/bistro-scene-drop/standard/nav2.png). |
| Bistro object drag and multi-edit | Dragged the [scooter's Y handle](../../logs/pre_editor/bistro-scene-drop/standard/scooter.png). The [save](../../logs/pre_editor/bistro-scene-drop/standard/bistroHandle.gescene) changed only that object by +0.56654 m in world space. After Undo, Shift selected [the scooter and menu sign](../../logs/pre_editor/bistro-scene-drop/standard/pair.png) with both contours. T and numeric input [moved only those two](../../logs/pre_editor/bistro-scene-drop/standard/bistroGroup.gescene) by +0.10000 m on X after the 0.016 parent scale. Each edit invalidated the map and each Undo restored 127 draws. All 1,304 [restored transforms](../../logs/pre_editor/bistro-scene-drop/standard/bistroBase.gescene) matched the source at scene float precision. |
| Contributing Point Light | Warehouse provides a baked example. Changing [Service bench amber](../../logs/pre_editor/bistro-scene-drop/standard/wPoint.png) from 0.24 to 0.40 [invalidated the bake](../../logs/pre_editor/bistro-scene-drop/standard/amberStale.png). Turning [Cast Shadow off](../../logs/pre_editor/bistro-scene-drop/standard/castOff.png) changed 19,257 pixels while already stale. Both Undo steps restored the corresponding images exactly. Changing only [contact hardening](../../logs/pre_editor/bistro-scene-drop/standard/runtimeOnly.png) changed 626 pixels while retaining 151 draws. A [new six-face 4096 shadow](../../logs/pre_editor/bistro-scene-drop/standard/bayDepth.png) for [Bay light 01](../../logs/pre_editor/bistro-scene-drop/standard/bayName.png) succeeded here. |
| Spot and Directional | The [Receiving spotlight](../../logs/pre_editor/bistro-scene-drop/standard/spot.png) intensity change from 0.37 to 0.72 [invalidated transport](../../logs/pre_editor/bistro-scene-drop/standard/spotStale.png). Moving the [sun](../../logs/pre_editor/bistro-scene-drop/standard/sun.png) from X 7 to [8](../../logs/pre_editor/bistro-scene-drop/standard/sunMoved.png) left 151 draws and 491,346 identical pixels. Changing its intensity from 1.65 to 2.10 [invalidated transport](../../logs/pre_editor/bistro-scene-drop/standard/sunStale.png). The Spot and sun Undo comparisons both matched exactly. |

The [78 focused document checks](../../logs/pre_editor/bistro-scene-drop/adjusted/light-check.csv) all matched the expected validity, and reversing each change restored a match. They cover color, intensity, applicable ranges, pose, cones, shadow settings, excluded and movable emitters, shared owners, parent motion and static geometry. These were code-level checks using the [same GEngine library](../../logs/pre_editor/bistro-scene-drop/adjusted/light-test.json) as the delivered Editor. The final environment planning change affected the Editor only. The table above identifies the actual viewport checks.

### Limits and recovery evidence

* [Bistro diagnostics](../../logs/pre_editor/bistro-scene-drop/standard/resources.png) showed 4,610.4 MiB allocated, a 6,268.1 MiB managed peak and an 8,192 MiB limit. The 1 GiB driver reserve remained in force. [Sampling](../../logs/pre_editor/bistro-scene-drop/standard/switch-samples.csv) saw up to 44 temporary files, then zero, with at least 88.27 GiB disk free. This single switch took about 73 seconds. It establishes functional recovery only.
* On the preceding build with the same rollback and shadow code, Escape [after two backing files](../../logs/pre_editor/bistro-scene-drop/adjusted/cancel-park.json) [cancelled the switch](../../logs/pre_editor/bistro-scene-drop/adjusted/cancelStatus.png). Both cancellation and the subsequent sky failure restored all 457,200 compared Sponza pixels. Sponza [refused an additional 384 MiB Point shadow](../../logs/pre_editor/bistro-scene-drop/adjusted/guard.png) with 243 MiB available. Cast Shadow stayed off. One pixel differed by one code value in 634,942, and Undo still worked. Full-resolution shadows remain subject to available memory.
* The Bistro drag worked while the preview was loading. A separate [Warehouse drag during thumbnail preparation](../../logs/pre_editor/bistro-scene-drop/standard/wh.png) left Bistro active with no confirmed scene request. Dragging the [available card](../../logs/pre_editor/bistro-scene-drop/standard/available.png) opened [Warehouse](../../logs/pre_editor/bistro-scene-drop/standard/warehouse.png). Interaction with a pending thumbnail remains unconfirmed.

### Previous build, preservation and cleanup

The [Editor target rebuild](../../logs/pre_editor/bistro-scene-drop/rebuild.log) used VS 2022 Community MSBuild 17.14.51. The [storage and shadow update](../../logs/pre_editor/bistro-scene-drop/adjustment.log) and [final environment update](../../logs/pre_editor/bistro-scene-drop/environment.log) used the same command with `/t:GEngineEditor`. All three builds had 0 warnings and 0 errors. That Editor ran directly. No private overlay, special launcher, scene modification or rebake is needed.

```powershell
MSBuild.exe GEngine.sln /t:GEngineEditor:Rebuild /p:Configuration=Release /p:Platform=x64 /m:4 /nr:false
```

The [previous build inventory](../../logs/pre_editor/bistro-scene-drop/install.json) and [source diff](../../logs/pre_editor/bistro-scene-drop/installation.diff) identify 10 changes among the 968 prior source files. All 12 DLLs and 281 runtime asset and startup-list hashes match the previous integration. The scene and map bindings below are unchanged. The [earlier installed products](../../logs/pre_editor/bistro-scene-drop/entry/prior.zip), [source backup](../../logs/pre_editor/bistro-scene-drop/entry/source-before.zip), [pre-shadow](../../logs/pre_editor/bistro-scene-drop/entry/before-pressure.zip) and [pre-environment](../../logs/pre_editor/bistro-scene-drop/entry/before-sky.zip) archives supplement the original recovery chain. The accepted interaction executable and host hashes were checked against their archive.

All 5,015 original Showcase files matched their recorded SHA-256 values. The [cleanup inventory](../../logs/pre_editor/bistro-scene-drop/disposable.json) covered the detached copy, 513 test profile files, three temporary test files and 307 generated compiler intermediates. [Cleanup](../../logs/pre_editor/bistro-scene-drop/cleanup.json) increased free space from 91.24 to **99.91 GiB**, a gain of 8.66 GiB measured in bytes. Installed products and changed sources were checked again. The original projects, evidence, working changes and recovery dependencies remain in place.

## Earlier integration record (superseded)

The [original review](../../logs/pre_editor/bistro-scene-drop/entry/review-before.md) documents the earlier solution build, direct scene launches and four-worktree audit. Its executable, measurements and validation belong to that build. See the [Owner decision](#owner-decision) for the reviewed and later executable identities.

Worktree `C:\dev\GEngine-pre-editor` on `pre-editor/refactor`, local changes over `26757af9a5db4ca1b6dfe28247ef0dde3171ad1b`. The [source inventory](../../logs/pre_editor/local-release-baseline/integration.json) records the original and selected hashes, source paths and 968 files in the Editor, EditorCore and engine source comparison. Of the 33 selected files, 20 replaced existing files and 13 were additions. The remaining working changes, including the existing AgX data and runtime manifest, were retained.

| Layer | Ordinary tree integration |
|---|---|
| Rendering and lighting | Kept the working material, texture, document, target and asset-browser changes. Integrated the selected directional lightmap reader, irradiance and reflection visibility, render resources, static lighting policy, storage, device admission and PBR shader. Included the matching offline modules in `tools/directional_lightmap` and `tools/irradiance_bake`, including the corrected spatial barrier code. No baking was run. |
| Resource management and selection | Kept the [Stability](RENDERING_STABILITY_AND_VISIBILITY_OWNER_REVIEW.md) budget and visibility corrections. Used the [Outline](SELECTION_OUTLINE_RECOVERY_OWNER_REVIEW.md) submission path with one workspace per view, reuse of stencil coverage, projected masks when needed, safe retirement and refusal with retry. The standalone SDL presentation window is color-only and single-sampled. Scene rendering retains 4× MSAA. |
| Interaction | Used the [final host](editor_interaction/source/GEngineEditor/src/ProjectEditorHost.cpp), SHA-256 `365d1bf4fabdbefb6e68865e1120fba521a41810b64b838c682e5879aea5a6a9`. The intermediate mirror had the earlier host. The final one transfers focus on maximize and restore, consumes disabled toolbar hits and suspends invalid baked lighting during edits. |
| Exclusions | Left the superseded selection caches, earlier host, experimental outputs, pressure injection, motion probes and paired timing or readback builds out of the integration. Existing stock diagnostic switches stayed inactive. No private object, executable or asset directory is needed to run this installation. |

The [full solution rebuild](../../logs/pre_editor/local-release-baseline/rebuild.log) used VS 2022 Community, MSBuild 17.14.51 and MSVC 14.44.35207. All 12 solution projects completed in 12 min 32.45 s, including RuntimeAssets, Jolt, PhysicsTests and RigidBodySimulation.

```powershell
MSBuild.exe GEngine.sln /t:Rebuild /p:Configuration=Release /p:Platform=x64 /m:4 /nr:false
```

* The earlier x64 Editor was 8,656,896 bytes, SHA-256 `8a0934b5a1bcb15a8c6cc9125dab30aaa5cc3ec732de0b6ed576c5ac719c158f`.
* [Build inventory](../../logs/pre_editor/local-release-baseline/build.json) records 11 EXE/library products, 12 matching Editor DLLs, 277 runtime assets and four startup lists. The ordinary build staged one changed file, `Shaders/pbr_cascade_shadow.frag`, SHA-256 `0c8ffdb6d960e97ea8487c5bf53fce1deb2ac9f6a588878bc31b27cb9c6e1ee4`. Every visit resolved `bin/Development/Release/assets` with seven startup dependencies.
* The [Showcase inventory](../../logs/pre_editor/local-release-baseline/showcase.json) binds 5,015 independent files, 3,471,517,709 bytes. The descriptor retains its original project ID and project-relative references. All four scenes specify High shadows and 4× MSAA. Bistro's two scenes share one map.

| Scene | Scene SHA-256 prefix | Directional lightmap | Map SHA-256 prefix |
|---|---|---|---|
| Sponza · Atrium - Native Reference | `00d4f6842c3e` | `Atrium-contactF.gelm` | `0def9b17d9eb` |
| Bistro · Integrated Appearance | `5b33d2604e23` | `terrace-index.gelm` | `c4b9de7b8210` |
| Measurement · Terrace | `9ca735044246` | `terrace-index.gelm` | `c4b9de7b8210` |
| Environments · Industrial Warehouse - Static Lighting | `9e5cfdccfbb7` | `warehouse-index.gelm` | `43bd553fdb94` |

### Earlier minimal validation

Four ordinary executable launches used isolated Windows profiles. Desktop helpers supplied mouse and keyboard input and captured the foreground client. No product environment overrides, measurement launcher or executable overlay was used. The scene visits used physical 1920 × 1080 view settings. [Saved transforms, file hashes and exit records](../../logs/pre_editor/local-release-baseline/validation.json) confirm all four exits were zero.

| Check | Result on the earlier build |
|---|---|
| Startup and Sponza | PASS. [Atrium](../../logs/pre_editor/local-release-baseline/atrium/scene.png) opened with 157 entities. The [runtime log](../../logs/pre_editor/local-release-baseline/atrium/console.log) reports 401 bound draws and 58,575,564 GPU bytes. The reviewed 65,915,596-byte map fits 64 MiB. The unforced device policy allowed a 256 MiB ceiling on this 8 GiB GPU and kept a 1 GiB reserve. |
| Selection, gizmo and Properties | PASS. The [lion outline and handle](../../logs/pre_editor/local-release-baseline/atrium/picked.png) were visible. Dragging Y changed the saved value from 0.228044 to [0.567503 m](../../logs/pre_editor/local-release-baseline/atrium/handle.gescene). Properties then saved [0.380000 m](../../logs/pre_editor/local-release-baseline/atrium/properties.gescene). |
| Multi-selection and invalidation | PASS. [Both contours and the stale warning](../../logs/pre_editor/local-release-baseline/atrium/multi.png) appeared. T and numerical input moved `lionhead` and `decals_1st_floor` by +0.10 m on X in the [same save](../../logs/pre_editor/local-release-baseline/atrium/together.gescene). Scene lighting replaced the invalid bake. The visible brightness change remains. |
| Bistro | PASS. The disposable descriptor selected [Integrated Appearance](../../logs/pre_editor/local-release-baseline/bistro/frontage.png). All 1,304 entities loaded and [127 static draws bound](../../logs/pre_editor/local-release-baseline/bistro/console.log) using 18,456,944 GPU bytes. Terrace and Warehouse received file checks only. |
| Jolt | PASS for the existing Box Motion Review scene. Live Properties showed [3.00 m](../../logs/pre_editor/local-release-baseline/jolt/ready.png), [2.58 m while falling](../../logs/pre_editor/local-release-baseline/jolt/fall.png), [0.50 m after landing and Stop](../../logs/pre_editor/local-release-baseline/jolt/stopped.png) and [3.00 m after Reset](../../logs/pre_editor/local-release-baseline/jolt/reset.png). The 0.50 m half-height box rested on the floor. The authored scene remained byte-identical. |

### Earlier disk recovery and preservation

**C gained 68.21 GiB and finished at 100.43 GiB free.** The [volume readings](../../logs/pre_editor/local-release-baseline/audit.json) were 34,588,950,528 and 107,831,799,808 bytes. The net includes the independent Showcase, build, backups, audit and concurrent drive activity. Future first-use caches can reduce free space.

| Worktree | Files before → after | Estimated allocation before → after, GiB |
|---|---:|---:|
| GEngine-pre-editor | 722,601 → 720,544 | 263.40 → 196.34 |
| GEngine | 5,787 → 5,787 | 1.94 → 1.79 |
| GEngine-rendering | 47,740 → 47,740 | 12.79 → 12.44 |
| GEngine-physics | 18,213 → 18,213 | 21.13 → 19.54 |

The [first](../../logs/pre_editor/local-release-baseline/before.json) and [second](../../logs/pre_editor/local-release-baseline/after.json) inventories include ignored files. Allocation estimates count shared file IDs once, use compressed sizes and approximate small-file allocation. The audit excluded 104 reparse entries, checked 22 long paths with extended Windows paths and ended with zero enumeration or allocation errors. HEADs and prior tracked changes survived in all four trees. The PRE_EDITOR index has no staged changes.

| Action | Scope and amount |
|---|---|
| Generated caches | Removed 1,093 verified texture and IBL cache files, 28.75 GiB. Retained historical cache seeds, evidence and Physics traces. |
| Redundant runtime media | Removed 6,174 generated copies, 24.90 GiB, after comparing each with its retained `runtime/tmp/bc` input. The [copy ledger](../../logs/pre_editor/local-release-baseline/copies-plan.json) identifies every source. Previous preview launchers can repopulate their copies. The Owner's writable review project, original projects and unique assets were excluded. |
| Archived copies | Recovered 4.85 GiB by sharing identical media allocations in [closed test fixtures](../../logs/pre_editor/local-release-baseline/fixtures-plan.json) and [historical Stage 4 and Native runtime directories](../../logs/pre_editor/local-release-baseline/media-plan.json). The 1,295 additional hard links preserve content, access controls, timestamps and paths. Before editing any such archived asset in place, make an independent copy. No new links connect these archives to the installed Release, working sources or writable projects. |
| Transparent NTFS compression | Saved 13.47 GiB across the four trees. Verified file hashes, sizes and last-write times. The [storage summary](../../logs/pre_editor/local-release-baseline/space-summary.json) separates build outputs, logs, caches and evidence. Shared files were excluded. |
| Final cleanup | Removed 335 verified compiler intermediates, 1.03 GiB, and 5,458 disposable test files and caches, 7.58 GiB. This includes material created during validation. These gross amounts cannot be added to the net drive gain. Rechecked the installed products, DLLs, assets and independent project after cleanup. |

### Recovery

Keep the [pre-integration source and product archive](../../logs/pre_editor/local-release-baseline/pre-integration.zip), [additional Release backup](../../logs/pre_editor/local-release-baseline/other-release.zip) and [backup index](../../logs/pre_editor/local-release-baseline/other-release.json) with the source inventory. The old installed executable and original Jolt and glad libraries remain in the first archive. For historical reconstruction, extract into a separate copy and match the recorded hashes. A checkout of the base commit alone omits prior uncommitted work.

The [read-only recovery check](../../logs/pre_editor/local-release-baseline/recovery-check.txt) verified 5,304 retained inputs, the nested overlays and the [accepted private executable](editor_interaction/review.json) `608bab41a0c7529dd2e0e0209a9aa9987551e7ec1c1b918cb19cdd1c8857f991`. Keep the original archives, manifests, DLLs, scene and lightmap dependencies together. The earlier private reviews describe their historical installations.

The default Git whitespace check reported carriage returns on changed lines in `_Scene.cpp`, `SDLWindow.cpp` and `tools/runtime_assets.json`. All three use CRLF in the index and working tree. The check passed with `core.whitespace=cr-at-eol`. Their original line endings and selected hashes were preserved.

## Open requirements

* All [historical performance thresholds and results](SELECTION_OUTLINE_RECOVERY_OWNER_REVIEW.md) stand. Five of eight strict Recovery windows passed in the Outline study. Moving Frontage P99, parked Terrace P99 and moving Terrace P95/P99 missed. Retain the earlier Warehouse miss, expensive two-owner selection, CPU peaks, quality differences and historical exceptions. This functional check adds no timing or pressure qualification.
* The [upper Entry reflection, remaining lower trim strip and bright ledge](RENDERING_STABILITY_AND_VISIBILITY_OWNER_REVIEW.md) remain open, along with the other reflection and visibility limits. No reflection qualification was started.
* None of the four Showcase scenes has authored physics bodies. No colliders were added. The earlier [isolated Jolt column stopping assertion failure](EDITOR_INTERACTION_REGRESSION_OWNER_REVIEW.md#triangle-meshes-and-character-movement) remains unresolved. Editor integration of architectural mesh collision on floors, walls and stairs, dynamic response and Character Controller movement remains unqualified. Native was unchanged and was not run.
* Broad invalidation and the visible brightness change after static edits remain a temporary limitation. [Lighting Production Integration](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md#lighting-production-integration) requires regional invalidation where appropriate, incremental baking, stable and visually reasonable previews, an Editor **Build Lighting** workflow with progress and cancellation, and restoration after Undo when the bake inputs match. Stale warnings and validity checks remain mandatory.

* Scene handoff still takes 64–79 seconds in the four recorded transitions. Keep the temporary storage, thumbnail and shadow admission limits, GPU headroom, cancellation costs and outstanding submission-tail regressions visible. The two round trips provide bounded functional evidence only.

## Checkpoint recovery

Use the [source and external dependency record](../../pre-editor-checkpoints/local-release-baseline-provisional.json) and the [build instructions](../../README.md#build-and-run-the-standalone-editor-in-visual-studio). The checkpoint takes the required Showcase source from the local maintenance commit `26757af9a5db4ca1b6dfe28247ef0dde3171ad1b`. Its private inventory and measurements stay local. The published parent is the existing remote tip `6992e83bb1d3c0e7c56101bb714a336308775339`.

Keep the licensed Blender inputs, generated AgX table, pinned Jolt checkout and the independent LocalRelease Showcase with its project assets and baked maps. A fresh checkout needs the external inputs before it can reproduce this setup. The source includes the offline directional lightmap, irradiance and reflection visibility tools. Preserve the original Blender, Cycles, NumPy and OpenImageIO environment for offline use. Opening the prepared project requires no bake.

Keep the private recovery chain from Performance Recovery through Index, Local, scalable lighting, Stability, Outline and Interaction, its manifests, the installation backups above, and the original logs and inventories. The publication check verified 5,304 recovery inputs, the archived interaction executable, all 5,015 Showcase files and nine installation and source archives. These checks establish file availability and identity only. No executable, private project, measurement package or asset library is distributed by this checkpoint.
