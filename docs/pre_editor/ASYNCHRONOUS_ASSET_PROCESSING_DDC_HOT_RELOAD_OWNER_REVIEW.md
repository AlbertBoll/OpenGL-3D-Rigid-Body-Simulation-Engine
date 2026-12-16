# Asynchronous asset processing, local DDC and hot reload

**15 December 2026 · Release x64 · Asset Processing Build 9 recovery record**

## Integration status

On 16 December 2026 UTC the Owner approved [Progressive Scene Loading Build 8](PROGRESSIVE_SCENE_LOADING_OWNER_REVIEW.md#owner-decision) after manual review. The [integrated checkpoint](../../pre-editor-checkpoints/asset-pipeline-progressive-loading-approved.json) retains the asynchronous processing pipeline, local DDC and asset hot reload. No separate manual Asset Processing PASS is recorded. The measurements and identities below describe the original [Build 9 handoff](../../logs/pre_editor/asset-pipeline-progressive-loading-publication/preserved/ASYNCHRONOUS_ASSET_PROCESSING_DDC_HOT_RELOAD_OWNER_REVIEW.md) and its earlier test builds. The reviewed integrated Editor has a different executable identity.

The Editor now prepares assets in the background, reuses validated textures and static meshes across restarts, and replaces live project assets without reopening the scene. In the matched Sponza runs, the first valid viewport arrived **5.33 s earlier cold** and **5.03 s earlier warm**. The measured restart took 32.41 s. Native rendering can still interrupt input and presentation.

**Build 9 was the standalone handoff.** Build 7 supplied the full-scene measurements. The final change removed an unnecessary 64 MiB upload during a material edit and released images after their last binding disappeared. A focused test verified this on build 9.

The [approved Shader Infrastructure checkpoint](SHADER_INFRASTRUCTURE_COMPLETION_OWNER_REVIEW.md) at `222905b5e1d75c5d8cabc8c0cdc6544001229bff` is the parent of the integrated checkpoint and the base for the Build 9 source overlay. Phase 43 remains rejected and unpublished. All outstanding qualifications remain in force.

[Release package](../../logs/pre_editor/asset-pipeline/handoff.zip) · [Changed source](../../logs/pre_editor/asset-pipeline/handoff-source.zip) · [Timing comparison](../../logs/pre_editor/asset-pipeline/comparison.json) · [Final ownership check](../../logs/pre_editor/asset-pipeline/labPruned/measure.json)

## Historical Build 9 review procedure

Extract the Build 9 [package](../../logs/pre_editor/asset-pipeline/handoff.zip) into an empty folder and use the executable relative to that folder. The small detached project contains a floor, an instance material override, and the 4096 × 4096 wood texture imported during validation. It opens separately from the canonical showcase.

```powershell
& .\bin\Development\Release\GEngineEditor\GEngineEditor.exe --project "C:\dev\GEngine-pre-editor\runtime\tmp\asset-pipeline\labFinal\GEngine Showcase\GEngine Showcase.geproject"
```

1. Drag [AssetStudy.glb](../../runtime/tmp/asset-pipeline/labFinal/AssetStudy.glb) into **Content Browser**. Choose **Prepare preview**, inspect it, then **Import asset**. Check the bottom **Tasks** button for the result. The original project and installed collections should stay untouched.
2. In a text editor, open the scratch [Override.gematerial](../../runtime/tmp/asset-pipeline/labFinal/GEngine%20Showcase/Assets/Override.gematerial). In `bindings.BaseColor` change just `id` to `6d800f974476a420` and `uri` to `project://Assets/Textures/NewFloor_BaseColor/NewFloor_BaseColor.getexture`. Save. Expect [wood](../../logs/pre_editor/asset-pipeline/labPruned/onlyWood.png) in place of [stone](../../logs/pre_editor/asset-pipeline/labPruned/stable.png). Undo the text edit and save to restore stone. The material's own ID and the scene stay unchanged. **Diagnostics → Asset hot reload** shows pending edits. **Tasks** offers cancellation while running and Retry after cancellation or failure.
3. For the full-scene check, open the [detached showcase](../../runtime/tmp/asset-pipeline/GEngine%20Showcase/GEngine%20Showcase.geproject) with the same executable. Drag **Scenes → Bistro → Integrated Appearance** into the viewport, then **Scenes → Sponza → Atrium - Native Reference**. Inspect texture detail, lighting and input after each presentation. Restart once to see cache reuse. No cache purge, benchmark campaign or fault injection is needed.

The first launch in a different Windows profile can be cold. These scratch paths and the links under `logs` are local review aids. The ZIP contains the ordinary runtime, without projects, evidence, user data or prewarmed caches.

## Measurements and decision

I used the Owner-reviewed executable as the control, the same verified 5,015-file project copy, startup scene, path, [preferences](../../logs/pre_editor/asset-pipeline/reviewCold/start-scene-views.txt) and trace settings. The ordinary SDL/ImGui Editor ran on a Ryzen 9 5900HX and RTX 3070 Laptop 8 GiB, NVIDIA 610.88, OpenGL 4.6. The startup client was 1280 × 810, with a fixed 1920 × 1080 viewport target, 4× MSAA, 16× AF setting and High shadows. Switching used a maximized Editor. No private renderer or performance mode was used.

Each pair consists of one empty Editor profile and one new process using that profile. OS file caches and driver caches were left intact. These observations include scheduling, machine and cache variability. They establish engineering scale, without statistical confidence bounds. The measured difference includes scheduling and existing cache reuse as well as the new mesh cache.

**Evidence boundary.** Build 7 produced the [cold](../../logs/pre_editor/asset-pipeline/reviewCold/measure.json) and [warm](../../logs/pre_editor/asset-pipeline/reviewWarm/measure.json) full-scene results, the round trip and the 4K import. The subsequent [two-file change](../../logs/pre_editor/asset-pipeline/owner-delta.diff) concerns the last texture binding during a live material edit. Build 9 is the delivered executable. Its focused verification covered restart, changed dependencies, a failed batch after upload and retirement. The scene-opening, importer, shader, rendering and DDC implementations are identical between those two builds. The full-scene figures belong to build 7.

| Sponza, 157 entities, 72 image uploads | [Control cold](../../logs/pre_editor/asset-pipeline/controlCold/measure.json) | Build 7 cold | [Control warm](../../logs/pre_editor/asset-pipeline/controlWarm/measure.json) | Build 7 warm |
| --- | ---: | ---: | ---: | ---: |
| First loading feedback, s | 1.529 | 0.838 | 0.781 | 0.784 |
| Request to first valid presentation, s | 74.512 | 69.178 | 37.444 | 32.412 |
| Deserialized to scene resources ready, s | 51.840 | 48.318 | 29.755 | 24.589 |
| Sum of image job intervals, s | 57.648 | 53.805 | 13.341 | 10.847 |
| Sum of image admission intervals, s | 2.201 | 1.977 | 1.706 | 1.509 |
| Base image hits / exact mip hits | 0 / 0 | 0 / 0 | 72 / 27 | 72 / 35 |
| Shader binary hits / programs from source | 0 / 45 | 0 / 45 | 45 / 0 | 45 / 0 |
| Derived texture + mesh files, MiB | 3,113.7 | 3,385.4 | 3,481.6 | 3,743.2 |
| Sampled peak process private bytes, MiB | 7,320.6 | 7,327.4 | 7,558.7 | 7,545.3 |
| Process peak working set, MiB | 990.4 | 1,009.1 | 957.4 | 965.0 |
| Maximum opening update gap, ms / count over 500 ms | 1,356.74 / 5 | 748.20 / 4 | 752.26 / 1 | 754.57 / 1 |
| Clocked frame-start P95 / P99, ms | 18.26 / 39.59 | 18.17 / 41.30 | 21.26 / 42.04 | 22.63 / 41.39 |

Presentation improved **7.16% cold** and **13.44% warm** against the control. The resource interval improved 6.80% and 17.36%. Build 7's warm presentation was 53.15% shorter than its cold launch. Worker intervals overlap each other and rendering. They cannot be added to wall time. The opening gap includes initialization before the first timed frame. Frame-start percentiles use 10 MHz performance counters through the first settled capture, excluding later edits and switches. They are loading diagnostics. Cold P99 and warm P95 increased. Steady-state qualification remains open.

The control already reused all 72 base textures. Build 7 wrote 72 bases and 35 complete mip products on the cold run. It reused all of them after restart and stored another 31 mip products. Warm uploads therefore carried **4,787,098,920 bytes** versus **4,026,531,840 bytes** cold. The 104 eligible mesh requests produced 101 writes and three same-run hits, then 104 hits. Their 101 files cost 155,907,188 bytes. Model job intervals including parsing fell from 2,586 to 1,371 ms. The warm derived footprint grew 261.5 MiB over the control, including the extra mip products. Process memory came from the [existing sampler](../../logs/pre_editor/campaign-b/switch.py) at roughly 180 ms intervals. A sampled maximum can miss a transient peak. All four openings reported exactly 6,379,989,668 managed GPU bytes, including 5,368,709,040 texture bytes, and zero allocation refusals.

### What the audit changed

The control first inventoried materials on a worker, then read them again on the main thread. Lookahead stopped at the current material. Image preparation and upload dominated the resource interval. The existing import queue, shader service, GPU ownership rules, thumbnail store and exact PNG/mip cache already handled substantial parts of the problem.

A [first scheduling candidate](../../logs/pre_editor/asset-pipeline/candCold/measure.json) made cold presentation worse at **80.319 s**, despite a [34.075 s restart](../../logs/pre_editor/asset-pipeline/candWarm/measure.json). An unfinished lookahead that had become required could keep occupying the speculative slot. Promoting its ticket allowed the next image to start under the existing reservation. Prefetch consumption rose from 62 to 71 of 72 cold requests, with 36 promotions cold and seven warm. The slower result remains recorded. I kept one lookahead and declined extra worker pools, a second task manager, serialized material graphs and whole-package import snapshots.

## Behavior in the Editor

### Import, cancellation and recovery

The small fixture uses a real Sponza floor model and a distinct override on primitive 2. The camera, light and model stay in the scene. Only detached project inputs were edited.

| Check | Observed result |
| --- | --- |
| [Texture intake](../../logs/pre_editor/asset-pipeline/labFinal/inspection.png) and [task result](../../logs/pre_editor/asset-pipeline/labFinal/taskImport.png) | Build 7 [prepared](../../logs/pre_editor/asset-pipeline/labFinal/preparing.png) and imported a 4096 × 4096 sRGB PNG through the ordinary preview and review UI. The new project source matched the external PNG byte for byte. The [first ready state](../../logs/pre_editor/asset-pipeline/labFinal/preview.png) preceded the visible preview. The full preview appeared before import. Maximum measured gaps in the preview and import click windows were 17.91 and 20.76 ms. |
| [Running](../../logs/pre_editor/asset-pipeline/labFinal/attaching.png), [canceled](../../logs/pre_editor/asset-pipeline/labFinal/afterCancel.png), [retried](../../logs/pre_editor/asset-pipeline/labFinal/done.png) | Adding that texture to the live override was canceled before publication. The stone viewport was unchanged. Retry prepared one image, wrote one cache entry and transferred 64 MiB in a 1,367 ms task. The wood changed 50,248 sampled pixels. |
| [Failed source](../../logs/pre_editor/asset-pipeline/labFinal/failure.png) and [repair](../../logs/pre_editor/asset-pipeline/labFinal/hit.png) | A partial save of the newly referenced PNG produced an invalid-header diagnostic with the old image still visible. Restoring its bytes hit the DDC. The identical live image required zero upload. [All comparisons and timings](../../logs/pre_editor/asset-pipeline/labFinal/measure.json) include the canceled and failed events. |
| [Model import](../../logs/pre_editor/asset-pipeline/labChecked/imported.png), [reimport](../../logs/pre_editor/asset-pipeline/labChecked/reimport.png) and [restart](../../logs/pre_editor/asset-pipeline/labRestart/stable.png) | Build 4 imported a [GLB with 3,021 vertices and 3,105 triangles](../../logs/pre_editor/asset-pipeline/labChecked/preview.png). A deliberately corrupted final byte of its mesh product caused regeneration to the original SHA-256. An external +0.34 m vertex shift needed **Reimport source**. Only the descriptor's source rows changed semantically. The red override, model ID and scene bytes survived restart. Build 5 imported the matching mesh with one hit out of one and restored the original geometry. |
| [Stale input, identity and shader checks](../../logs/pre_editor/asset-pipeline/labRestart/measure.json) | A newer save canceled obsolete work. Malformed data, a different material ID and a wrong binding kept the previous generation. A valid Masked material automatically requested a program. Its native first use measured 353.30 ms with a 366.87 ms frame gap. The [earlier checks](../../logs/pre_editor/asset-pipeline/labChecked/measure.json) include the cancellation, wrong ID and exact pixel comparisons. |

An early [development run](../../logs/pre_editor/asset-pipeline/labInitial/GEngine.log) exposed broad invalidation on a parent timestamp and a Windows rename failure while the destination was open. The watcher now treats only name changes as subtree edits. The model writer keeps source pins, releases the destination pin and compares its original bytes immediately before the atomic rename. A redundant event from our own small descriptor save is suppressed only on byte identity. There is no cross-process compare-and-swap guarantee for a competing writer in the final rename interval.

### Last binding and rollback on the delivered build

Restoring the original binding in build 7 retained an extra **89,478,484 bytes** of texture storage until scene close. Build 8 retired the last unused image but still uploaded a changed texture in the same batch that detached it. Build 9 determines the incoming binding set before decoding. The [build 8](../../logs/pre_editor/asset-pipeline/labOwnership/measure.json) and [build 9](../../logs/pre_editor/asset-pipeline/labPruned/measure.json) checks used the same eight file writes in the same order and continued the same local profile. The build 9 restart reused its base, mip and normalized mesh.

| Build 9 operation | Upload | Managed texture bytes after operation | Task time | Max frame gap |
| --- | ---: | ---: | ---: | ---: |
| Two materials, invalid second binding, previous image retained | 64 MiB | 89,478,484 | 578 ms | 65.81 ms |
| Valid pair, original texture still used by the other material | 64 MiB | 178,956,968 | 599 ms | 35.65 ms |
| Remove the original texture's last binding | 0 | 89,478,484 | 117 ms | 18.08 ms |
| Restore the original and change the now-detached wood texture together | 64 MiB | 89,478,484 | 650 ms | 78.88 ms |

The last operation previously transferred 128 MiB in 1,883 ms. The avoided image is identifiable in the work counts. Cache state differed for that image between builds, so the elapsed delta is illustrative. The [failure](../../logs/pre_editor/asset-pipeline/labPruned/refused.png) and [restoration](../../logs/pre_editor/asset-pipeline/labPruned/restored.png) both matched the starting pixels. Editing the detached texture again generated zero reloads in the 1.6 s observation. There were no retirement errors, allocation refusals or temporary rollback files. The test project matched its pre-edit hashes, including the imported source.

### Full scene, baked validity and responsiveness

On [warm Sponza](../../logs/pre_editor/asset-pipeline/reviewWarm/stable.png), I changed the floor tint, restored the tint while changing the base image orientation, then restored the exact original descriptor. The [event record](../../logs/pre_editor/asset-pipeline/reviewWarm/edits.jsonl) and [Editor log](../../logs/pre_editor/asset-pipeline/reviewWarm/GEngine.log) distinguish source saves, task work and the result appearing in the log.

| Build 7 edit | Bindings checked | DDC / transfer | Task | Save to observed result | Max frame gap |
| --- | ---: | --- | ---: | ---: | ---: |
| [Tint only](../../logs/pre_editor/asset-pipeline/reviewWarm/stale.png) | 1 | No image work | 112 ms | 895 ms | **737 ms** |
| [Orientation and tint](../../logs/pre_editor/asset-pipeline/reviewWarm/changed.png) | 1 | 1 write / 64 MiB | 3,433 ms | 3,876 ms | 45.93 ms |
| [Original bytes](../../logs/pre_editor/asset-pipeline/reviewWarm/recovered.png) | 1 | 1 hit / 64 MiB | 2,783 ms | 3,174 ms | 60.57 ms |

The project retained its source image, asset IDs, authored scene and full mip chain. The Editor warned that baked lighting was out of date and used scene lighting while the inputs differed. The restored inputs rebound **401** static draws. Checking the bake's recorded dependencies still costs time even on an image hit. This is conservative whole-bake validity. Regional rebuilding and interactive baking remain separate work.

**A short task can still coincide with a long visible stall.** Frame 3395 began 14.6 ms after the first save, before the reload task. Switching to scene lighting coincided with 734.23 ms of opaque-pass CPU time versus 11.70 ms of opaque GPU time in a 736.13 ms frame. The [pass trace](../../logs/pre_editor/asset-pipeline/reviewWarm/passes-1.csv) localizes the stall but cannot identify the driver's internal cause. The first-use limitation remains open, including the historical 461, 517 and 470 ms observations. The control and build 7 cold runs also recorded native first-use maxima of 609.32 and 628.85 ms.

### Sponza → Bistro → Sponza

| Ordinary Content Browser switch | First draw / presentation / input, s | Peak managed GPU bytes so far | Max update gap | Lighting |
| --- | --- | ---: | ---: | --- |
| [Bistro](../../logs/pre_editor/asset-pipeline/reviewWarm/bistro.png) | 71.693 / 71.782 / 71.783 | 6,470,066,632 | 1,493.38 ms | 127 draws |
| [Sponza return](../../logs/pre_editor/asset-pipeline/reviewWarm/focusRestored.png) | 47.463 / 47.550 / 47.550 | 6,483,512,430 | 154.95 ms | 401 draws |

The [opening trace](../../logs/pre_editor/asset-pipeline/reviewWarm/opening.csv) orders the incoming draw, publication, presentation and input for all three generations. Bistro had 175 base writes, 57 of 353 eligible mesh hits and a native first-use maximum of 634.97 ms. The return reused 72 bases, 66 mip products and 104 of 104 eligible mesh products. These switches include rollback preparation and different cache histories. They are separate from startup measurements. Peak sampled rollback storage was 499,122,084 bytes, peak working set 1.33 GiB and maximum sampled private bytes 7.83 GiB. Both switches finished with no allocation refusals. The process exited normally with zero rollback files. Successful switching and failed asset transactions were exercised. There was no forced full-scene allocation failure.

The same 665 × 226 RGB rectangle inside the 1280 × 810 Editor capture, starting at (281, 239), matched across the control, cold, warm and restored Sponza images. The [first return capture](../../logs/pre_editor/asset-pipeline/reviewWarm/returned.png) differed on 226 pixels, all on the single left-hand focus border. Moving focus to the bottom panel restored the full 150,290-pixel match. [Both comparisons](../../logs/pre_editor/asset-pipeline/comparison.json) are retained. This checks a displayed crop, without claiming a full-resolution or temporal visual qualification. The trace still reports missing published sky previews for Kloppenheim and San Giuseppe. Kloppenheim also failed in the control. Both scenes presented with their environment and lighting.

## Architecture and limits

| Responsibility | Implementation and boundary |
| --- | --- |
| Identity and dependencies | [Scene inventory](../../GEngine/src/Project/SceneResourceInventory.inl) walks instances, primitive overrides and effective material bindings in first-use order. It checks stable IDs against portable URIs, carries parsed materials to publication and orders distinct texture references. Project sources and settings remain editable. Installed and engine assets retain their read-only boundary. Replacing content does not allocate a new scene identity. |
| Scheduling | [Scene opening](../../GEngineEditor/src/SceneOpening.inl) reuses the [thumbnail service's upload queue](../../GEngineEditor/src/ThumbnailService.cpp). Two workers during opening, one ordinary authoring worker afterward. Speculative model reads use at most seven siblings and 4 MiB of the remaining 64 MiB request allowance. One speculative image uses a separate existing reservation and cannot borrow movable importer pixels. Explicit scene work takes priority. Opening admission retains the 4 MiB, four-call and 2 ms checks with the indivisible-mesh exception. Driver completion can exceed the admission budget. |
| Local storage | [Common file policy](../../GEngine/src/Assets/LocalDerivedData.h) factors the existing per-producer lock, bounded eviction and temporary-file installation. Writers wait up to 250 ms, close the full file and replace it in the same directory. Oldest eligible entries go first. Pinned files that cannot be removed stay charged. Each producer preserves the existing 2 GiB local write reserve. Contention, missing files, failed integrity checks and write failures allow normal regeneration. The campaign's separate disk policy is below. |
| Texture products | [Existing .gdt path](../../GEngine/src/Project/DerivedTextureCache.inl), 6 GiB, 1,024 entries and 128 MiB payload cap. Eligible PNG keys include producer version, project ID and file path, SHA-256 of encoded bytes, role, color space, orientation, mip intent and border requirement. Tail keys also include the channel layout and GL driver. Header, dimensions, lengths and payload digests are verified. Exact packed ORM requires the established constant-channel test. Sharing now also checks format compatibility. Other images retain normal import. |
| Static geometry | [Mesh normalization](../../GEngine/src/Mesh/MeshImportNormalization.cpp) caches [validated normalized arrays](../../GEngine/src/Mesh/DerivedMesh.inl) of at least 128 KiB under `DerivedMeshes-v1`, capped at 512 MiB and 1,024 files. SHA-256 binds the versioned native float/index layout, compiler configuration, ordered attribute and index data, transforms, material slots and normalization options. The importer supplies current lengths, ranges, hierarchy, mappings and metadata. A digest covers the key, lengths and payload, followed by normal mesh validation. Only normalization and tangent generation can be skipped. Tiny meshes and cheap material records do not justify another disk format. |
| Watching and cancellation | [Directory notification](../../GEngineEditor/src/ProjectAssetWatch.h) tracks the editable project. It resolves case-insensitive changes and directory renames against live model packages, texture descriptors, material records and their sources. Overflow rechecks the active set. Saves coalesce for 350 ms. A batch contains up to 64 texture/material targets plus their needed inputs, or one model package. Newer saves, scene changes or cancellation discard obsolete work. [Diagnostics](../../logs/pre_editor/asset-pipeline/reviewWarm/diagnostics.png) offers pending-change controls. Manual **Reload asset** remains available if notifications are unavailable. Background monitoring covers live references, without continuously indexing unused files. |
| Replacement | [Worker preparation](../../GEngineEditor/src/AssetReload.h) and the [publication steps](../../GEngineEditor/src/AssetReload.inl) check document revision, drafts, IDs, the original material cache, fresh source digests and read pins. The worker prepares one image at a time within the smaller of the image allowance and 256 MiB. The GL thread uploads up to 4 MiB of rows or one mesh per step, requests required programs from the existing shader service, and [checks every replacement](../../GEngine/src/Renderer/SceneRenderResources.cpp) before committing stable material handles. Failed candidates release staged owners. The old generation remains usable. |
| Models | [Reimport source](../../GEngine/src/Project/ProjectAsset.cpp) explicitly authorizes updating changed revision and byte fields in a project model. [Document replacement](../../GEngine/src/Project/SceneDocumentResources.cpp) preserves entity IDs, poses, draw slots and instance overrides. Failed saves restore the old renderers. Changed hierarchy, primitive inventory, incompatible defaults, shared sibling packages, mirrored geometry or fitted colliders can require reopening, refitting or a separate import. Raw model edits never silently rewrite the package. |
| Editor and validity | [Tasks](../../GEngineEditor/src/BackgroundTasks.inl) uses existing task providers and reports review, steps, actual image or mesh counts, cache reuse, diagnostics and permitted actions. A completed image counter can precede shader and source verification. Baked inputs are treated as unverified on change. A worker checks recorded source hashes, and the existing scene and geometry checks still govern acceptance. Unresolved edits cannot silently restore a current bake. |

The two derived stores live under `%LOCALAPPDATA%\GEngine\Editor` beside the existing program, thumbnail and environment stores. A miss uses the source importer. No distributed service, additional scheduler, asset database, lossy conversion, forced resolution cut, LOD change or background OpenGL uploader was introduced. Scene switching retains Campaign B's managed budget, device reserve, exact rollback and GPU reader retirement. The [thumbnail contract](THUMBNAIL_CACHE_AND_RESOURCE_ISOLATION_OWNER_REVIEW.md) still allows an uncached card to be dragged without speculative scene residency. [Shader Infrastructure](SHADER_INFRASTRUCTURE_COMPLETION_OWNER_REVIEW.md) retains its isolated compiler, automatic requests and transactional program and lighting updates.

**Remaining constraints.** Saving an asset, **Replace source**, GL allocation, mip generation, indivisible meshes, final publication and native first draws can occupy the foreground. Cancellation is cooperative. A running importer or driver call can finish before teardown. Cache hits still require input validation, source translation where applicable, and any necessary GPU transfer. Missing watcher support requires manual reload. The tests did not force watcher overflow, disk exhaustion, hardware loss or a competing cross-process writer. No claim is made about unsupported model conversions, arbitrary scene scales or all driver versions.

## Research applied

The [shared reference index](../../../GEngine-References/REFERENCE_INDEX.md) at `C:/dev/GEngine-References` now documents five additional public snapshots. The [verified inventory](../../logs/pre_editor/asset-pipeline/handoff-verified.json) records their hashes and the two existing Epic snapshots. These are design references. The implementation uses GEngine's own importers, worker budgets and ownership model.

- Epic's [Derived Data Cache](https://dev.epicgames.com/documentation/en-us/unreal-engine/using-derived-data-cache-in-unreal-engine) and [FAssetCompilingManager](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/FAssetCompilingManager) informed disposable products and budgeted completion across task providers.
- [Interchange](https://dev.epicgames.com/documentation/en-us/unreal-engine/interchange-framework-in-unreal-engine) and [Asynchronous Asset Loading](https://dev.epicgames.com/documentation/en-us/unreal-engine/asynchronous-asset-loading-in-unreal-engine) informed translation before installation, portable references and ownership through handoff.
- Unity's [Asset Database refresh](https://docs.unity3d.com/6000.0/Documentation/Manual/AssetDatabaseRefreshing.html) and [parallel import](https://docs.unity3d.com/6000.0/Documentation/Manual/ParallelImport.html) informed dependency discovery, superseding saves and bounded worker concurrency.
- Mokhov, Mitchell and Peyton Jones, [Build systems à la carte, Theory and practice](https://doi.org/10.1017/S0956796820000088), especially [section 6](https://simon.peytonjones.org/assets/pdfs/build-systems-jfp.pdf), informed the separation between scheduling work and deciding what must be rebuilt. The Windows implementation follows [directory change notifications](https://learn.microsoft.com/en-us/windows/win32/api/winbase/nf-winbase-readdirectorychangesw) and [canceling outstanding I/O](https://learn.microsoft.com/en-us/windows/win32/api/ioapiset/nf-ioapiset-cancelioex).
- I consulted the publisher's [C++ Concurrency in Action chapter 3 preview](https://livebook.manning.com/book/c-plus-plus-concurrency-in-action-second-edition/chapter-3) for shared-state design. Only the [Game Engine Architecture author site](https://www.gameenginebook.com/) was available. I found no accessible full copies of the commercial books.

## Build, recovery and preservation

The final [MSBuild record](../../logs/pre_editor/asset-pipeline/build9.json) and [log](../../logs/pre_editor/asset-pipeline/build9.log) identify Visual Studio 2022, Release x64, `GEngine.sln /t:GEngineEditor /p:Configuration=Release /p:Platform=x64 /m:4 /nr:false`. Build 9 succeeded with zero warnings and zero errors. The target included its normal dependency closure. The [manifest](../../logs/pre_editor/asset-pipeline/handoff.json) gives every changed path, runtime file and SHA-256. The [verification record](../../logs/pre_editor/asset-pipeline/handoff-verified.json) covers archive readback, source and project comparisons and evidence identities.

| Artifact | SHA-256 |
| --- | --- |
| Build 9 Editor inside the package, AMD64, 9,133,568 bytes | `36d76479f582eb84a00d83e9ab6443731f70920d64f0ea9dd0d2bc8e528942aa` |
| [Complete Release ZIP](../../logs/pre_editor/asset-pipeline/handoff.zip), 499,002,193 bytes | `4a624b12251d51024da050abc7c9d07a16f06e273bce08dc5ad84ae000a45c72` |
| [Source ZIP](../../logs/pre_editor/asset-pipeline/handoff-source.zip), 26 modified and five new files | `71a374e48e18a73bbd354f3e1ef7743170cc51e8a3e542d99f5223bdd5f87a9d` |
| Final manifest | `bb1125bc40e558d363d51527486ae8ecfdc237807d6f4a4bbe2adb5cf0341573` |
| Final verification | `ef0bd69b78ca40e3eeaab1a9d62affbe6ed0f9375f0a1330585433f24e08e482` |
| [Owner-reviewed control](../../logs/pre_editor/asset-pipeline/incoming.json) | `fe4b9631ba41791eea79ad8d3afd2c5a8a35ad73c9041ab46b120cfb0b92d878` |
| [Build 4, GLB and corrupt entry](../../logs/pre_editor/asset-pipeline/build4.json) | `687cbcf5d1074c061b278aa12b35519f721365769f4c4c79efea462db34c1af6` |
| [Build 5, restart and variant request](../../logs/pre_editor/asset-pipeline/build5.json) | `896c02b55c28ad2914bfee62481e9821644d0a9977cbd8f981f85106f1c69aab` |
| [Build 6, slower cold candidate](../../logs/pre_editor/asset-pipeline/build6.json) | `c608afb9ef4c9df86296d50611b0853a5cbc59b4d1986e0a15cc9ebe6ea28d94` |
| [Build 7, full scenes and PNG import](../../logs/pre_editor/asset-pipeline/release.json) | `28185321166172906fd898dfb8c2de9e1311392ff29ccd34b18d617946b60b38` |
| [Build 8, intermediate ownership correction](../../logs/pre_editor/asset-pipeline/build8-overlay.json) | `071029f229b117ef4cc9390f625e07840ca75bc8dcd400d5110a07b42fe7eec2` |

For exact recovery, extract **handoff.zip** in an empty location, keep its relative layout and point the Editor at a project. For source recovery, apply **handoff-source.zip** to a separate copy of the approved commit. All 324 runtime members matched the installed bytes, including 12 DLLs. Only the executable and the GEngine and GEngineEditorCore static libraries differ from the incoming package. All 323 non-executable members match build 7. Both the canonical showcase and its detached full copy matched [all 5,015 recorded members](../../logs/pre_editor/local-release-baseline/showcase.json), 3,471,517,709 bytes each.

Keep the [earlier measured package](../../logs/pre_editor/asset-pipeline/release.zip), [measured source](../../logs/pre_editor/asset-pipeline/release-source.zip), [intermediate overlay](../../logs/pre_editor/asset-pipeline/build8-overlay.zip) and [original evidence verification](../../logs/pre_editor/asset-pipeline/release-verified.json). The [publication receipt](SHADER_INFRASTRUCTURE_PUBLICATION_RECEIPT.md) explains how to restore the approved Shader Infrastructure package and separate Owner executable overlay. Both were rechecked along with the approved Campaign B and thumbnail archives.

### Disk and worktrees

The [space log](../../logs/pre_editor/asset-pipeline/space.csv) has 418 samples. Available space fell as low as 36.24 GiB during testing and ended near 40.59 GiB. Cleanup began under the 40 GiB policy. No recorded sample reached the 20 GiB suspension point. An interrupted build left its [partial log](../../logs/pre_editor/asset-pipeline/build3.log) and a 49-second monitoring gap at 22:52:35–22:53:24 UTC. Monitoring resumed and build 4 completed successfully.

Gross reclamation was **19,674,265,677 bytes (18.32 GiB)** including generated data created and later discarded by this study. This includes [672 individually verified duplicates](../../logs/pre_editor/asset-pipeline/reclaimed.json) of preserved runtime assets, [duplicate isolated IBL products](../../logs/pre_editor/asset-pipeline/closed-ibl.json) and closed, isolated test caches with [per-profile inventories](../../logs/pre_editor/asset-pipeline/release-verified.json). No approved binaries, original recovery archives, user caches or unique evidence were removed. All four worktrees remain in place at `C:/dev/GEngine`, `C:/dev/GEngine-pre-editor`, `C:/dev/GEngine-physics` and `C:/dev/GEngine-rendering`. No worktree was removed and no salvage was required (0 bytes).

## Requirements carried forward

The [controlling roadmap](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md#mandatory-open-visual-acceptance-criteria) and all previous qualification decisions stand. **All six visual criteria remain open.**

1. Keep Campaign B full-resolution residency, mip detail and visual fidelity. [Campaign C research remains closed without adoption](DEMAND_DRIVEN_TEXTURE_RESIDENCY_CLOSURE.md).
2. Static lighting and visibility still require natural shadow detail, multi-bounce response, contact fidelity and resolution of light leaks, bright blocks and discontinuities.
3. Surface detail and PBR still require convincing relief, correct normal and tangent interpretation and material response.
4. Generalization and final visual qualification require matched Cycles references, complete frames, details and continuous movement.
5. View-dependent lighting correctness and temporal stability remain mandatory across movement, grazing angles, unseen views and cuts.
6. Independent scene rendering generalization remains pending. Sun Temple and San Miguel were untouched.

Retain the four frozen Sponza Day/Night and Bistro Interior/Exterior workloads, original cameras, motion and dirty shadows, 1920 × 1080 physical, 4× MSAA, 16× AF, High shadows, 32 contributing lights and six independent shadow owners. The requirements remain ≥60 FPS, whole-frame P95 ≤16.67 ms, P99 ≤20 ms, strict non-regression and the existing [measurement-policy decision](../../logs/pre_editor/phase-43/calibration-03/measurement-disposition.md). Preserve [Campaign B's Recovery comparison](GPU_RESOURCE_RESIDENCY_ARCHITECTURE_OWNER_REVIEW.md) of ≥95% FPS and tail increases limited to the greater of 5% or 0.2 ms at P95 and 5% or 0.5 ms at P99. Moving Frontage P99 was 11.3232 ms against 11.09493 ms. Campaign A's stationary miss, three scoped Café exceptions, daylight misses and all other historical dispositions remain recorded.

The [remaining roadmap obligations](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md) include presentation and display mapping, expensive selection, upper Entry and other reflection defects, large-scene collision, interactive lighting builds, regional invalidation and restoration after Undo. Reference/Motion/Cost, OD-11, Milestone D exit and final human inspection still apply. There was no lighting redesign, collision cooking, animation, baking or texture residency campaign here.

**Historical boundary.** The standalone Build 9 handoff ended before publication. The subsequent [Owner decision](PROGRESSIVE_SCENE_LOADING_OWNER_REVIEW.md#owner-decision) applies to Progressive Scene Loading Build 8.
