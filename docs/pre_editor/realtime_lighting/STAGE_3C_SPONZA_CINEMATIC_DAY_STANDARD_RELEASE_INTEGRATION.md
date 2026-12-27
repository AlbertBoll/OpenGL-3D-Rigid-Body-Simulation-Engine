# Sponza Day Cinematic in the standard Release Editor

**Stage 3C · LookDev-2B · 25 December 2026 · OPEN and UNPUBLISHED**

The [standard Release x64 Editor](../../../bin/Development/Release/GEngineEditor/GEngineEditor.exe) opened the new scene from the canonical Content Browser. The [ordinary window](../../../logs/pre_editor/standard-day/ordinary/cinematic.png) shows the effective 1920 × 1080 target, 4× MSAA, 16× anisotropy, Full textures, High shadows and High Fidelity lighting. The 60 FPS objective remains open.

[Project browser](../../../logs/pre_editor/standard-day/browser/client.png) · [Neutral Sandbox](../../../logs/pre_editor/standard-day/ordinary/client.png) · [Showcase folder](../../../logs/pre_editor/standard-day/ordinary/showcase.png) · [Ordinary launch log](../../../logs/pre_editor/standard-day/ordinary/scene.log)

## Owner inspection

1. Open `C:\dev\GEngine-pre-editor\GEngine.sln` in Visual Studio 2022. Select **Release | x64**, set **GEngineEditor** as the startup project if necessary, build it with its dependencies and press **F5**. The ordinary project browser is the starting point. Open `C:\dev\GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject`. Alternatively [Open-GEngine-Showcase.cmd](../../../Open-GEngine-Showcase.cmd) passes this project to the same executable.
2. Expect an empty **Untitled Sandbox**. In **Content Browser → Scenes → Showcase**, double-click **Sponza Day Cinematic**. The asset is `project://Assets/Scenes/Showcase/Sponza Day Cinematic.gescene`. **Sponza** in the same folder remains the original Day. Original Night is under **Scenes → Sponza → Sponza Night**.
3. Use one viewport. Under **View → World Settings → Rendering**, check **High Fidelity**, **High** shadows, **Full** textures, **4× MSAA**, **16× anisotropy**, fixed **1920 × 1080** and the effective resolution. Keep **Contact Hardening**, **AgX** and **+1.142 EV**. Hide gizmos, construction grid and inspection lighting when comparing. Wait for the full field to bind. First opens can include imports, cache fills and shader compilation.
4. Pilot **Upper Gallery**, **PhysCamera003** (Fountain) and **Moon Court** (Sun Court) using **Camera views → Camera Actions → Pilot Camera**. Press **Esc** to discard camera movement. Compare the [reviewed views](stage3c/sponza-cinematic-day/index.html), especially the fabric in sunlight, the rear wall joint, the fountain fitting and the shaded paving. Keep the saved source unchanged during comparison. Editing a material or another transport input can correctly make the field stale.
5. To inspect the complete Night control in the unified Editor, open `logs/pre_editor/unified-showcase/stage3c/reference-r3c/Review/Sponza Night.geproject` and choose **Sponza Night Q6**. Wait for **Mixed surface lighting active** and check the reported reflection mode. The separate [Night reference launcher](../../../Open-Sponza-Night-Reference.cmd) uses the preserved build for historical comparisons. Leave that project unsaved.

## Build and recovery

The [VS2022 x64-host build](../../../logs/pre_editor/standard-day/vs64-build.log) ran `MSBuild.exe GEngine.sln /t:GEngineEditor /p:Configuration=Release /p:Platform=x64 /m:2 /nr:false` with MSBuild 17.14.51 and MSVC 14.44.35207. The Editor and dependencies succeeded with **0 warnings and 0 errors**. This scope covers RuntimeAssets, glad, pinned Jolt, GEngine, GEngineEditorCore and GEngineEditor. No full-solution result is implied. The [build identity](../../../logs/pre_editor/standard-day/release.json) covers the project files, deployment, runtime and source hashes.

| Standard Release product | SHA-256 |
| --- | --- |
| `bin/Development/Release/GEngineEditor/GEngineEditor.exe` (9,742,336 bytes) | `7c714158e573d4c05b7765a4d38a60d265df286786d3c85a0f69cd6f527756e6` |
| GEngine.lib | `17b0754d8ce9604a48caed0d2c3bf52e7812861e2aa130e31b690212dc7a84a1` |
| GEngineEditorCore.lib | `1eb5dd37b6db80735b6a9827e033f07cccd34390f5646929b4bb60a4d539551d` |
| Runtime PBR shader | `d38a3ece6db222efe5c03e4318211f6237c0cd64301d434e06321486e1818ce4` |

An earlier [x86-host build](../../../logs/pre_editor/standard-day/standard-build.log) also produced x64 code. Both standard builds have the same executable code-section hash. It differs from Release 09. The engine's public library symbol set matched apart from the path-dependent precompiled header symbol, and EditorCore matched. Equivalence is assessed below through frame comparisons. All 318 staged runtime mappings, including 80 shaders, matched Release 09. All 12 app-local DLLs and four startup lists were checked.

I launched the exact F5 target without arguments from its evaluated working directory and checked the [loaded modules](../../../logs/pre_editor/standard-day/browser/loaded.json), including app-local SDL2, SDL2_ttf and Assimp. I did not drive the Visual Studio debugger. A second ordinary launch with `--project` opened the empty Sandbox in Match Viewport mode. I selected **Showcase** on the Content Browser toolbar and changed the Editor workspace to **Fixed 1920 × 1080** before double-clicking Cinematic. The project and startup profile were left alone. The new scene presented after about 51 seconds with 141 entities, all 415 bindings, 6,817,652 oriented sides, D24 scale 32, 4096 Contact Hardening and no refusals. The minimum board reading was 1,769 MiB free. Both ordinary launches exited normally.

The [solution generator](../../../premake5.lua) already selects the Editor for VS2022. Its Release output, project references, shared RuntimeAssets dependency and Editor staging event cover the reviewed implementation. The [Editor build hook](../../../GEngineEditor/postbuild.py) runs the [normal deployment code](../../../tools/postbuild.py) before Release compilation, including on an otherwise current Editor build. [The project property](../../../GEngineEditor/Directory.Build.props) disables the fast up-to-date shortcut for Release. [Evaluated debugger settings](../../../logs/pre_editor/standard-day/debugger.json) use `$(TargetPath)` and `$(TargetDir)`, with empty arguments and environment. Shaders resolve from `bin/Development/Release/assets/Shaders`. No private props, shader override or LookDev staging command is needed.

The 31 reviewed production files were already in this working tree. [Their recorded hashes](../../../logs/pre_editor/cinematic-day/implementation.json) were checked before building. The [material inspector](../../../GEngineEditor/src/ProjectAssetBrowser.cpp) and [serializer](../../../GEngine/src/Project/ProjectMaterialTexture.cpp) retain the optional UV surface response. Filtered linear RGB gain and ceiling, roughness scale then bias and floor, fabric sheen and thin-sheet coloured diffuse transmission are authored per material. The [glTF importer](../../../GEngine/src/Mesh/GltfStaticImport.cpp) preserves the optional signed bitangent. The [surface shader](../../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag) and [submission code](../../../GEngine/src/Renderer/FrameSubmission.cpp) retain the two-sided normal convention, ordered dielectric blend path, single-sun specialization, visibility-first submission and conditional raster depth expansion. Existing material data stays opt-in. No scene name controls rendering.

A concurrent Visual Studio build had updated the engine and core libraries and the PBR and environment shaders at entry. It replaced the ordinary executable during inspection, before this task's build. The [recovery record](../../../logs/pre_editor/standard-day/preserved.json) distinguishes the resulting installation snapshot from the earlier accepted Night runtime. Before running MSBuild here I recovered the exact [P3 ordinary executable](../../../logs/pre_editor/unified-showcase/stage3c/mixed-r3bp3/ordinary.bin), corrected reflection shader from the pre-LookDev working copy and environment shader from the matching Git blob. I verified the 182 runtime files against the original records, including the measurement executable, 12 DLLs, 80 shaders and startup dependencies. The recovered application runs independently of the old static libraries. Those historical library hashes differ from the libraries found at entry.

| Preserved identity | SHA-256 |
| --- | --- |
| `bin/Recovery/NightQ6/Release/GEngineEditor/GEngineEditor.exe` | `95636cdd06a7aa103ca617306584f3c207c4a8e1ccfd0df9a323b899dcb39ec8` |
| Q6 corrected PBR shader | `e93804b2faff1d3843b61e5b7aa5a07c20f8a1b97de321898b958a33bd17c381` |
| Complete Q6 root | `5062652ca77cd2b6c6a3f658819eb3ae38f915bea19a492da54583659ead5466` |
| `bin/DayCinematic/Release/GEngineEditor/GEngineEditor.exe` (Release 09) | `faa9e9c2ad8b37c3f97545bd23cdc849724e7b95c8b97acf772fa398225a9825` |

Keep both recovery roots, `runtime/DayCinematic`, the [Night project and generation records](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/), [Day records](../../../logs/pre_editor/cinematic-day/) and [local integration evidence](../../../logs/pre_editor/standard-day/) together. The historical Night launcher checks its private runtime manifest and requests Hybrid locally. Its `--verify` option stops before launch and `--exact` selects its Forward Exact control.

## Project and transport integrity

The [one-time installer and verifier](../../../tools/cinematic_day/showcase.py) uses new asset folders named **Sponza Day Cinematic** under Models, Materials, Textures and Environments. This avoids a real collision with the existing `Assets/Materials/glass.gematerial`. The new scene, model wrappers, texture and environment descriptors, 32 authored materials and 123 source material descriptors have independent file identities. Scene ID `47a5210b9d6b4fcb` is preserved within Showcase project `c1a04ce5d1a40001`.

The scene references 72 existing texture sources directly (2,031,165,435 bytes). They already had two names each, one in Showcase and one in the reviewed project. I checked both owners and set the [shared originals](../../../logs/pre_editor/standard-day/direct-after.json) read-only. A further 235 immutable streams (449,838,691 bytes) share storage through checked NTFS read-only links. These are 105 source geometry streams, 123 frame buffers from import, five curtain images, the sky panorama and GERV. The read-only attribute applies to every name of those streams, including the 105 original GLB aliases. Leave them immutable. For source edits, import a separate file. No writable descriptor shares storage with the reviewed project.

GELM authenticates its baked source scene and project-relative dependencies. GEHF authenticates GELM and its own body. Moving the assets therefore required two new containers (640,692,050 bytes combined). The [binding record](../../../logs/pre_editor/standard-day/binding.json) maps every URI. Only the source paths, dependency records, dependent keys and scene bindings changed. The draw table and lighting payloads were compared byte for byte. GERV retained its exact bytes. This reuses all 5,323,634 triangles and 415 draw ranges, with the original owner, node, mesh, primitive and geometry signatures. There was no bake, coefficient re-encoding or transport solve.

| Showcase resource or key | SHA-256 |
| --- | --- |
| Scene | `700c79b25df0ff61518094c3cbb41103ca3e1576a01f662a94a431b92e7292b8` |
| `Day Cinematic.gelm` | `605a305e75ce33d89240db3b4f5c36596046203179a08ef373645592bd923513` |
| `Day Cinematic.gehf` | `ea58c738e8aba650f30923d36baa05cd4af5d3a966bfad4245fb00d8a58ca5cf` |
| GEHF body / scene lighting key | `9cc26102a54a4c17c5b2488ea1da7af4e3cbbc8b89cabc7849d16a1152b1767f` |
| `Day Cinematic.gerv` | `da10f2f4ae77a04d3883b4b77c859fca13e0e0589573633f85d88c9264098185` |
| GERV caster geometry key | `4010a431a9b02bee46a40151a26a48fb61fb56d81e44207deb8ca5d95cf79333` |

The [original package](../../../logs/pre_editor/cinematic-day/package03/package.json) remains authoritative. The audit checked all 785 project inputs, the six retained solve streams (3 + 169 + 1,296 + 16 + 199 + 100 = **1,783 blocks**), their contiguous ranges and hashes, the three corrected averages records, encoded coefficients and selection mask. The original [contact and exterior corrections](STAGE_3C_SPONZA_CINEMATIC_DAY_INTEGRATION_REVIEW.md) remain in place.

## Focused Release checks

The [ordinary Editor](../../../logs/pre_editor/standard-day/ordinary/scene.log) exercised the visible Sandbox, Content Browser and Cinematic presentation. For the following frame and provider measurements I reused the [Day checks](../../../tools/cinematic_day/editor.py) with a [separate observation executable](../../../logs/pre_editor/standard-day/Observe.props). It links the standard Release engine and EditorCore and reads the deployed shaders. Only this executable used a private preferences folder, scheduled scene and camera requests, provider logging, frame readback and uncapped timings. The normal build and F5 use none of these. The ordinary session reported VSync on and a 60 FPS limit.

The [observer build](../../../logs/pre_editor/standard-day/observer64-build.log) had a C4566 character conversion warning for a minus sign in a copied tooltip. While preparing the checks, a Python module name collision also started two unintended Debug sessions. The visible one closed normally. I stopped the hidden process after the window close attempt. I corrected the import path before validation and excluded both starts from the results.

On this 8 GiB RTX 3070 Laptop GPU (driver 610.88), the checks required at least 7,300 MiB of free GPU memory at launch, over 40 GiB of disk and over 4,520,749,868 bytes of available physical and commit headroom each. The running checks kept over 35 GiB disk and over 600 MiB host headroom, with 75 ms GPU sampling. The engine retained its 1,024 MiB reserve. The Day runner used its additional 1,260 MiB floor for Showcase. Complete Q6 used its existing 1,024 MiB floor. These are sampled minima. A shadow setting of High (4096) does not imply a live shadow owner in every scene.

[Frame, material and provider records](../../../logs/pre_editor/standard-day/focused.json) cover the actual selected states at native 1920 × 1080, 4× MSAA and 16× AF. Each link below opens a captured viewport. The two material counts give matching records and records with the new response enabled. Free memory is the session minimum in MiB.

| Scene | Lighting and reflections observed | Matching / enabled | Free |
| --- | --- | ---: | ---: |
| [Sponza Day Cinematic](../../../logs/pre_editor/standard-day/read-cinematic/Startup.png) | 415 GELM draws, GEHF, current GERV, environment and one directional light | 32 / 32 | 1,821 |
| [Original Sponza Day](../../../logs/pre_editor/standard-day/read-day/Startup.png) | 401 GELM draws, GEHF, current GERV and environment | 28 / 0 | 2,313 |
| [Original Sponza Night](../../../logs/pre_editor/standard-day/read-night/Startup.png) | Live environment, two directional and 22 local lights. Day field and GERV released | 28 / 0 | 2,045 |
| [Complete Night Q6](../../../logs/pre_editor/standard-day/read-q6/Startup.png) | 401 GELM draws, mixed High Fidelity, Queued Exact reflections | 28 / 0 | 1,602 |
| [Same Q6, explicit Hybrid](../../../logs/pre_editor/standard-day/read-hybrid/Startup.png) | Same mixed field, Hybrid reflections active | 28 / 0 | 1,516 |
| [Bistro Day](../../../logs/pre_editor/standard-day/read-bistro/Startup.png) | 322 GELM draws, GEHF, current GERV and environment | 115 / 0 | 2,496 |
| [Bistro Night](../../../logs/pre_editor/standard-day/read-bistronight/Startup.png) | 1,591 GELM draws, GEHF, VDC3 compact lighting, 32 local reflection probes and projected planar reflection | 115 / 0 | 1,826 |
| [Emerald Square Day](../../../logs/pre_editor/standard-day/read-emerald/Startup.png) | Live environment, one directional and one local light, projected planar reflection, no field | 110 / 0 | 1,972 |
| [Emerald Square Night](../../../logs/pre_editor/standard-day/read-emeraldnight/Startup.png) | Live environment, 108 local lights, 109-source diffuse bounce active and projected planar reflection, no field | 118 / 0 | 1,825 |

Each session presented the empty Sandbox before the requested scene. The [Day to Night switch](../../../logs/pre_editor/standard-day/night/scene.log) also changed between two populated documents in the same Editor. The [Q6 log](../../../logs/pre_editor/standard-day/q6/scene.log) records outgoing resource retirement followed by **23,708,569 of 23,708,569** measured sites. The [provider trace](../../../logs/pre_editor/standard-day/q6/provider.csv) progressed from queue preparation to Queued Exact before capture. An additional [Hybrid check](../../../logs/pre_editor/standard-day/hybrid/provider.csv) used the historical opt-in only for that process. The separate Forward Exact control was not qualified. No reflection mode override was added to Visual Studio or the normal Showcase launcher.

Original Sponza Day, Bistro Day and Emerald Day matched their earlier opening camera, linear buffer and display bytes. Original Night matched its previous camera, RGBA and display PNG. One of 2,073,600 pixels differed in the half-float blue channel by 0.00003052. For Q6, Bistro Night and Emerald Night the evidence covers actual presentation, active providers, material admission and shutdown. It does not establish pixel parity with a prior release. No legacy material acquired the new response. The tests do not cover every camera, every pair of scene transitions or other unrequested providers.

The ten observation sessions recorded 988 scheduled frames in total, including the repeat described below. Each had zero allocation refusals, zero managed GPU bytes at exit, no recorded lightmap fallback and a normal exit. Captures reported no GL error. Peak managed memory across these checks was 6,408,753,013 bytes in Q6 Hybrid. Both Cinematic sessions peaked at 6,104,924,717 bytes and retained at least 1,821 MiB free. All 77 texture records were present, with 4,675,250,789 resident texture bytes. The engine verified 445,268,900 bytes of High Fidelity data and 669,863,444 total lighting bytes at admission.

## Appearance and frame time

[Opening view](../../../logs/pre_editor/standard-day/read-cinematic/Startup.png) · [Upper Gallery](../../../logs/pre_editor/standard-day/read-cinematic/Upper%20Gallery.png) · [Fountain](../../../logs/pre_editor/standard-day/read-cinematic/Fountain.png) · [Sun Court](../../../logs/pre_editor/standard-day/read-cinematic/Sun%20Court.png)

All four native Cinematic views matched the [Release 09 record](../../../logs/pre_editor/cinematic-day/qual11/results.json) in camera matrix, linear RGBA16F, display RGBA and lossless PNG in both checks. This establishes visual preservation at those poses despite the changed build and project paths.

Upper Gallery was the slowest reviewed motion window. I used its existing 120-frame stationary and 120-frame lateral sweep (−0.14 to +0.14), with 119 adjacent frame-start intervals per window. The [existing measurement](../../../tools/cinematic_day/measure.py) excludes the camera ramp, settling, loading and capture from timing and uses nearest-rank percentiles. I repeated just this focused check with populated caches because more intervals crossed 1/60 s on the first run. The other cameras were captured without timing sweeps.

| Build and window | Mean FPS | Mean ms | p95 ms | Worst ms | Above 16⅔ ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| Review, still | 66.68 | 15.00 | 15.99 | 16.65 | 0 / 119 |
| [Standard, still](../../../logs/pre_editor/standard-day/read-cinematic/results.json) | 66.38 | 15.06 | 15.95 | 16.51 | 0 / 119 |
| [Repeat, still](../../../logs/pre_editor/standard-day/read-warm/results.json) | 66.83 | 14.96 | 15.89 | 16.03 | 0 / 119 |
| Review, moving | 62.68 | 15.95 | 16.87 | 17.23 | 14 / 119 |
| Standard, moving | 62.16 | 16.09 | 16.94 | 17.07 | 27 / 119 |
| Repeat, moving | 62.64 | 15.97 | 16.92 | 17.24 | 21 / 119 |

The two motion means were 0.83% and 0.08% below the review in FPS. Moving p95 increased by 0.067 and 0.048 ms. These short samples show no material change in average throughput. **Frame pacing remains an issue.** Both runs exceeded the frame budget more often than the reference. The cause and repeatability of that increase are unresolved. The data cannot establish sustained 60 FPS, thermal stability or performance during scene changes and shadow invalidation. The objective stays open without a waiver.

The reviewed visual limits also remain. Fine cloth weave and embroidery can look too sharp or shimmer in motion. Thin fittings and shadow edges are sensitive to subpixel movement. Watch for small bright points at floor and wall contacts. Some dark recesses and paving receive less reflected light than the offline reference. No change was made to exposure, normal strength, texture detail, shadows or lighting to improve the numbers.

## Disk Cleanup

C: had 58.53 GiB available at task entry. Free space immediately before cleanup was **50.34 GiB** (54,047,223,808 bytes) and immediately afterward **56.86 GiB** (61,054,504,960 bytes). The [cleanup ledger](../../../logs/pre_editor/standard-day/cleanup.json) records **7,006,265,864 allocated bytes reclaimed** (6.53 GiB) across 1,454 untracked, reproducible, single-link files. Volume free space increased by 7,007,281,152 bytes. The extra 1,015,288 bytes of volume movement are outside the measured savings.

| Removed from this task | Files | Allocated bytes |
| --- | ---: | ---: |
| Private derived texture cache | 1,013 | 6,434,037,760 |
| Private derived mesh cache | 322 | 537,513,984 |
| Private shader program cache | 104 | 14,061,568 |
| Observer MSVC intermediates | 15 | 20,652,552 |

The [file list](../../../logs/pre_editor/standard-day/retirement-identities.json) records each physical identity once. The follow-up audit found zero remaining eligible files. Ordinary Editor caches, the standard Release, Release 09, both Night recovery and pre-build snapshots, all source, lighting and generation records, project files, historical references, executable identities and validation evidence were retained. Local projects and the recoverable evidence still require substantial space. First opens may grow user caches again. C: remained above the 20 GiB minimum and the 40–50 GiB target. No external storage was used.

The four worktrees remain at `C:/dev/GEngine`, `C:/dev/GEngine-physics`, `C:/dev/GEngine-pre-editor` and `C:/dev/GEngine-rendering`. No worktree was removed. Nothing required salvage (0 bytes).

[Before cleanup](../../../logs/pre_editor/standard-day/beforeclose.json) and [after cleanup](../../../logs/pre_editor/standard-day/postclose.json), the Release identity, all 318 deployed assets, runtime DLLs, 339 frozen Release 09 files, 792 reviewed Day project files, 182 Night recovery files, 396 Night project files and all 1,783 solver blocks verified. All 11,449 pre-existing Showcase files retained their content hashes. Exactly 718 new files matched the binding record, with no unexpected paths. `Open-Sponza-Night-Reference.cmd --verify` also returned the accepted Q6 root after cleanup.

**Stopped for Owner inspection of the unified standard Release Editor.** Stage 3C remains **OPEN and UNPUBLISHED**. No LookDev-2C, Night Cinematic generation, Emerald R4B, staging, commit, tag, push or publication was initiated.
