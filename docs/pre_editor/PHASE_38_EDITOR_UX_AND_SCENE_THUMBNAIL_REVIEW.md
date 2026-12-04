# Phase 38 Environment editing and Scene thumbnails

**Renewed Owner review requested.** The ordinary Release Editor restores the 14 visible RenderingShowcase thumbnails in **3.33 s**, down from **12.65 s** in a fresh process with valid card images. The first appears in **0.82 s**, down from **3.67 s**. World Settings and the embedded Environment Editor now support dragging and precise entry. The Phase 38 cold-processing gate remains **FAILED**. [Release Editor](../../bin/Release/GEngineEditor/GEngineEditor.exe) · [RenderingShowcase project](C:/dev/GEngine-LocalProjects/RenderingShowcase/RenderingShowcase.geproject)

Release x64 SHA-256 `cf2848be07200c874bc29f530b6043145c91a9cda38713e1585e155f7b9923c7`. The comparison executable was the previous HDR quality Release, SHA-256 `06a183970675c05942f772cc836a6ce5ead1f0c38eec05e787c01529f04b8f60`. Both ran with the ordinary Release runtime assets. [Input and executable identities](../../logs/pre_editor/phase-38/cards-ux-01/delivery.json)

## Environment controls

Drag horizontally to change **Environment rotation**, **IBL intensity** or **Background intensity**. Alt-drag for fine adjustment, Ctrl-click or double-click to type, and right-click to reset. Rotation and background brightness preview during the gesture. Release creates one scene Undo entry. Escape restores the starting value. IBL intensity is saved for indirect material lighting in Phase 39. The workspace uses the same controls for exposure, panorama zoom and its six-face look-around settings. Preview Undo/Redo stays within that workspace. [World Settings during a drag](../../logs/pre_editor/phase-38/cards-showcase-controls/rotation-drag.png) · [Environment Editor during a drag](../../logs/pre_editor/phase-38/cards-showcase-controls/exposure-drag.png)

In an independent editable copy of Environment Showcase, a 100-pixel drag changed rotation from 0° to 35°. One Undo restored 0° and one Redo restored 35°. Escape during another drag kept 35°. Signed text entry saved exactly −37.25° and IBL intensity 2.375. Escape during a subsequent text edit kept 2.375. A 100-pixel Alt-drag changed background intensity from 1 to 1.02, and reset restored 1. The workspace showed 0 → 1.50 → 0 → 1.50 EV through drag, Undo and Redo. It rounded the typed −1.625 EV for display. Panorama zoom reached 3×. [Saved scene readbacks](../../logs/pre_editor/phase-38/cards-edit-final/authored-readback.json) · [Reset menu](../../logs/pre_editor/phase-38/cards-edit-final/reset-menu.png) · [Workspace Undo](../../logs/pre_editor/phase-38/cards-edit-final/studio-undo.png)

The existing High product remained **Ready** and **Verified and restored**. Its 66,207,756-byte cache file and write time were identical before and after workspace edits. These controls change scene sampling or inspection state. Their path issues no bake, source decode, texture allocation or cache-write request. Saving an authored scene that changes its visible sky does refresh that scene's card. [Workspace cache readback](../../logs/pre_editor/phase-38/cards-edit-final/studio-cache.png) · [Cache file observations](../../logs/pre_editor/phase-38/cards-edit-final/product-state.json)

## Why the cards were slow

Two costs were measured. First, cache checks and full preview generation shared one queue position. Four missing Bistro images at the front of the folder held up valid images below. Second, restoring a single valid card reopened and read every dependency to compare its content hashes. One Sponza inventory covered 389 files and about 2 GiB. The first page of valid cards read **3,595.96 MiB** in the reference process. Names and placeholders already appeared promptly. [Dependency inventory](../../logs/pre_editor/phase-38/cards-ux-01/ordinary-cache-inventory.json) · [Reference first opening](../../logs/pre_editor/phase-38/cards-before/first.png)

The thumbnail service now probes visible requests on its existing worker before admitting expensive misses. For a cache hit it restores the checksummed 512 × 288 RGBA pixels. This path never constructs a scene or prepares models, materials, shadows or an environment. The graphics owner publishes at most one cached Scene image per frame, and defers admission during viewport interaction. Resident cards reuse their existing images.

The worker persists previously verified FNV and SHA-256 signatures. Reuse requires the same volume, file identity, NTFS change record, change time and byte length. A changed file or unavailable native proof takes the full-content path. The shader, driver, project and scene key, per-file expected hashes and pixel checksum are still checked. The signature file is checksummed, atomically replaced and bounded to 12,288 records, about 1.03 MiB. The tested file occupied 531,352 bytes. [Disk validation](../../GEngineEditor/src/ThumbnailDiskCache.h) · [Visible request scheduling and upload](../../GEngineEditor/src/ThumbnailService.cpp)

A genuine miss keeps its placeholder while one bounded preview prepares the saved scene. Persisted pixels use the saved camera and the existing thumbnail renderer. Compatible resident project images and HDR products can be shared after content verification. Other HDR inputs take the existing verified derived-cache or processing path. Leaving the folder withdraws demand and drains obsolete work. The existing bounds of 24 requests, 96 resident cards and two disk slots per hash bucket still apply. [Scene preparation](../../GEngineEditor/src/ThumbnailPreparation.h) · [Environment generation ownership](../../GEngine/src/Project/SceneDocumentResources.cpp)

## Ordinary Editor measurements

Native mouse input opened the actual Scenes folder. Timings are elapsed upper bounds observed from desktop samples roughly 0.13 s apart. A warm reopen retained the GPU images. A fresh process retained the disk images. The candidate's fresh verified case also retained its native file-version records. The separate migration case started with incomplete version records. Process reads include all Editor read I/O in the observation interval. [Measurements](../../logs/pre_editor/phase-38/cards-ux-01/measurements.json) · [Fresh-process cache trace](../../logs/pre_editor/phase-38/cards-verified-session/scene-card-reads.tsv)

| Workload | Previous Release | Final Release |
|---|---:|---:|
| Original mixed cache, Scene names and placeholders visible | ≤0.23 s | ≤0.21 s |
| Same mixed cache, first real image | None by 42.00 s | 0.47 s |
| Same mixed cache, all nine valid visible images | None by 42.00 s | 2.86 s |
| Fresh process, 14 valid images, first / all | 3.67 / 12.65 s | 0.82 / 3.33 s |
| Fresh process, read I/O | 3,595.96 MiB | 10.40 MiB |
| Migration with partial signature history, first / all | — | 3.30 / 5.79 s, 955.39 MiB read |
| Resident folder reopen, all 14 | ≤0.21 s, 0 MiB read | ≤0.21 s, 0 MiB read |
| Bistro Interior active, first / all 14 | 3.69 / 12.55 s | 0.84 / 3.22 s |

All **14,514** dependency references on the verified fresh page used matching native versions. Zero source files needed rehashing. The centers of all 14 displayed images were pixel-identical to the reference capture. [Screen pixel comparison](../../logs/pre_editor/phase-38/cards-ux-01/screen-pixel-check.json)

The mixed-page observation ended with five genuine misses still pending. One intermediate build populated the entire page in **143.88 s**. Full regeneration time on the final build remains unmeasured. Its small genuine miss produced an Environment Showcase card within **2.0 s**. Saving the 35° sky rotation produced different pixels under the same scene key within **1.17 s**, with all 36 dependencies retained. [Original mixed page](../../logs/pre_editor/phase-38/cards-before/first.png) · [Corrected mixed page](../../logs/pre_editor/phase-38/cards-final-mixed/fresh.png) · [Generated card before](../../logs/pre_editor/phase-38/cards-edit-final/card-before.json) · [After the saved edit](../../logs/pre_editor/phase-38/cards-edit-final/card-after.json)

### Frame time and memory

The matched Bistro Interior runs used the saved camera, a 2560 × 1360 Editor client, fixed 1920 × 1080 rendering, 4× MSAA, 16× AF, High shadows and approximately 60 Hz presentation on the RTX 3070 Laptop. Timings use successive frame-begin timestamps. The browse interval was 16 s. The 8.5 s wheel comparison scrolled down and back across Sponza Day, Night and both Lighting Stress variants, then left and reopened the folder. Those four images lacked a current cache key and correctly showed placeholders. [Active Bistro browser](../../logs/pre_editor/phase-38/cards-release-final-01/large-browse.png) · [Scrolling capture](../../logs/pre_editor/phase-38/cards-final-scroll/wheel-bottom.png) · [Scroll request trace](../../logs/pre_editor/phase-38/cards-final-scroll/scene-card-reads.tsv)

| Bistro workload | FPS before / after | Frame P95 before / after | Frame P99 before / after | Editor UI CPU P95 before / after |
|---|---:|---:|---:|---:|
| Restore 14 cached cards | 60.00 / 60.00 | 17.42 / 17.46 ms | 18.10 / 18.40 ms | 0.80 / 0.86 ms |
| Wheel through cached and missing cards | 59.86 / 59.75 | 18.78 / 18.00 ms | 25.14 / 21.92 ms | 1.12 / 1.04 ms |

The scene retained **506 opaque draws**. Opaque GPU P95 was 3.11 / 2.97 ms during restoration and 2.82 / 2.97 ms during wheel interaction. The longest wheel frame was 67.70 / 65.65 ms. Mixed scrolling still incurred about 237 MiB of process reads. The matched 14-card run had the same logical GPU peak of **2,761.30 MiB**, including **7.875 MiB** of thumbnail storage at that peak. Both reported zero admission refusals and zero live accounted bytes at exit. Strict whole-frame parity remains unqualified. The memory figures cover engine-accounted allocations. [Reference GPU accounting](../../logs/pre_editor/phase-38/cards-clock-before-01/gpu-memory.csv) · [Final GPU accounting](../../logs/pre_editor/phase-38/cards-release-final-01/gpu-memory.csv)

Four verified RenderingShowcase images and the signature file were installed into empty ordinary Editor cache slots. The two slots for Bistro Exterior – Lighting Stress already held other assets and were preserved. This card and the Sponza cards can generate on demand. Removing temporary card and derived-texture copies from nine finished comparison profiles recovered **3.44 GiB**. [Exact installation record](../../logs/pre_editor/phase-38/cards-ux-01/owner-cache-install.json) · [Temporary cache cleanup](../../logs/pre_editor/phase-38/cards-ux-01/temporary-cache-cleanup.json)

## Build and Owner inspection

The affected ordinary Release x64 Editor target built with **0 warnings and 0 errors**. Debug x64 built with **0 errors and 0 first-party warnings**. Its dependency recompilation emitted 348 existing external MSVC C4996 checked-iterator warnings. The previous full-solution BCrypt repair and its evidence were retained. [Release build](../../logs/pre_editor/phase-38/cards-ux-01/release-03.log) · [Debug build](../../logs/pre_editor/phase-38/cards-ux-01/debug.log) · [Full-solution linker repair](PHASE_38_LINK_REPAIR.md)

1. Open **RenderingShowcase → Content Browser → Scenes**. Scroll to the Sponza entries, return to the Bistro entries, then leave and reopen the folder. Cached cards should appear ahead of any missing images.
2. Open **Environment Showcase → World Settings → Environment**. Drag rotation, release, then Undo once. Ctrl-click to type a signed angle. Start another drag and press Escape while holding the button. The original sky orientation should return.
3. Choose **Open Environment Editor**. Drag **Preview exposure**, Undo, then zoom the panorama. **Runtime information** shows the published product and cache status. Close the workspace to return to the scene.

High remains the 1024 default, Ultra remains the optional 2048 preset, and all four original 4K HDRIs and the protected scenes match their recorded identities. The **1 ms cold-processing gate remains FAILED**, Bistro Exterior strict whole-frame non-regression and OD-11 remain **INCONCLUSIVE**, and the loading, CPU and process-memory findings stay open. The 60 FPS objective stands. Formal performance qualification remains **SUSPENDED**. The proposed exceptions still require Owner disposition. [HDR quality and original failures](PHASE_38_ENVIRONMENT_QUALITY_REVIEW.md)
