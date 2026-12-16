# Lighting signal delivery | Owner review

**Owner manual review pending · 16 December 2026 · Ordinary Visual Studio Release x64**

The Owner confirmed improved lighting. With the same camera and selection, both the approved Editor and the lighting candidate projected the transform pivot near the bottom of Hall. **Center gizmo** now brings a hard-to-reach handle into view on request. The installed build reproduced every RGB pixel of the reviewed 1920 × 1080 Hall viewport with the same comparison settings. **Performance non-regression remains open.** Both Sponza windows and moving Bistro met the matched bands. Stationary Bistro missed both tail limits. All four installed windows met the absolute thresholds.

## Inspect the current build

From `C:\dev\GEngine-pre-editor`, use the ordinary Visual Studio **Release | x64** output with the corrected local project. For a Visual Studio launch, set the debugger arguments to the same `--project` argument shown below. The earlier comparison executable remains available for recovery.

```powershell
& '.\bin\Development\Release\GEngineEditor\GEngineEditor.exe' --project 'C:\dev\GEngine-LocalProjects\SunTempleDelivery\BakedHall.geproject'
```

1. Wait for editing to resume. With **Gizmos → Transform gizmos** enabled, pick the Hall statue or select **Temple10** in Hierarchy. Choose **Bounding Box Center** from the **World** or **Local** menu and press **T**. Restore your usual pivot preference after inspection.
2. Click **Center gizmo** under the transform tools. The handle comes to the center and Properties stays unchanged. Check **R** and **S**, then try the same in a maximized viewport. Use **Esc** to dismiss the tool. A second **Esc** clears selection. No save or bake is needed.
3. Open **BakedContact** in the Content Browser and pick the pedestal, then press **T**. The same action can reveal a pivot outside the image. The [six-view lighting comparison](lighting_signal/index.html) retains the original, corrected and Cycles views.

**Installed executable SHA-256** `6cbfc75323913257694eacce83e221f13e43589af4a1866972e6466b641f9782` (9,197,568 bytes). **GEngine.lib** `edf641c462c43e3252306f5b6c58962049d2096a367135ffbc6c34468b33e982`. [Release manifest](../../logs/pre_editor/lighting-gizmos/final.json) · [MSBuild log](../../logs/pre_editor/lighting-gizmos/build.log) · [Incoming installation](../../logs/pre_editor/lighting-gizmos/incoming.json).

## Why the handle was hard to see

The same camera, 2560 × 1360 Editor client, fixed render target, visibility preferences, input and selection produced the same placement on the approved `a11b5efb…` and reviewed `3caa150a…` executables. Temple10 contains 43 meshes. With Bounding Box Center, the pivot is the center of their aggregate transformed bounds. Selecting the statue selects that model. The point under the cursor does not become the pivot. In this shot, the projected center is about 12 client pixels above the lower image edge. The axis tips can extend outside the usable image. Maximizing preserves that relative location.

[Approved Hall](../../logs/pre_editor/lighting-gizmos/approvedHall/tool.png) · [Reviewed lighting build](../../logs/pre_editor/lighting-gizmos/startHall/move.png) · [Current docked layout](../../logs/pre_editor/lighting-gizmos/finalHall/move.png) · [Approved maximized](../../logs/pre_editor/lighting-gizmos/approvedHall/maxTool.png) · [Current maximized](../../logs/pre_editor/lighting-gizmos/finalHall/maxTool.png) · [After centering](../../logs/pre_editor/lighting-gizmos/finalHall/maxCentered.png)

The [Editor host](../../GEngineEditor/src/ProjectEditorHost.cpp) uses the active, completed image, camera snapshot and live selection for its ImGui guides and ImGuizmo handles. The saved authoring profile enabled transform, camera and light display. The separate comparison profile intentionally disabled them. Read-only preview, Select mode, disabled visibility, loss of selection and pilot or non-edit modes remain distinct from a clipped handle. The same overlaid controls worked after scene publication, resize and switching. Shader admission and the on-demand log showed zero fallback. The evidence supports a placement issue. No program, GL state restoration, shader, lighting algorithm, material gain or render target was changed in this revision.

### Editor change and limits

- The existing field uses the projected pivot and its handle clearance against the active image edges and toolbar. For a low pivot it moves under the tools when there is room. An idle field with room for the action offers **Center gizmo** for an edge or out-of-view pivot. Normal field placement, drag feedback, numeric validation and deliberate visibility choices remain in effect. Very small panels can omit the extra action. Enlarge the panel in that case.
- The [active scene viewport](../../GEngineEditor/src/SceneViewport.inl) aims the free perspective view in place for a pivot in range, using the existing yaw and pitch convention. Orthographic and named directions keep their orientation and pan. A pivot outside the depth range can require repositioning. The authored camera, transforms, selected pivot, world/local mode and history are untouched. No proxy handle or automatic camera movement was introduced.
- Centering targets the actual model pivot. It can turn away from the clicked detail, especially in [Contact](../../logs/pre_editor/lighting-gizmos/finalHall/contactTool.png) where the [center is over the floor](../../logs/pre_editor/lighting-gizmos/finalHall/contactScale.png). It does not guarantee unobstructed geometry or a view of the entire selected group.
- Two intermediate tests caught [a pan through the Hall floor](../../logs/pre_editor/lighting-gizmos/controls/center.png) and [unintended roll in Contact](../../logs/pre_editor/lighting-gizmos/edit/contactScale.png). Both intermediate binaries and traces were preserved separately and excluded from scoring.

### Interaction and image checks

A detached working copy with a private preference profile kept the local delivery project and the Owner's settings out of the edit tests. The [action log](../../logs/pre_editor/lighting-gizmos/finalHall/actions.csv), [session log](../../logs/pre_editor/lighting-gizmos/finalHall/GEngine.log) and [pixel measurements](../../logs/pre_editor/lighting-gizmos/controls.json) correspond to the installed binary.

| Check | Observation |
| --- | --- |
| Selection and placement | The docked handle stayed at (1164, 785) in all three builds. The maximized pivot was at (1168, 1296) on approved and current. On request it moved to (1280, 703) in the maximized client. The [selected camera](../../logs/pre_editor/lighting-gizmos/finalHall/cameraSelected.png) also [centered in the docked view](../../logs/pre_editor/lighting-gizmos/finalHall/dockCentered.png). |
| Transform and undo | A [mouse drag](../../logs/pre_editor/lighting-gizmos/finalHall/maxMoved.png) moved the projected center 52.5 px to the right. [Undo](../../logs/pre_editor/lighting-gizmos/finalHall/maxUndo.png) returned the handle to the starting pixel. [Numeric Y rotation](../../logs/pre_editor/lighting-gizmos/finalHall/rotated.png) committed 12°. [X scale drag](../../logs/pre_editor/lighting-gizmos/finalHall/scaled.png) reached 1.32. Each undo restored the original pose and lighting bindings. [Esc](../../logs/pre_editor/lighting-gizmos/finalHall/escaped.png) retained the selection, then [cleared it](../../logs/pre_editor/lighting-gizmos/finalHall/empty.png). |
| Visibility and switching | Selected [pointLight6](../../logs/pre_editor/lighting-gizmos/finalHall/lightTool.png) and the Dome camera via their icons. Disabling all three toggles [left selection visible](../../logs/pre_editor/lighting-gizmos/finalHall/hidden.png) without handles, icons or the extra action. [Re-enabling](../../logs/pre_editor/lighting-gizmos/finalHall/enabled.png) restored the preferences. The [switch into Contact](../../logs/pre_editor/lighting-gizmos/finalHall/switched.png) cleared old selection and allowed a fresh pick. The [Front orthographic view](../../logs/pre_editor/lighting-gizmos/finalHall/axis.png) also [centered the selected pivot](../../logs/pre_editor/lighting-gizmos/finalHall/frontCentered.png). |
| Lighting | [Reviewed](../../logs/pre_editor/light-delivery/finalHall/display.png) and [installed](../../logs/pre_editor/lighting-gizmos/native/display.png) Hall used the same 1920 × 1080 physical viewport within a 2048 × 1214 client. **Zero of 2,073,600 RGB pixels changed** with comparison guides off. Both used the same scene, bake, OpenGL, full-resolution textures, 4× MSAA, 16× AF, High shadows and EV 0. This is a display comparison. The prior isolated HDR and pass evidence remains below. |
| Safety | The unchanged Hall scene presented with 3,296,839,654 managed bytes. The interaction run peaked at 3,322,125,146 in the [opening trace](../../logs/pre_editor/lighting-gizmos/finalHall/opening.csv). Both scenes published with 1,040 mapped draws. There were zero recorded allocation refusals and all Editor sessions exited normally. No scene was saved. All 642 files of the scratch copy matched the delivery inventory after exit. |

Moving static geometry invalidated the bake during all three edits. The Editor used its existing diffuse fallback until each undo restored the original receiver data. This is separate from shader fallback. The [untouched Hall control](../../logs/pre_editor/lighting-gizmos/native/opening.csv) had no invalidation. The rotation and scale undo crops matched exactly. The maximized translation undo crop differed in 605 of 1,704,800 pixels, 570 by one 8-bit level or less and a maximum channel difference of 52. The cause of this small residual is unresolved. Transform readback, pivot recovery and byte equality of the untouched render are separate checks.

## Matched performance and resource checks

The [frozen plan](../../logs/pre_editor/lighting-gizmos/plan.json) compares approved `a11b5efb…` with installed `6cbfc753…`. I scored one ordinary Release process per build and scene. Bistro Frontage (Integrated Appearance) ran approved then installed. Sponza Atrium (Native Reference) ran installed then approved. The [driver](lighting_gizmos/matched.py) reuses the [previous collector](../../logs/pre_editor/progressive-loading/matched/pair.py), [reducer](../../logs/pre_editor/progressive-loading/matched/reduction.py), [5,017-file project inventory](../../logs/pre_editor/progressive-loading/matched/fixture.json), per-scene cache seed, camera, motion, display, client and uncapped settings. Authoring overlays were off in both arms. This checks the ordinary render path with the lighting correction. It does not isolate the cost of displaying a selected tool.

OpenGL, 1600 × 960 client, 1920 × 1080 physical, 4× MSAA, 16× AF, High shadows and full-resolution textures. Each window uses the first 2,000 consecutive intervals after 120 warm-up submissions, one submitting thread, PID-filtered ETW event 184, reciprocal-mean FPS and nearest-rank P95 and P99. The [unresolved display mapping](../../logs/pre_editor/phase-43/calibration-03/measurement-disposition.md) still applies. The observer reported zero lost events or buffers. No measured window was repeated. The numerical bands use ≥95% FPS, P95 increase ≤max(5%, 0.2 ms) and P99 increase ≤max(5%, 0.5 ms). The historical Recovery comparison and absolute 60 FPS / 16.67 ms / 20 ms limits are separate.

Numbers run approved → installed. The two result columns score the installed build.

| Scene and motion | FPS | P95 ms | P99 ms | Matched | Recovery |
| --- | ---: | ---: | ---: | --- | --- |
| [Bistro](../../logs/pre_editor/lighting-gizmos/frontage.json) still | 116.16 → 112.93 | 9.350 → 10.184 | 10.944 → 12.021 | P95 + P99 miss | P95 + P99 miss |
| [Bistro](../../logs/pre_editor/lighting-gizmos/frontage.json) moving | 111.28 → 111.16 | 10.684 → 9.876 | 13.936 → 10.948 | Within | Within |
| [Sponza](../../logs/pre_editor/lighting-gizmos/sponza.json) still | 128.99 → 129.29 | 8.615 → 8.423 | 9.042 → 8.978 | Within | Within |
| [Sponza](../../logs/pre_editor/lighting-gizmos/sponza.json) moving | 127.85 → 128.18 | 8.854 → 8.573 | 9.302 → 9.184 | Within | Within |

**Bistro.** Stationary FPS fell 2.79%. P95 and P99 exceeded the matched limits of 9.818 and 11.491 ms and the Recovery limits of 10.155 and 11.043 ms. Moving FPS fell 0.11% and both tails improved. The moving window was within the matched and Recovery bands. The approved moving window itself missed the historical tail bands. Stationary mean board samples were 1525 vs 1513 MHz and 81.2 vs 80.8 °C. The slower intervals varied across 250-frame sections. Neither the clock samples nor one pair identifies a cause. The new field was gated off throughout the timed visits. The builds also differ in the previously reviewed material upload fix. The comparison cannot attribute the difference to that fix or the UI.

[Approved Bistro](../../logs/pre_editor/lighting-gizmos/time/old/release/frontage-candidate-timing/settled.png) and [installed Bistro](../../logs/pre_editor/lighting-gizmos/time/new/release/frontage-candidate-timing/settled.png) matched exactly across the 901 × 442 comparison region, including the scooter, curb, awnings and shadowed tables.

**Sponza.** Both windows met the numerical bands. The [approved](../../logs/pre_editor/lighting-gizmos/time/old/release/sponza-candidate-timing/settled.png) and [installed](../../logs/pre_editor/lighting-gizmos/time/new/release/sponza-candidate-timing/settled.png) PhysCamera001 views retain the lit paving, the deep central doorway and the separation of the side arches. The illuminated left column and arch highlights differ. In the same crop, 292,059 of 398,242 RGB pixels changed. Mean absolute channel difference was 2.60 levels out of 255 with a local maximum of 133. This is consistent with the reviewed change to tangent handling on mapped stone. It does not establish the accuracy of every highlight. The earlier PhysCamera003 comparison below is a separate camera.

The comparison bands do not establish strict whole-frame non-regression. The original and installed runs both had multi-frame loading stalls. For follow-up on the stationary Bistro miss, retain both stationary traces and compare the long submission intervals against GPU and CPU scheduling on the same fixture before considering a rendering change. No timing miss was waived or rerun.

[GPU and opening record](../../logs/pre_editor/lighting-gizmos/gpu.json) from per-process managed accounting and external WDDM sampling. In the table, each pair runs approved → installed.

| Scene | Mapped draws | Presentation s | Peak managed bytes | Texture bytes at peak |
| --- | ---: | ---: | ---: | ---: |
| Bistro | 127 → 127 | 68.46 → 61.89 | 4,858,816,708 → 4,878,733,804 | 3,858,937,596 each |
| Sponza | 401 → 401 | 60.34 → 57.55 | 6,384,463,304 → 6,384,463,304 | 5,368,709,040 each |

All four sessions had zero invalid bindings, allocation refusals and live managed bytes at shutdown. The limit was 8,589,934,592 bytes. Minimum sampled WDDM local budget headroom was 883,175,424 bytes. This sampling cannot certify uninterrupted residency. The installed Bistro peak rose by 19,917,096 bytes. Its viewport category at peak rose from 176,404,720 to 200,192,320 bytes, with fewer bytes in thumbnails, transfers and submissions. Texture, mesh, shadow and environment bytes matched. Peak snapshots alone do not establish which event caused the different overlap. Environment preview-card errors and long loading gaps persisted. The collector stopped the optional GPU-engine sampler, which returned code 1. The independent WDDM sampler exited successfully. Neither sampler supplies the frame timings.

Two initial setup attempts closed with zero measurement blocks. The [Bistro title bar was obscured](../../logs/pre_editor/lighting-gizmos/time/setup/release/frontage-candidate-timing/session.json) and [Sponza lacked foreground focus](../../logs/pre_editor/lighting-gizmos/time/setup/release/sponza-candidate-timing/session.json). The [first adjustment](../../logs/pre_editor/lighting-gizmos/time/setup/foreground.py) uses the existing owned-window focus helper before acquisition. The [Sponza adjustment](lighting_gizmos/foreground.py) allows the window placement to settle before the same foreground and title visibility checks. Both setup failures remain excluded. Python 3.10 supplied compatible observer dependencies. The initial Python 3.12 import stopped before staging or launching a scene.

## Preservation and review status

- [Source and runtime checks](lighting_gizmos/identity.py) verified the approved commit and tag, the [approved executable archive](../../logs/pre_editor/asset-pipeline-progressive-loading-publication/preserved/installed-release-x64-executable.zip), the progressive-loading recovery package, the reviewed lighting executable and its 319 runtime files, 857 prior lighting evidence entries and the corrected project's 642 files. The [prior review](../../logs/pre_editor/lighting-gizmos/original-review.md) remains byte-exact. The untouched [original viewer](sun_temple/index.html), bake, cameras, official references, Cycles EXRs, passes and GEngine baselines remain available.
- The ordinary output folder already contained a newer local build, `10e2e1316f9e3f3ece2b40a59f54529c12e428acb279f04e5d1d6b51927ff4af`. Its [executable](../../logs/pre_editor/lighting-gizmos/owner/Release/GEngineEditor/GEngineEditor.exe) and library were saved before building. The remaining incoming files match the approved runtime copy. The installed engine library matches that incoming library. MSBuild used `GEngineEditor/GEngineEditor.vcxproj /t:Build /p:Configuration=Release /p:Platform=x64` with the regular dependency graph and post-build asset checks. The active lighting implementation and conversion helper match their reviewed hashes. There was no rebake, resampling, import change, GPU allocation code change or special build override.
- [Free space](../../logs/pre_editor/lighting-gizmos/space.csv) started at 42.33 GiB, reached 37.39 GiB and recovered to 40.28 GiB after the timed runs. Near and below the 40 GiB threshold, [verified private cache cleanup](lighting_gizmos/private-cache.ps1) and the [initial cache inventory](../../logs/pre_editor/lighting-gizmos/verifiedCache.csv) covered 2,308 newly generated files (13,944,878,357 bytes). Shared seeds, linked inputs, user caches, raw observations, previous builds and recovery files were retained. The 20 GiB stop was never reached.
- [Evidence and check inventory](../../logs/pre_editor/lighting-gizmos/inventory.json) · [Session verification](lighting_gizmos/evidence.py) · [Final verification](lighting_gizmos/audit.py). The project evidence stays local under the original licensing restrictions. San Miguel was untouched.

**The candidate awaits Owner manual review.** Keep all six visual criteria, the approved recovery dependencies and the historical thresholds listed below. Phase 43 remains rejected and unpublished. No approval, publication or subsequent campaign has started.

---

## Preserved lighting diagnosis and visual references

The remainder describes the reviewed `3caa150a…` build and its original measurements. The current installation, manual check and new evidence are above.

The original Sun Temple bake reached the fragment shader. **The conversion I used bound a uniformly zero red channel as full-strength ambient visibility. That canceled the entire indirect diffuse and specular sum.** Removing the inferred binding also revealed an independent renderer error that made mesh tangents depend on the AO slot. Both causes are corrected in the candidate. The 103.5-minute bake was reused, with only the changed material hashes updated in a detached companion.

The six-view mean absolute display-luma error against matched Cycles fell from **40.91 to 8.27** on a 0–255 scale. The left stairs, vaults and fluted pedestal regained detail. Hard local light boundaries, uneven dark regions and missing reflected light remain. The Source timing pair held near 160 FPS. The stationary result varied with run order. The evidence supports a working lighting path, with visual and whole-frame qualification still open.

The original project at `C:\dev\GEngine-LocalProjects\SunTemple` intentionally retains the failing bindings. The original executable retains the tangent defect. The viewer shows actual recorded captures. The live project keeps the original ORCA license, credits and a local adaptation note.

## Six matched views

I opened the [original comparison viewer](sun_temple/index.html) in each of its three pair modes for all six cameras and examined the original full-resolution files, including [native detail strips 1](../../logs/pre_editor/light-delivery/detail0.png) and [2](../../logs/pre_editor/light-delivery/detail1.png). The strips read left to right as initial, original baked, corrected baked and Cycles. Each original initial/baked viewport pair was byte-identical in RGB. All final display results below are from the ordinary candidate. No Cycles or official reference was regenerated. The [original study](SUN_TEMPLE_GENERALIZATION_OWNER_REVIEW.md) retains NVIDIA/UE4 context, conversion history, attribution, lights and cameras.

The first three numbers are mean display luma on 0–255. Error is mean absolute luma difference from matched Cycles on the original common 1,872,216-pixel mask. Under 16 is the share below 16, shown for original, corrected and Cycles. These are diagnostics, without an acceptance threshold. [Full measurements](../../logs/pre_editor/light-delivery/comparisons.json)

| Corrected capture | Original | Corrected | Cycles | Error before → after | Under 16, % |
| --- | ---: | ---: | ---: | ---: | --- |
| [Dome](../../logs/pre_editor/light-delivery/finalDome/display.png) | 19.23 | 72.30 | 78.59 | 59.80 → 9.24 | 60.4 / 7.7 / 3.6 |
| [Hall](../../logs/pre_editor/light-delivery/finalHall/display.png) | 16.40 | 45.10 | 47.37 | 31.67 → 5.92 | 66.4 / 8.2 / 4.6 |
| [Passage](../../logs/pre_editor/light-delivery/finalPassage/display.png) | 43.25 | 67.57 | 69.87 | 29.88 → 7.71 | 34.7 / 5.2 / 2.8 |
| [Contact](../../logs/pre_editor/light-delivery/finalContact/display.png) | 55.71 | 92.80 | 98.83 | 43.52 → 10.07 | 21.0 / 6.8 / 1.6 |
| [Grazing](../../logs/pre_editor/light-delivery/finalGrazing/display.png) | 53.40 | 92.45 | 98.84 | 45.85 → 9.88 | 42.4 / 8.5 / 5.3 |
| [Source](../../logs/pre_editor/light-delivery/finalSource/display.png) | 34.58 | 64.48 | 68.79 | 34.76 → 6.82 | 35.6 / 1.5 / 0.4 |

The [linear EXR pass sheet](../../logs/pre_editor/light-delivery/passes.png) follows the same six rows. Columns are direct diffuse, indirect diffuse, direct glossy and indirect glossy. [The reader](lighting_signal/passes.py) verified all six frozen EXR hashes and multiplied each lobe by its color. The sheet shows block-averaged linear Y through the same `(Y/(1+Y))^(1/2.2)` preview curve for all lobes. Only the sheet uses this curve. Summed passes with emission and environment reproduce noisy beauty luma to mean absolute error ≤2.04 × 10⁻⁸. Cycles' displayed beauty uses denoising. Individual noisy pixels and the unmatched official views are unsuitable as ground truth.

- **[Dome and Hall](../../logs/pre_editor/light-delivery/DomeHall.png).** The reference indirect diffuse layer carries the arches and much of the statue surround. Vault ribs, capitals, folds, balusters and steps are legible again. At the left stairs Y went from 0.46 to 35.71 against 39.67. The vault and sculpted folds remain uneven. Small bright slivers along trim and dark mottling on the plinth warrant inspection.
- **[Passage and Contact](../../logs/pre_editor/light-delivery/PassageContact.png).** The walls and floor now read as a connected space. The angular island under the near bowl remains, and the paired glossy pools in the distance are too narrow and faint. The pedestal foot went from 26.72 to 76.16 against 89.00. The reference foot is dominated by indirect glossy, with mean linear Y 0.1205 versus 0.0208 direct glossy and 0.0102 combined diffuse. The restored flutes and rings retain dark creases, with some excessive contrast and a duller base.
- **[Grazing and Source](../../logs/pre_editor/light-delivery/GrazingSource.png).** Tile color and grout remain visible in shade. The floor region averages 109.15 against 108.12, yet highlight breadth and the hard stripe edge still disagree. Dark flecks on the left plinth, a rectangular dark region high on the far Source wall and bright angular floor patches are conspicuous. The near arch and column bases regain separation. The source's reflected pool is still weaker than Cycles. These observations do not establish a particular chart leak, geometry error or shadow failure.

## What failed

Two independent decisions affected the same material. Neither required a new transport representation.

1. **The conversion suppressed both indirect terms.** My [frozen conversion](sun_temple/configure.py#L10) unconditionally bound red as AO at strength 1 alongside G roughness and B metalness. The [v4 README](../../../GEngine-LocalProjects/SunTemple/README.txt) calls red occlusion. All 48 packed DXT1 maps have red zero at **every one of 201,326,592 base texels**. A second full RGB comparison of decoded DDS with the retained lossless PNGs found no conversion differences. The [FBX texture inventory](../../logs/pre_editor/sun-temple/fbx.json) has no separate AO map and the intermediate glTF materials have no explicit occlusion texture. The label documents packing, without establishing a meaningful per-texel visibility field or its polarity. Treating this particular inferred uniform zero as unavailable is a conversion decision. The exporter's intent is uncertain.
2. **Removing that binding exposed a second defect.** [MaterialTemplate](../../GEngine/src/Material/MaterialTemplate.cpp#L98) sorts texture declarations by name. Slot 1 of the six built-ins is `aoMap`. The old upload tested that slot for mesh-tangent eligibility. In the [Contact control](../../logs/pre_editor/light-delivery/controls.json), removing only AO changed masks 223/255 to 143/175. That dropped both AO bit 16 and tangent bit 64. The authored channels word stayed 70, normal convention stayed 0 and raw normal samples agreed exactly. The change could rotate a shading normal nearly to its opposite. This explains why the first conversion-only result could not serve as a clean before/after.

The [material input](../../bin/Development/Release/assets/Shaders/pbr_cascade_shadow.frag#L1875) mixes from one to sampled visibility by AO strength. With R=0 and strength=1, the multiplier is exactly zero. [Both mapped and environment paths](../../bin/Development/Release/assets/Shaders/pbr_cascade_shadow.frag#L1102) multiply the diffuse and reflected sum by this value. Direct and emissive terms bypass that multiplier. It explains an image invariant under both the bake and the depth key, including with an active shader and valid samples.

### Minimal changes

- [Packed conversion](../../tools/packed_material.py) distinguishes authored, absent and inferred visibility. Only inferred visibility with an entirely zero unsigned source range is omitted. Authored black remains black. Partial, nonuniform and white channels retain their declared meaning. The [detached project recipe](lighting_signal/convert.py) checked these cases and produced [48 exact material diffs by hash](../../logs/pre_editor/light-delivery/materials.json). Strength, all other bindings, base factors, roughness, normals, mesh overrides, visibility, original pixels, real lights, environment, EV and tone mapping remain unchanged. This is an offline conversion correction. Existing projects are not silently migrated. The [native glTF importer](../../GEngine/src/Mesh/GltfStaticImport.cpp#L196) already separates explicit occlusion from metallic/roughness.
- [Material upload](../../GEngine/src/Renderer/SubmissionUploads.h#L33) now finds the normal texture by its existing semantic bit. Mesh tangent and bitangent attributes determine capability, which stays in the material sharing key. The packed flag also requires the authored mesh basis. Derivative mode remains available. No shader edit, new GPU buffer, extra sample, shadow adjustment or gain was added to the ordinary renderer.
- **Reused the actual bake.** [The snapshot](../../tools/irradiance_bake/snapshot.py#L254) skips the receiver-only AO binding. The G/B dependency still pins the same texture. [Descriptor reconstruction](lighting_signal/reuse.py) verified the source hashes, rebuilt the static input descriptor through the ordinary importer and encoder, and compared it byte-for-byte with the original after allowing only 48 SHA-256 fields. The original scene payload, 1,040 receiver records, 493,982 triangles, chart directory, visibility data and all three 1024 × 880 half-float layers are unchanged. [Recorded hashes and offsets](../../logs/pre_editor/light-delivery/reuse.json) cover the identical 25,695,316-byte lookup and coefficient payload. A separate companion has the new input hashes. The original keyed depth is byte-identical. Runtime input validation stayed active. No depth generation, spatial solve or sampling run was performed.

### How delivery was established

[Private observers](lighting_signal/diagnostic.py) queried GL after opaque submission, read selected fragment values on a 32-pixel lattice and copied the full resolved linear attachment before the display transform. [Independent checks](lighting_signal/delivery.py) followed the stored owner and primitive, verified each active lane and prefix rank against GELM words, reconstructed SH9 at the oriented normal, and compared representative bilinear coefficients against the stored layers. Counts are shader observations including possible overdraw, not unique visible pixels. The two examples also agree with the final resolved image. Coordinates below use the top left of the 1920 × 1080 viewport.

The [Hall draw trace](../../logs/pre_editor/light-delivery/fixedHall/delivery.csv) contains 592 opaque submissions, [Contact](../../logs/pre_editor/light-delivery/fixedContact/delivery.csv) 37. All used the expected linked spatial program 44, distinct from base 35 in these processes. Uniform location 11 read back the assigned first triangle. The table at SSBO 7 was object 3, 4,068,436 bytes, chart offset 461269. Atlas unit 25 held array 3 and depth unit 24 held array 2. IDs are process-local. The 1,040 reported bindings count the scene, not executed visible receivers.

| Matched opaque receiver | Hall stair area | Contact pedestal foot |
| --- | --- | --- |
| Source and pixel | [Temple03, stone brick wall](../../logs/pre_editor/light-delivery/auditHall.json) (496,583) | [Temple10, fire pit](../../logs/pre_editor/light-delivery/auditContact.json) (848,839) |
| Entity / submesh / first + primitive | 407 / 1 / 103360 + 0 | 1227 / 0 / 384842 + 413 |
| Lane / rank / chart | 0 / 1 / 32623 | 14 / 7 / 113374 |
| Atlas UV | 0.630088, 0.093917 | 0.607104, 0.506929 |
| DC / largest bilinear coefficient error | 0.053381 / 0.0000214 | 0.512401 / 0.0001186 |
| Normal | 0.99984, 0.00172, 0.01787 | −0.79259, 0.58240, 0.18058 |
| Metal / roughness | 0 / 0.56493 | 1 / 0.72256 |
| Reconstructed map RGB | 0.06082, 0.02681, 0.01016 | 0.46843, 0.22868, 0.09837 |
| Direct diffuse RGB | 0, 0, 0 | 0, 0, 0 |
| Direct specular RGB | 0, 0, 0 | 0.06645, 0.02563, 0.00690 |
| Indirect diffuse before AO | 0.03714, 0.01606, 0.00556 | 0, 0, 0 |
| Indirect specular before AO | 0.00200, 0.00088, 0.00033 | 0.10701, 0.05137, 0.01911 |
| Original AO / resolved RGB | 0 / 0, 0, 0 | 0 / 0.06641, 0.02562, 0.00689 |
| Corrected AO / resolved RGB | 1 / 0.03912, 0.01694, 0.00590 | 1 / 0.17334, 0.07697, 0.02600 |

The Hall sample received no direct contribution. Its sun branch did not report a visibility value. Contact's first directional visibility was zero, with a nonzero direct specular subtotal. The metallic receiver had zero indirect diffuse despite its strong map sample. Its entire indirect gain came from the existing specular path. The direct diffuse term was captured in the BRDF, direct specular by subtraction before emission. Raw floats, independent reconstruction, position, albedo, triangle key and hashes are in the two linked records.

| View | Valid chart lookups | Positive diffuse before AO | Positive specular before AO | Positive indirect before → after | HDR pixels changed |
| --- | ---: | ---: | ---: | ---: | ---: |
| Hall | 2,554 | 2,268 | 2,514 | 0 → 2,551 | 2,052,253 |
| Contact | 1,923 | 1,684 | 1,901 | 0 → 1,919 | 2,030,093 |

All matched fragment addresses agreed. Independent SH reconstruction differed by at most 3.09 × 10⁻⁷ per channel. Hall's samples agreed exactly on normals, direct terms and coefficients. Contact's maximum normal difference was 6.02 × 10⁻⁸ in vector length. Four Contact observations differed in coefficient values by up to 0.001953125 with UV drift ≤2.57 × 10⁻⁶. The maximum direct-term difference was 1.79 × 10⁻⁷. **The change in linear RGB equals the delivered indirect term to within 1.35 × 10⁻⁷ per channel** across both sample sets, before the RGBA16F attachment and AgX. The [one-frame control](lighting_signal/control.py) independently forced AO to one in the original Contact materials, keeping their original texture mask.

### Separating the two resources

The four [Grazing captures](../../logs/pre_editor/light-delivery/isolateView.png) use the corrected project, one camera and one EV. Rows in the image are depth off/on. Columns are map off/on. [HDR statistics and image hashes](../../logs/pre_editor/light-delivery/isolate.json) include the full resolve. Mean difference is signed relative to the matching row without the map.

| Resources | Program / spatial submissions | Whole-frame linear Y | Floor linear Y | Map delta |
| --- | --- | ---: | ---: | ---: |
| [Neither](../../logs/pre_editor/light-delivery/off/display.png) | 35 / 0 | 0.16888 | 0.33764 | — |
| [Map alone](../../logs/pre_editor/light-delivery/map/display.png) | 44 / 73 | 0.21407 | 0.37247 | +0.04519 |
| [Depth alone](../../logs/pre_editor/light-delivery/depth/display.png) | 41 / 0 | 0.16571 | 0.33663 | — |
| [Both](../../logs/pre_editor/light-delivery/combined/display.png) | 44 / 73 | 0.23988 | 0.39772 | +0.07418 |

The sky-only depth test dims the bowls and has a small negative mean effect. With the map, adding the key instead changes mean Y by +0.02581. The interaction is consistent with the [existing broad reflection and visibility logic](../../bin/Development/Release/assets/Shaders/pbr_cascade_shadow.frag#L1032). Depth supplies visibility. It does not generate finite-hit reflected radiance. The map switch also selects the mapped program and depth prepass, so this factorial comparison measures the complete paths.

## Release cost and safety

I ran the [approved Editor with the original BakedSource project](../../logs/pre_editor/light-delivery/baselinePerformance.json) and the [ordinary candidate with the corrected project](../../logs/pre_editor/light-delivery/comparisons.json) in sequence. The [same driver](sun_temple/timing.py) ran a stationary 38 seconds and 1,200 repeated right-drag yaw steps, with VSync and the cap off. Each window discards 120 frames and takes the next 2,000 consecutive QPC start intervals, reciprocal-mean FPS and nearest-rank percentiles. No readback, diagnostic shader, Blender or capture was active within those windows. All measurements used OpenGL, native full-resolution textures, High shadows, 4× MSAA, 16× AF, a 1920 × 1080 physical render and a 2048 × 1214 client. Device was the 8 GiB RTX 3070 Laptop, driver 610.88.

| Source run in order | FPS | P95 ms | P99 ms | Max ms | Opaque GPU P95 ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Approved stationary](../../logs/pre_editor/light-delivery/baseSource/windows.json) | 163.51 | 6.770 | 7.326 | 10.752 | 2.871 |
| Approved moving | 161.35 | 6.993 | 7.580 | 11.610 | 3.172 |
| [Candidate stationary](../../logs/pre_editor/light-delivery/finalSource/windows.json) | 160.11 | 6.947 | 7.491 | 9.630 | 3.026 |
| Candidate moving | 161.75 | 6.955 | 7.499 | 8.787 | 3.117 |
| [Candidate stationary repeat](../../logs/pre_editor/light-delivery/stationaryFinal.json) | 168.70 | 6.592 | 7.211 | 9.410 | 2.761 |
| [Approved stationary repeat](../../logs/pre_editor/light-delivery/stationaryBase.json) | 157.89 | 7.145 | 7.801 | 13.040 | 3.011 |

Stationary FPS first fell 2.08%, P95 rose 0.177 ms and P99 rose 0.165 ms. Moving FPS rose 0.25% with slightly shorter tails. The reverse-order stationary check changed the sign of the difference. End-of-stationary samples were both 1500 MHz on the first pair, then 1725 MHz for the cooler candidate and 1500 MHz for the original. Recorded temperatures ranged from 77 to 87 °C. The [frozen baked Source](../../logs/pre_editor/sun-temple/bakedsource-summary.json) measured 158.58 stationary and 152.97 moving. The same-session differences fit the numerical comparison bands and no measured interval exceeded 16.67 ms. There is no consistent slowdown here. The runs cannot establish a speedup, zero cost or strict whole-frame non-regression. The existing clock measures Editor starts, with [display mapping unresolved](../../logs/pre_editor/phase-43/calibration-03/measurement-disposition.md).

- All six final opens recorded 1,040 bound draws, zero lighting and shader fallback, zero allocation refusals and clean exit. Texture bytes were 1,958,739,850 throughout final presentation. The combined lighting allocation was 33,035,348 bytes. Source held 3,699,534,258 managed bytes in both builds, including 1,140,850,688 bytes of shadows. Peak managed across the candidate Source runs was 3,701,980,642. The [moving board sample](../../logs/pre_editor/light-delivery/finalSource/gpu-moving.txt) was 4,172 MiB, including other clients. Sampled process private bytes peaked at 4,942,340,096 on the first candidate run and 5,138,399,232 on its repeat. Counters measure different things. They cannot prove continuous physical residency or long-run leak freedom.
- Six candidate first previews took 2.52–2.99 s and presentation took 9.12–20.53 s. Maximum recorded UI gap was 814 ms. Source presentation took 21.88 s original and 20.53 s corrected in the first pair. Both recorded 105 base writes. The reverse-order runs had no base writes and presented in 8.36 s corrected and 11.03 s original. Cache state, scheduling and first use limit these comparisons. Loading stalls remain.
- The first candidate Source window and the reverse-order original lost focus before any measurement. Both resumed in their original PIDs with the existing foreground guard. One private controlled capture was similarly resumed. The initial private PCH attempt failed, and an unregistered observer block was correctly refused. Only the private observer admitted its named block on unused binding 9. The first ordinary packaging check confused the new static library with a runtime prerequisite. The isolated output check was corrected, temporary files separated, and both MSBuild targets and the runtime verification completed. The approved install was never replaced.

## Motion and regression scenes

**Grazing motion.** The [same 54 input steps](../../logs/pre_editor/light-delivery/panFinal/movement.json) gave 42 displayed samples over 3.33 s. [Registration against the retained Cycles depth](../../logs/pre_editor/light-delivery/route.json) tracked 2,326 floor edge pixels and found monotonic motion. The central regions matched their own stills on all four initial and six final holds. [Sample sequence](../../logs/pre_editor/light-delivery/panSteps.png) · [Start, estimated midpoint and end alongside Cycles](../../logs/pre_editor/light-delivery/panInspect.png). The inlay, pedestals and narrow highlight moved coherently without an obvious full-image flash or late surface replacement. The highlight remains too localized. The [exact endpoint check failed](../../logs/pre_editor/light-delivery/pan.log). Translation was 0.82447 m versus the original 0.82255 m, a 1.91 mm endpoint difference with unchanged orientation. Only the start pose is exactly matched. Use the other images qualitatively. This path cannot rule out finer shimmer or cut artifacts.

**Sponza and Bistro.** I opened the preserved detached showcase, switched through Content Browser and inspected [both pairs](../../logs/pre_editor/light-delivery/showcases.png). [Full HDR and viewport comparisons](../../logs/pre_editor/light-delivery/regressions.json) used private readback with unchanged production shaders and then the ordinary candidate. The ordinary candidate matched the corrected readback build pixel-for-pixel over the interior display crop in both cases. The dock scaled the 1920 × 1080 physical target. No showcase material, scene, map or key was edited.

| Ordinary scene | Bound / observed mapped submissions | Mean linear Y before → after | Finding |
| --- | ---: | ---: | --- |
| [Sponza, Atrium Native Reference](../../logs/pre_editor/light-delivery/ordinaryShowcase/Sponza.png) | 401 / 110 | 0.11723 → 0.11670 | Stone and paving response changed. The arches, bright paving, column shadow and dark recess remain distinct. The deep niche is still dark. |
| [Bistro, Integrated Appearance](../../logs/pre_editor/light-delivery/ordinaryShowcase/Bistro.png) | 127 / 124 | 0.20308 → 0.20308 | RGB half-float resolve matched at every pixel. Cobblestones, curb, awnings, shaded tables and scooter retained their prior appearance. |

Sponza is intentionally reported as changed. Its [24 normal-mapped material records](../../logs/pre_editor/light-delivery/arcade.json) request mesh tangents without AO. Mean absolute HDR luma change was 0.01874, with local changes up to 2.679. Against the archived [Cycles Arcade view](lighting_architecture/cycles-arcade.png) for PhysCamera003, approximate display-luma error decreased from 7.32 to 6.73 after fitting the reference to the dock. This supplemental check does not certify every changed highlight. Bistro's authored AO and strengths remained intact. Ordinary managed presentation bytes were 6,379,998,276 and 4,876,375,192, with switch peak 6,470,107,920 and zero refusals. [Startup and switch logs](../../logs/pre_editor/light-delivery/ordinaryShowcase/opening.csv) retain environment preview-card read errors on both sides of the change. The scenes presented with their environments and zero lighting fallback. Those thumbnail failures remain unresolved.

## Evidence boundaries and follow-up

The [existing GEngine analysis](rendering_foundations/LITERATURE.md) and [reflection and visibility study](SCALABLE_LIGHTING_ARCHITECTURE_OWNER_REVIEW.md) informed the checks. I used the retained `C:\dev\GEngine-References` collection and focused on [PBRT radiometry](https://pbr-book.org/4ed/Radiometry,_Spectra,_and_Color/Radiometry), [diffuse reflection](https://pbr-book.org/4ed/Reflection_Models/Diffuse_Reflection) and [surface transport](https://pbr-book.org/4ed/Light_Transport_I_Surface_Reflection/The_Light_Transport_Equation) to distinguish incident irradiance, the stored E/π convention and outgoing material-weighted radiance. The public *Real-Time Rendering* previews for [physically based shading](https://www.oreilly.com/library/view/real-time-rendering-fourth/9781351816144/xhtml/ch09.xhtml) and [global illumination](https://www.oreilly.com/library/view/real-time-rendering-fourth/9781351816144/xhtml/ch11.xhtml) frame the separate response and visibility tests. The [glTF occlusion definition](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#material-occlusiontexture) describes red as linear visibility for indirect light. It cannot establish the intent of the ORCA FBX export.

1. Keep a receiver check that verifies an actual post-material HDR contribution and preserves intentionally black authored occlusion. Retain the two current receivers and the four Grazing resource combinations as controls for future work.
2. For a separately authorized lighting study, check Source's rear-wall rectangle and the Grazing specks against direct-only visibility, mesh boundaries, interpolation support and existing bake data before choosing a representation or increasing sample counts. Passage's angular floor patch already appears in the original. No specific cross-wall leak was proved.
3. Reserve finite reflection misses, glossy footprint and changing parallax for Reflection Architecture. Keep roughness, high-frequency normal detail, tangents on degenerate UVs and actual geometric relief under Surface Detail & PBR. Preserve dark recesses, contact structure and genuine contrast.

[All six visual requirements](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md#mandatory-open-visual-acceptance-criteria) remain open, covering full-resolution fidelity, static illumination and visibility, relief and PBR, matched whole-frame and movement performance, view dependence and temporal stability, and generalization. Keep [all prior misses, recovery obligations and scoped exceptions](PROGRESSIVE_SCENE_LOADING_OWNER_REVIEW.md#remaining-qualification). The four frozen Sponza Day/Night and Bistro Interior/Exterior cases retain their cameras, motion, dirty shadows, 32 contributing lights, six independent shadow owners and strict non-regression. Retain ≥60 FPS, whole-frame P95 ≤16.67 ms and P99 ≤20 ms. Recovery still requires ≥95% FPS and tail increases bounded by the larger of 5% or 0.2 ms at P95 and 5% or 0.5 ms at P99. The representative checks here confer no waiver or full qualification.

## Historical lighting build identities and preservation

| Item | SHA-256 unless indicated |
| --- | --- |
| Approved commit and tag | `642d91f4162fc02dec5fad9cf2bd4f052743f261` · `pre-editor-asset-pipeline-progressive-loading-approved` |
| Original approved Editor at the lighting baseline | `a11b5efbf5ff284e059b71c6d572e692087379f8bcff99b554b475800df85bb2` |
| [Reviewed lighting Editor before this UI revision](../../logs/pre_editor/light-delivery/release/Release/GEngineEditor/GEngineEditor.exe) | `3caa150a2e3e28907e3f71e64eb5c36c9b9d8ef1d45ec8fd8962844e7bff22dd` |
| Candidate GEngine.lib | `8d4d03d0f436e914be6dd182091e21feb10d6382e8bdb1abf41babeb149c2f2a` |
| SubmissionUploads.h | `90e0e37eb9d7d3441c77eb455e60841c17855f595d16ea2778199cf99cd92c7a` |
| Candidate BakedHall.gescene | `5715188ae36e92f97ccbbc9b67ca84a0b81437ea31d0cc50b628108b2800ef6e` |
| Original Temple.gelm | `afec925d4b31ab61458195d0dbc850ca0f5f00d60e146c1d735b4d766117f916` |
| Candidate Delivery.gelm | `dc0edfd0ea7f8a407e2476b0d78ab89b66c1b7483e659a83aac81bb55c4e99bf` |
| Shared lookup and atlas payload | `3f0626ada2b79091250b74a94560e988aee6a8980afb33efa331ddf5afc87d7c` |
| Unchanged Temple.gerv | `e530c5b97486db633c42cbf6ec7bd168f315ce41f9a19dd6da796369bbb0e10a` |

[Build commands and 319 runtime inputs](../../logs/pre_editor/light-delivery/release/identity.json) · [MSBuild driver](lighting_signal/release.py) · [GEngine](../../logs/pre_editor/light-delivery/release/GEngine2.log) · [Editor](../../logs/pre_editor/light-delivery/release/GEngineEditor2.log). VS 2022, v143, Release x64. The build used the ordinary projects, isolated outputs and approved unchanged dependencies. The installer copy step was replaced with verified local runtime staging. No observer code, alternate shader, override or private validation exception is in this executable. The [observer control](../../logs/pre_editor/light-delivery/controls.json) changed 12 RGB resolve pixels in original Hall relative to readback alone and one displayed pixel by one level. The ordinary final capture differed from the observed final Hall in two display pixels by one level, with exact Contact and Grazing display agreement.

[Verification](lighting_signal/verify.py) checked original asset and camera records, the [frozen baseline](../../logs/pre_editor/sun-temple/baseline.json), [companion evidence](../../logs/pre_editor/sun-temple/companions.json), reference library, prior viewer, installed runtime and approved Release recovery archive, overlay and integrity inventory. The [new inventory](../../logs/pre_editor/light-delivery/inventory.json) records the candidate, scripts, detached project and evidence. [Disk monitoring](../../logs/pre_editor/light-delivery/space.csv) started at 45.40 GiB, reached 39.14 GiB and recovered above 42 GiB. Below 40 GiB cleanup covered only [verified duplicate runtime copies](../../logs/pre_editor/light-delivery/verifiedCopies.csv) in two failed private builds and [247 generated texture-cache files](../../logs/pre_editor/light-delivery/verifiedCache.csv) from these showcase checks. The 20 GiB large-operation stop was never reached. San Miguel was untouched.

**Stopped for Owner manual review.** Phase 43 remains rejected and unpublished. No staging, commit, tag, push, publication, approval or subsequent campaign.
