# Thumbnail Cache & Resource Isolation

**Scoped Owner PASS · 14 December 2026 · Standard Release x64**

## Owner decision

The Owner completed manual review and approved Thumbnail Cache & Resource Isolation as the current development baseline. The PASS covers persistent capture from the active scene, reuse across sessions, dependency checks and stale images, preview camera and refresh controls, and bounded thumbnail resources with priority for explicit opens. The Owner authorized publication on `pre-editor/refactor` with annotated tag `pre-editor-thumbnail-cache-isolation-approved`. The [checkpoint and recovery record](../../pre-editor-checkpoints/thumbnail-cache-isolation-approved.json) identifies the selected sources and exact package.

The approved Editor has SHA-256 `aa614934f3990df3a48c5ad694263da4d22592ce2580f771e0702f6a6a239617`. It is in the [review ZIP](../../logs/pre_editor/thumbnail-isolation/review.zip) and the [independent preserved copy](../../logs/pre_editor/thumbnail-isolation-publication/preserved/review.zip). Both archives have SHA-256 `bda0c451f671afac98cd8993e901d3e7bcbfd2f91bbc1d455bef221ada93cff5`.

Phase 43 remains **rejected and unpublished**. All six mandatory visual criteria, previous performance misses, defects, exceptions and qualification requirements remain open or retain their recorded dispositions. This scoped approval starts no further campaign.

## Observed behavior

Sponza, Bistro and Industrial Warehouse each produced a persistent scene thumbnail. On restart, the ordinary Editor opened only Sponza and displayed all three saved images. The three images used **1.69 MiB** of managed GPU memory. The largest thumbnail charge observed during refresh was **2.81 MiB**, including the previous image and readback.

[Exact Release package](../../logs/pre_editor/thumbnail-isolation/review.zip) · [Build and member hashes](../../logs/pre_editor/thumbnail-isolation/review.json) · [Verification](../../logs/pre_editor/thumbnail-isolation/verified.json) · [Open acceptance criteria](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md#mandatory-open-visual-acceptance-criteria)

## Editor workflow

To inspect the approved build, extract the complete review ZIP into a separate directory, preserve its layout and run `bin/Development/Release/GEngineEditor/GEngineEditor.exe`. Open the normal Showcase project. The verification visits used a private profile and a detached project. Each profile populates its own cache.

1. In Project Assets → Scenes, open a saved scene. An uncached entry shows a [scene icon](../../logs/pre_editor/thumbnail-isolation/visits/review/placeholder.png). Dragging it into the viewport or double-clicking uses the usual open path.
2. In Edit mode, set a view and choose **Save preview camera** from the active [scene card menu](../../logs/pre_editor/thumbnail-isolation/visits/cold/menu.png) or viewport camera menu. Move away, then choose **Refresh thumbnail**. This explicitly returns the active viewport to the saved camera. With no bookmark, refresh captures the current view.
3. For another scene, choose **Refresh on next open**. The [previous image stays visible](../../logs/pre_editor/thumbnail-isolation/visits/review/bistroStale.png) with an amber **Stale** label. Open it to allow a fresh capture. Restart the Editor and browse the same folders.

## Implementation and boundaries

The previous cache-miss path could deserialize an inactive scene, prepare assets and submit another scene render. [SceneOpening](../../GEngineEditor/src/SceneOpening.inl) now serves explicit opens. [ThumbnailPreparation](../../GEngineEditor/src/ThumbnailPreparation.h) and [ThumbnailService](../../GEngineEditor/src/ThumbnailService.cpp) route scene cards away from model and material preview generation. Existing studio previews keep their own paths.

- [ProjectEditorHost](../../GEngineEditor/src/ProjectEditorHost.cpp) and [SceneViewportWorkspace](../../GEngineEditor/src/SceneViewportWorkspace.inl) supply a successful resolved Edit view for the published scene and current extent. On Demand can reuse its completed view. Trial frames, dirty documents, working poses, pending display changes, lighting fallback and active manipulation cannot publish a new image.
- [SceneThumbnails](../../GEngineEditor/src/SceneThumbnails.inl) fits the resolved linear color into a private 512 × 288 target and applies authored display settings without Editor guides. It reuses the [fenced transfer](../../GEngineEditor/src/ThumbnailTransfers.h) and the asset queue. The graphics thread polls fences with zero timeout. The worker handles cache reads, signatures and atomic replacement. The previous image remains available through verification and save.
- There is one cancellable scene cache job with a 2.8125 MiB queue reservation for pixels and metadata. The existing file signature table is capped at 12,288 rows. Scene cards retain at most eight GPU images, evicting older inactive entries first. New allocations check an 8 MiB ceiling against the shared Thumbnail charge and Campaign B's available headroom including device reserve. Explicit opening cancels optional work and retires card storage after the outgoing GPU fence, before admission. No scene geometry, material texture set or shadow maps are allocated to make a card.
- [ThumbnailDiskCache](../../GEngineEditor/src/ThumbnailDiskCache.h) stores records under the Editor profile's `Thumbnails-v1/Scenes`, keyed by project identity, project path and scene URI. A checksum protects the image and metadata. Device and shader recipe changes, missing files or SHA-256 mismatches make an intact image stale. Compatible v4 images can serve as stale fallbacks. Corrupt or absent records yield a placeholder. File identity, change time, size and NTFS update sequence permit signature reuse. Without proof the worker hashes content.
- Dependencies cover the scene, model records and sources, materials, texture records and sources, environment and probe inputs, directional lightmaps, reflection visibility and active irradiance fields as applicable. [ProjectAssetBrowser](../../GEngineEditor/src/ProjectAssetBrowser.cpp), [EnvironmentStudio](../../GEngineEditor/src/EnvironmentStudio.inl) and [EnvironmentWorkspace](../../GEngineEditor/src/EnvironmentWorkspace.inl) notify the cache. Use **Refresh library** after external changes. The service also checks on cache load. The [host](../../GEngineEditor/src/ProjectEditorHost.h) and [service](../../GEngineEditor/src/ThumbnailService.h) interfaces connect the existing menus and viewport.

The preview camera is a local bookmark in the cached record. Clearing or evicting that record removes the bookmark. A background refresh never moves the user's camera. If the saved view differs, the image can stay stale until explicit refresh or a matching view. Low headroom, oversized metadata or unverifiable inputs can also defer replacement. Save edits, reset working poses or reopen externally changed content before retrying. There is no continuous filesystem watcher.

## Ordinary Editor observations

The [standard solution build](../../logs/pre_editor/thumbnail-isolation/candidate-build.log) targeted `GEngineEditor` in Release x64 with Visual Studio 2022 MSBuild 17.14.51. It completed with zero warnings and zero errors. Tests used the normal `--project` entry point, the existing foreground-checked desktop inputs and a [detached Showcase](../../logs/pre_editor/thumbnail-isolation/fixture.json) on an RTX 3070 Laptop GPU with 8 GiB. The 2560 × 1360 client used fixed 1920 × 1080 rendering, 4× MSAA, 16× AF, High shadows and saved VSync settings.

| Scene after restart | Signed files | Asset IDs | Record bytes | Active textures / mesh / shadows in MiB | Lit draws |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Sponza](../../logs/pre_editor/thumbnail-isolation/visits/restart/sponza.png) | 395 | 210 | 642,484 | 5,120.00 / 154.99 / 320 | 401 |
| [Bistro](../../logs/pre_editor/thumbnail-isolation/visits/restart/bistro.png) | 3,032 | 1,572 | 1,017,826 | 3,680.17 / 213.90 / 320 | 127 |
| [Warehouse](../../logs/pre_editor/thumbnail-isolation/visits/restart/warehouse.png) | 90 | 49 | 602,657 | 145.33 / 6.04 / 712 | 151 |

Each row reports active resource charges while that scene was open. The [review trace](../../logs/pre_editor/thumbnail-isolation/visits/review/opening.csv) shows the same texture, mesh and shadow charges before and after each card operation for that active scene. All three views retained 4096 × 5 directional shadow storage, with additional local shadows in Warehouse. The [Editor log](../../logs/pre_editor/thumbnail-isolation/visits/review/GEngine.log) and lighting rows show the existing baked draws without fallback and zero allocation refusals at presentation.

### What ran

- **Cold cache, earlier build.** [Physical inputs](../../logs/pre_editor/thumbnail-isolation/visits/cold/actions.csv) and the [loading trace](../../logs/pre_editor/thumbnail-isolation/visits/cold/opening.csv) show automatic captures for all three scenes, dragging uncached Bistro and Warehouse into the viewport, saving the Sponza preview camera and requesting an inactive Bistro refresh. The [run identity](../../logs/pre_editor/thumbnail-isolation/visits/cold/run.json) differs from the review build. This visit exposed clipped placeholder text and a first-save signature directory issue. The candidate uses a glyph and creates the directory on first flush. The cold sequence was not repeated in full.
- **Review executable.** Sponza restored all 395 signatures. [Looking away](../../logs/pre_editor/thumbnail-isolation/visits/review/away.png) and [refreshing](../../logs/pre_editor/thumbnail-isolation/visits/review/restored.png) recalled the saved camera across sessions. A [whitespace edit](../../logs/pre_editor/thumbnail-isolation/vary.json) changed only a detached Warehouse material, preserving its length, modification time and parsed value. The old image appeared [marked stale](../../logs/pre_editor/thumbnail-isolation/visits/review/depStale.png). [Restoring the original bytes](../../logs/pre_editor/thumbnail-isolation/restore.json) returned the card to [fresh](../../logs/pre_editor/thumbnail-isolation/visits/review/warehouse.png) on the next check. The queued Bistro request survived restart, drag-open succeeded, and the Editor [replaced the stale card](../../logs/pre_editor/thumbnail-isolation/visits/review/bistro.png) after presentation. The [same visit](../../logs/pre_editor/thumbnail-isolation/visits/review/actions.csv) switched to Warehouse, refreshed it and [displayed cached Bistro](../../logs/pre_editor/thumbnail-isolation/visits/review/wBistro.png).
- **Same executable restarted.** [Only Sponza opened](../../logs/pre_editor/thumbnail-isolation/visits/restart/opening.csv). All 3,517 signature checks reused verified entries. The three [saved records](../../logs/pre_editor/thumbnail-isolation/cards/review/cards.json) and [post-restart records](../../logs/pre_editor/thumbnail-isolation/cards/final/cards.json) matched byte for byte. There was no scene capture or save. Demand to display took 548 ms for Bistro and 65 ms for Warehouse on this visit. Each image added 589,824 bytes. The [GPU report](../../logs/pre_editor/thumbnail-isolation/visits/restart/gpu-memory.csv) shows 1,769,472 thumbnail bytes at peak, zero refusals and zero live bytes on exit.

### Interaction and fidelity

| Review visit | Request to enabled input | Capture CPU time | Capture submission to card commit | Longest frame interval during refresh |
| --- | ---: | ---: | ---: | ---: |
| Sponza | 37.38 s | 1.001 ms | 129 ms | 17.59 ms |
| Bistro | 41.30 s | 2.832 ms | 638 ms | 17.74 ms |
| Warehouse | 2.09 s | 0.613 ms | 82 ms | 18.19 ms |

The [timing sample](../../logs/pre_editor/thumbnail-isolation/timing.json) aligns existing [frame starts](../../logs/pre_editor/thumbnail-isolation/visits/review/passes-1.csv.clock.csv) with the loading trace. Capture CPU time includes dependency collection and GPU submission. Commit latency includes asynchronous work. During the 498 ms Bistro cache read with Warehouse active, 30 frame intervals had a 16.68 ms median and 17.57 ms maximum. The refresh samples cover 8, 39 and 5 intervals respectively. Adjacent windows include longer gaps, up to 144.09 ms approaching Bistro presentation. These short VSync observations cannot establish the formal performance gates.

The highest sampled thumbnail charge was 2,949,120 bytes during replacement. The timed switch trace recorded a managed high-water mark of 6,415,729,968 bytes. All three processes exited normally with no switch temporary files left. The timed visit did not emit a separate shutdown memory CSV. The [cold visit](../../logs/pre_editor/thumbnail-isolation/visits/cold/gpu-memory.csv) and same-build restart both recorded zero live bytes on exit.

[Viewport comparisons](../../logs/pre_editor/thumbnail-isolation/crops.json) used matching 930 × 502 desktop crops. Against Campaign B, Bistro matched exactly and Sponza differed at six pixels by at most one 8-bit level. Warehouse matched exactly across refresh and Bistro loading. Sponza differed at eight pixels by at most one level while browsing after restart. The saved-camera return differed from its initial view at 92 pixels, maximum 15 levels. No visible loss appeared in the inspected crops. These checks cover representative views only.

### Remaining obligations

Kloppenheim 05 separated sky and San Giuseppe Bridge Daylight still reported unreadable standalone environment preview images. Scene cards succeeded. Keep the existing cold-start and switch delays, loading stalls, shadow allocation limits, selection costs, large-scene collision requirements, display mapping, light leaks and reflection defects including the upper Entry gap open. Preserve every prior performance gate and miss, including Campaign A stationary Frontage and Campaign B moving Frontage P99 of 11.3232 ms against 11.09493 ms.

The [controlling roadmap](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md#mandatory-open-visual-acceptance-criteria) now records all six mandatory visual criteria. These include full-residency fidelity, view-dependent response and temporal stability, matched Cycles comparisons and an initial UE4 Sun Temple result before future corrections. San Miguel remains available. Neither scene was used here. Phase 43 remains rejected and unpublished. There was no renderer change, texture streaming, lighting rebake, new campaign or acceptance exception.

## Exact build and recovery

The [Campaign B review](GPU_RESOURCE_RESIDENCY_ARCHITECTURE_OWNER_REVIEW.md) and [publication receipt](GPU_RESOURCE_RESIDENCY_PUBLICATION_RECEIPT.md) remain unchanged. The parent checkpoint is `212717e44bc96b5d8194d03f23a0f9c46986bffc`, tagged `pre-editor-campaign-b-gpu-residency-approved`. The annotated tag object is `429dcb9df4b6fb525d02edcbe7c6515ace7b07a1`. The [entry inventory](../../logs/pre_editor/thumbnail-isolation/before.json) matched the approved 971-file source set. The ordinary executable at entry matched the receipt's separate installed build. Its complete package was saved before building.

| Local artifact | SHA-256 |
| --- | --- |
| Approved Campaign B executable inside the preserved ZIP | `9f8038ddf761e5ee1d2472c338506b62ce9ab9537fbb79645e0cdff4c31d133a` |
| [Approved ZIP](../../logs/pre_editor/campaign-b/integrated03.zip) and [preserved copy](../../logs/pre_editor/campaign-b-publication/preserved/integrated03.zip) | `aa9b07337067ff7fdbf4fa743b7871da51489bb7ca938e3cd813e1338a1e796f` |
| [Pre-build installation backup](../../logs/pre_editor/thumbnail-isolation/before.zip) | `6b8bf823d90fe56a192464ac1d9a7b2be668551b1ccc755c9fe4cfe1779e6c9f` |
| Review executable, PE AMD64, 8,775,680 bytes | `aa614934f3990df3a48c5ad694263da4d22592ce2580f771e0702f6a6a239617` |
| [Review ZIP with all 298 members](../../logs/pre_editor/thumbnail-isolation/review.zip) | `bda0c451f671afac98cd8993e901d3e7bcbfd2f91bbc1d455bef221ada93cff5` |
| [Compiled source changes, 12 files](../../logs/pre_editor/thumbnail-isolation/review-source.zip) | `c16fd60aafde10c4a1051e08ca98715f76914efbf0c27ed4d9ea014ef5db037d` |

Only the executable changed in the Release package. The 12 DLLs, 281 runtime assets and startup lists, and four libraries matched Campaign B. [Final checks](../../logs/pre_editor/thumbnail-isolation/verified.json) covered 1,610 source, build and package inputs. The [working source changes](../../logs/pre_editor/thumbnail-isolation/working-source.zip) differ from the compiled sources solely by removal of one trailing blank line from `SceneThumbnails.inl`. Both versions are preserved. The review and roadmap are separate from the source ZIPs.

[Disk sampling](../../logs/pre_editor/thumbnail-isolation/disk.csv) recorded 86.86 GiB free at entry and a 76.80 GiB low. [Verified cleanup](../../logs/pre_editor/thumbnail-isolation/cleanup.json) removed 5,530 disposable files totaling 8.56 GiB from the private copy and profile, leaving 85.38 GiB free. All 5,015 original Showcase files matched their inventory. The [local evidence index](../../logs/pre_editor/thumbnail-isolation/SHA256SUMS) and [closeout](../../logs/pre_editor/thumbnail-isolation/closeout.json) identify the retained artifacts.

## Publication verification

[Verification](../../logs/pre_editor/thumbnail-isolation-publication/verified.json) covered all 298 package members and 1,312 recorded inputs. The sole input difference was the documented trailing blank line in `SceneThumbnails.inl`. The executable in the ordinary output directory had SHA-256 `4475a287c3357c35a8f311f26149154376a4bd9dbba3be678e9eadd3bcf54865` and remains outside this PASS. The other 297 installed files matched the reviewed package. No rebuild or repeat of the accepted tests was needed.

The [original handoff](../../logs/pre_editor/thumbnail-isolation-publication/preserved/THUMBNAIL_CACHE_AND_RESOURCE_ISOLATION_OWNER_REVIEW.md) and [roadmap at handoff](../../logs/pre_editor/thumbnail-isolation-publication/preserved/handoff-roadmap.md) retain the bytes identified by the original closeout. Links into `logs/` and the Campaign B publication receipt refer to local evidence. Retain the complete approved package and matching dependencies before later builds.
