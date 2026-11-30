# Phase 33A final asset import review

The Owner accepted the EnvironmentEditor release. This delivery adds review before publication for static models, textures, PBR materials and recursive folders in the same Editor window. The public x64 package contains 1,860 runtime files alongside the new executable. [Release executable](../../../bin/Release/FinalAssetImport-x64/application/GEngineEditor.exe)

Executable SHA-256 `b908d57a9fba2ce89a9a8eb5000e45335861eefd352e660f1eb0b043c6ffeb44`.

## What the Release did

| Import operation | Verified result | Actual Editor captures |
| --- | --- | --- |
| Model and orientation | The Work Lamp showed 25 nodes, 12 meshes, 5,008 unique vertices, 2,244 unique triangles and five material slots. A 2× scale and explicit Z-up conversion changed the extents from 0.584 × 0.5013 × 0.2475 m to 1.168 × 0.4951 × 1.003 m. The relocated project reopened the oriented model with the original source folder offline. | [Model preview](../../../logs/pre_editor/phase-33/final-asset-import-01/screenshots/117-final-model-studio.png) · [Normalization](../../../logs/pre_editor/phase-33/final-asset-import-01/screenshots/118-final-normalization.png) · [Reopened model](../../../logs/pre_editor/phase-33/final-asset-import-01/screenshots/relocated-model.png) |
| Texture | The inspector displayed a 64 × 64 four-channel PNG in RGBA, RGB and individual channels. Switching channels uses the same uploaded image. The machine rejected a 65,536 × 1 PNG against its 32,768-pixel edge limit. Correcting the source and retrying the same job produced the expected 64 × 64 preview. | [RGBA](../../../logs/pre_editor/phase-33/final-asset-import-01/screenshots/119-final-rgba.png) · [Alpha](../../../logs/pre_editor/phase-33/final-asset-import-01/screenshots/120-final-alpha.png) · [Hardware limit](../../../logs/pre_editor/phase-33/final-asset-import-01/screenshots/original-edge-cap.png) · [Retry](../../../logs/pre_editor/phase-33/final-asset-import-01/screenshots/retry-revalidated.png) |
| PBR material | Three JPGs produced a textured draft sphere. Explicitly confirmed Base Color, Positive-Y Normal and packed ORM bindings published five slots over three unique texture assets. AO, Roughness and Metallic retained R, G and B respectively. | [Source mapping](../../../logs/pre_editor/phase-33/final-asset-import-01/screenshots/121-final-slot-mapping.png) · [Material sphere](../../../logs/pre_editor/phase-33/final-asset-import-01/screenshots/122-final-material-sphere.png) |
| Folder and dependencies | The native folder picker and a Windows Explorer folder drop both opened review. In the nine-file test, three groups published with four sidecars. An unsupported text file and a user-skipped model with a missing binary made up the remaining two entries. A destination conflict and a change to a reviewed source both blocked publication. | [Source tree](../../../logs/pre_editor/phase-33/final-asset-import-01/screenshots/123-final-folder-tree.png) · [Explorer drop](../../../logs/pre_editor/phase-33/final-asset-import-01/screenshots/123-explorer-folder.png) · [Missing dependency](../../../logs/pre_editor/phase-33/final-asset-import-01/screenshots/124-final-dependency-review.png) · [Batch result](../../../logs/pre_editor/phase-33/final-asset-import-01/screenshots/124-final-batch-summary.png) · [Changed source](../../../logs/pre_editor/phase-33/final-asset-import-01/screenshots/124-final-source-revision.png) · [Occupied destination](../../../logs/pre_editor/phase-33/final-asset-import-01/screenshots/occupied-destination-feedback.png) |
| Jobs and recovery | Jobs survived workspace switches. On reopening a disposable project, Jobs offered removal for the recognized, unlocked, inventoried staging group. After removal, the unrelated directory and its file remained intact. An interruption before a recoverable inventory exists requires manual inspection. | [Recovery](../../../logs/pre_editor/phase-33/final-asset-import-01/screenshots/125-final-recovery.png) · [Result](../../../logs/pre_editor/phase-33/final-asset-import-01/screenshots/125-recovery-result.png) |

Publication rechecks the captured source bytes on the asset worker and renames each complete dependency group into its project folder. Model and material rendering use the existing preview studio. The original-size image inspector uploads up to 512 KiB of rows per update on this hardware. Channel changes use a private display swizzle. The 3D studio target is bounded to 1,536 pixels on its longest side.

The static model provider admits GLB/glTF 2.0, OBJ/MTL and its existing verified FBX subset. Rigged, animated or morphed models require an explicitly prepared compatible static source. Texture sources are PNG and JPEG. Unknown material packings need manual channel assignment. Folder scans admit 4,096 entries at up to 24 levels. Each project admits 16 active jobs, each dependency group up to 256 MiB of captured source data, and each material up to 32 candidate images. Individual complete groups can be published separately.

## Pokémon frame times

The packaged executable opened the actual private project using its copied display preferences. The RTX 3070 Laptop GPU ran on AC at 2560 × 1440 and 60 Hz. The observed scene viewport was 1544 × 674 at effective 16× MSAA, actual swap interval 1. The configured 165 FPS manual limiter was inactive. Each cold-preparation row is the first preparation in that process. The OS file cache was left intact.

The shipping table uses arrival times of consecutive frame IDs in the existing per-frame timing output, observed at roughly 1 ms resolution. The rows below have complete consecutive-frame coverage. Percentiles and maxima are milliseconds.

| Shipping interval | Frames | P50 | P95 | P99 | Maximum | Over 25 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Pokémon Gallery before review | 240 | 16.02 | 18.02 | 18.06 | 19.05 | 0 |
| First model preparation | 134 | 16.05 | 18.05 | 18.12 | 18.15 | 0 |
| Model idle | 239 | 16.06 | 18.07 | 18.40 | 19.11 | 0 |
| Model orbit | 256 | 16.05 | 18.06 | 18.24 | 18.32 | 0 |
| First texture preparation | 131 | 16.04 | 18.06 | 18.18 | 18.36 | 0 |
| Texture idle | 239 | 16.07 | 18.07 | 18.31 | 20.10 | 0 |
| Texture channel changes | 82 | 16.06 | 18.09 | 18.95 | 18.95 | 0 |
| First material preparation | 131 | 16.07 | 18.05 | 18.09 | 18.42 | 0 |
| Material idle | 239 | 16.06 | 18.09 | 18.24 | 18.79 | 0 |
| Material orbit | 171 | 16.05 | 18.06 | 18.15 | 18.24 | 0 |
| Pokémon Gallery after return | 239 | 16.05 | 18.07 | 18.12 | 18.64 | 0 |

The two model reopens had idle maxima of 19.98 and 18.45 ms. Across 2,339 sampled scene, prepare, idle, camera and channel intervals, none exceeded 25 ms. Six longer intervals were recorded in the five segments that opened the blocking native file picker. The largest was 685.11 ms. Picker-open segments include time waiting for the selection. They are excluded from the steady-preview rows. The preceding shipping build had one 26.03 ms frame during first model preparation. [Final shipping intervals and coverage](../../../logs/pre_editor/phase-33/final-asset-import-01/shipping191/durations.json) · [Previous Release sample](../../../logs/pre_editor/phase-33/final-asset-import-01/pokemon/durations.json)

A separately linked diagnostic Release measured the in-engine frame clock in the same workflow before the final image-admission change. Scene P50/P95/P99/max were 16.68/17.60/18.31/18.37 ms before review and 16.64/17.41/17.97/18.24 ms after return. Model orbit P95/P99 were 17.68/18.33 ms and material orbit 17.59/17.93 ms. P95 CPU time in preview preparation/submission was 1.035 ms for model orbit and 0.617 ms for material orbit, falling to 0.007 and 0.008 ms while idle. The timed scene GPU passes totaled 1.63 ms at P95 before review and 1.50 ms after return. The importer has no complete preview GPU frame timer. Both shipping pass records and diagnostic counters showed zero scene submissions while these previews occupied the host. [In-engine frame and cost measurements](../../../logs/pre_editor/phase-33/final-asset-import-01/observed/durations.json)

The original and relocated project descriptors agreed on entity count, project and asset IDs, source hashes, bindings and model statistics. All 199 checked private project files retained their original hashes. The final review processes exited with code zero. [Project and package readback](../../../logs/pre_editor/phase-33/final-asset-import-01/verification.json)

## Owner inspection

1. Open the relocated [Harbor Study project](<../../../runtime/tmp/phase33/final-asset-import/Relocated/Harbor Study.geproject>). In Project Assets, open Models → Bench Lamp and double-click the model. Inspect the hierarchy and the oriented bounds.
2. In a disposable Sandbox use Content Browser → Import. Pick a model, PNG or PBR set, choose **Prepare preview**, inspect the sources, then cancel or publish. For PBR, inspect the normal convention and individual packed channels before confirming the bindings.
3. Drop a mixed folder into the bottom Content Browser. Inspect a required dependency, try a conflicting destination, then publish the ready groups. **Jobs** shows outstanding work and any recoverable staging inventory.

The functional captures for the model, PBR set and mixed-folder publication were taken on Release build 190. Build 191 added original-image GPU admission and tightened retry handling. The relocated-model, Explorer-drop, conflict, hardware-limit, retry and recovery captures are from the packaged build 191. An intermediate Release build crashed on material preview after linking a stale engine object. Its evidence is retained. The rebuilt Release displayed and published the material, and the final package subsequently exercised the same preview on PokémonBattleSandbox.

**READY_FOR_OWNER_FINAL_QUALITY_REVIEW**
