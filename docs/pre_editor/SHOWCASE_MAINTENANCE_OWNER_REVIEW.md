# GEngine Showcase consolidation and Editor responsiveness

The canonical project now has **67 editable scenes in one `Assets/Scenes` hierarchy**, eight physics assembly recipes, and 6,318 native resource descriptors. Of the 626 paths authorized for deletion, 620 were physically deleted and six were preserved as a reusable environment. The standard Visual Studio **Release | x64** Editor opened the consolidated project. Work stops here for Owner review. [Scene inventory with paths and IDs](SHOWCASE_SCENES.csv) · [All 345 original scene dispositions](../../logs/pre_editor/showcase-maintenance/scene-disposition.csv)

## Installed project

Open `C:\dev\GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject`. **Work Lamp** is the startup scene. The old top-level `Scenes` held the assembly catalog. It now lives with the scenes it serves. The Editor reads both layouts and creates new projects using the consolidated layout. [Full directory tree](../../logs/pre_editor/showcase-maintenance/directory-tree.txt)

```text
GEngineShowcase/
  GEngine Showcase.geproject
  Assets/
    Directional Lightmaps/
    Environments/
    Materials/
    Models/
    Reflection Visibility/
    Scenes/
      Assemblies.json
      Bistro/                 10 scenes
        Cobblestone Fidelity/
        Material Only/
        Reflection Study/
      Characters/              3
      Editor Studies/          9
      Environments/            3
      Frozen Workloads/        4
      Getting Started/         2
      Lighting Stress/         3
      Materials & Lighting/   13
      Physics/                17
      Sponza/                  3
    Textures/
  Licenses/
```

| Installed content | Before | After |
| --- | ---: | ---: |
| Editable scenes | 345 | 67 |
| Physics assembly recipes | 8 | 8 |
| Materials | 3,228 | 3,093 |
| Models | 2,604 | 2,580 |
| Textures | 686 | 631 |
| Environments | 17 | 14 |
| Native resource descriptors, excluding scenes | 6,535 | 6,318 |
| HDRI source files | 11 | 11 |
| All project files, including source and attribution | 10,308 | 9,688 |
| Logical project bytes | 4,306,211,686 | 4,080,591,010 |

The retained set includes Intel Sponza day, night and atrium views, NVIDIA Bistro interior and exterior, Industrial Warehouse, the PBR Material Gallery, three character showcases, 17 distinct physics scenes, and nine Editor studies. The original four frozen workload project/scene pairs remain at their pinned paths. The four entries in the browser are their browsing copies. [Installed inventory and workload identities](../../logs/pre_editor/showcase-maintenance/final-integrity.json)

## Bistro and reference preservation

Both **Cafe Frontage** and **Shaded Terrace** remain available in each of these locations under `Assets/Scenes/Bistro`. The existing recovery packages and their member hashes were verified. The file counts below include the two views and every reachable model, source, material, texture, environment and lighting file. A shared dependency is counted once per pair.

| Location | Owner disposition | Files checked |
| --- | --- | ---: |
| Bistro folder itself | Accepted Hybrid-1 | 4,418 |
| Material Only | Material-only Surface Detail, visual disposition pending | 4,418 |
| Cobblestone Fidelity | Comparison candidate, visual disposition pending | 4,417 |

All six scene files match their reviewed bytes. The two additional views in **Reflection Study** preserve inputs for reproducing the comparisons. The three directional lightmaps and both required reflection visibility files remain installed. [Hybrid-1 acceptance and original limitations](HYBRID_1_STATIC_DIRECTIONAL_LIGHTMAP_CLOSURE.md) · [Surface Detail and Cobblestone review](SURFACE_DETAIL_FIDELITY_PILOT_OWNER_REVIEW.md) · [Verified dependency counts and new locations](../../logs/pre_editor/showcase-maintenance/final-integrity.json)

Verification resolved **29,453 project reference edges**. All 67 scene IDs are distinct and match the pre-cleanup IDs. All 6,318 surviving resource descriptors retain their IDs. The complete surviving file set was checked against its pre-cleanup identities, including unreferenced library content. Seven scenes received material URI edits and the retained cubemap received its name and face URI edits. All other surviving files matched their original bytes across relocation. The assembly catalog retained its hash. The four worktrees retain their original HEADs. The cleanup preserved existing worktree edits, checkpoints, original donors and review evidence. [Surviving input identities](../../logs/pre_editor/showcase-maintenance/surviving-inputs.json) · [Final counts and integrity](../../logs/pre_editor/showcase-maintenance/installed.json)

## Physical disk reclamation

| Physically deleted category | Files | Last-link NTFS allocation in bytes |
| --- | ---: | ---: |
| Historical scene copies | 278 | 30,769,776 |
| Superseded import bindings and payloads | 331 | 1,026,200 |
| Obsolete irradiance fields | 6 | 152,510,464 |
| Superseded reflection atlases | 2 | 15,212,544 |
| Duplicate environment previews | 3 | 675,840 |
| Two verified private inspection project copies | 155 | 5,241,568 |
| Generated descriptor indexes | 10 | 11,345,920 |
| Generated card thumbnails | 4 | 2,412,544 |
| Derived environment caches | 8 | 36,306,944 |
| Post-run derived texture caches | 412 | 1,020,055,552 |
| **Total** | **1,209** | **1,275,557,352** |

Each canonical deletion has an itemized recovery basis. The six exceptions were the alternate **Courtyard Terrace (Poly Haven)** descriptor and five distinct face images. They now share one named folder under `Assets/Environments`. The sixth face already had a retained path and is shared. The original developer assets and license files remain available. The cleanup removed empty directories and left no empty directory in the canonical project. [All 626 decisions, recovery sources, and retained paths](../../logs/pre_editor/showcase-maintenance/deletion-inventory.csv)

The canonical deletion alone released **200,194,824 bytes** of last-link NTFS allocation. Its immediate volume-free reading rose by 199,692,288 bytes. Across all measured deletion groups, the attributable allocation released was **1.19 GiB**. The free-space measurements bracketing those groups rose by 1,275,146,240 bytes. Across the entire session, C: free space went from **53,121,576,960 to 54,483,259,392 bytes**, a net increase of **1,361,682,432 bytes**. The whole-session figure also includes builds, review output, disposable profiles and system activity. Separate profile cleanup is itemized in the accounting record. Shared hard links contributed zero allocation until their last link was removed. The filesystem walks checked reparse points before descent. [Measured free space and allocation by group](../../logs/pre_editor/showcase-maintenance/accounting.json)

## Editor responsiveness

The standard Release x64 Editor opened Work Lamp, searched for and selected PBR Material Gallery, opened that scene, scrolled the Content Browser, and exited cleanly. Each measured session began with a fresh private Editor cache, the same 1920 × 1080 layout and 4× MSAA. The middle column isolates the Editor changes with the original scene count. [Release build](../../logs/pre_editor/showcase-maintenance/selection-build.log) · [Final Editor trace](../../logs/pre_editor/showcase-maintenance/owner-review/opening.csv)

| Observation | Before, 345 scenes | Editor changes, 345 scenes | Final, 67 scenes |
| --- | ---: | ---: | ---: |
| Cold resource index | 3.75 s | 3.58 s | 3.29 s |
| Warm resource index | 2.11 s | 1.98 s | 1.79 s |
| Hover to visible card feedback, median | 16.48 ms | 16.36 ms | 16.21 ms |
| Wheel to visible card movement, median | 31.05 ms | 16.75 ms | 16.29 ms |
| Button release to visible selection border | 14.44 ms | 15.93 ms | 17.11 ms |
| Double-click to observed gallery presentation | 1.024 s | 1.091 s | 1.051 s |

Hover and wheel each had six samples. Selection and scene open had one observation per session. Input feedback was measured from a Windows pointer event to a changed region of composited desktop pixels. The baseline and final wheel captures show the project-root card grid. A second 67-scene run gave a 32.12 ms wheel median, so the faster final sample does not establish a consistent scrolling improvement. Hover stayed near one 60 Hz frame. Selection and scene opening showed no measured speedup. Physical mouse polling and monitor scanout were outside this measurement. [Baseline results](../../logs/pre_editor/showcase-maintenance/before-final/result.json) · [Second 67-scene run](../../logs/pre_editor/showcase-maintenance/final-catalog/result.json) · [Final measurements](../../logs/pre_editor/showcase-maintenance/owner-review/result.json)

The inventory worker now reads assembly metadata, skips generated caches and research folders, and skips raw inputs of imported models whose display name differs from their package directory. Of the 2,604 original model descriptors, 2,599 had that naming pattern. Folder navigation reuses the indexed parent/child list. Selection now draws its border from the click handled in the current frame. The existing generation-based query cache, visible-card clipping, thumbnail invalidation and deferral of cold scene-card GPU work during navigation were inspected. Mouse input still uses the ordinary SDL/ImGui route. [Browser implementation](../../GEngineEditor/src/ProjectAssetBrowser.cpp) · [Folder navigation](../../GEngineEditor/src/AssetImport.inl) · [Physics assembly and scene in the migrated browser](../../logs/pre_editor/showcase-maintenance/canonical-scenes/assembly-and-scene.png)
