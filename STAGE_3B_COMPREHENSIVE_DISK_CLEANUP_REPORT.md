# Stage 3B comprehensive disk cleanup and ordinary Editor handoff

20 December 2026 · Local review on `pre-editor/refactor`

**Drive C: gained 40.565 GiB net and had 63.365 GiB available with the ordinary Editor running Bistro Night.** The 35 removed projects were duplicate test sessions. The largest saving came from rebuildable caches in isolated profiles.

## Measured free space

| Reading | Free bytes | GiB |
| --- | ---: | ---: |
| First volume check | 24,481,312,768 | 22.800 |
| Start of inventory | 24,480,681,984 | 22.799 |
| Lowest recorded sample | 24,447,823,872 | 22.769 |
| Cleanup complete, Editor closed | 68,069,113,856 | 63.394 |
| Final handoff, Editor open | 68,037,722,112 | 63.365 |

The net change of **43,556,409,344 bytes** uses the first and last C: readings. Windows reported a capacity of 1,005,212,135,424 bytes. The [space samples](logs/pre_editor/unified-showcase/stage3b/cleanup/space.jsonl) and per-operation free-space checks stayed above the 20 GiB floor, including temporary space for compression. GiB uses 2³⁰ bytes.

The [opening](logs/pre_editor/unified-showcase/stage3b/cleanup/before.json) and [closing](logs/pre_editor/unified-showcase/stage3b/cleanup/after.json) scans covered all 11 directory roots, with zero enumeration errors and the same 104 reparse entries skipped. Allocation was charged once per NTFS file ID, including compressed storage. Names fell from 931,188 to 923,337. Repeated IDs rose from 264,824 to 267,628. First-path attribution can shift bytes between roots. The scans excluded the local audit folder. The volume delta includes audit, build and desktop activity.

## What freed space

| Scope | Verified operation | Gross GiB |
| --- | --- | ---: |
| [Private profiles](logs/pre_editor/unified-showcase/stage3b/cleanup/retired.json) | Removed 2,028 derived textures, 1,372 derived meshes and 14 IBL caches | 18.811 |
| [Closed render trials](logs/pre_editor/unified-showcase/stage3b/cleanup/closed-done.jsonl) | Replaced 1,015 identical raw capture allocations with links to 251 retained files | 8.709 |
| [Trial assets and libraries](logs/pre_editor/unified-showcase/stage3b/cleanup/trial-done.jsonl) | Shared 1,789 redundant images, models and stock DLLs in 637 exact groups | 3.189 |
| [Readbacks](logs/pre_editor/unified-showcase/stage3b/cleanup/plain-done.jsonl) and [offline logs and builds](logs/pre_editor/unified-showcase/stage3b/cleanup/denser-done.jsonl) | Applied Windows LZX to 2,169 files in this worktree | 7.433 |
| [Other worktrees](logs/pre_editor/unified-showcase/stage3b/cleanup/packed-done.jsonl) | Recompressed 787 ignored historical Physics traces and Rendering trial binaries | 1.777 |
| [Shader and IDE caches](logs/pre_editor/unified-showcase/stage3b/cleanup/discard.json) | Removed 3,666 private driver program entries and one Visual Studio AutoPCH file | 0.668 |
| [Duplicate projects](logs/pre_editor/unified-showcase/stage3b/cleanup/projects-final.json) | Removed 775 files in 35 projects, including 35 redundant scene copies | 0.067 |
| [Gross allocation recovered](logs/pre_editor/unified-showcase/stage3b/cleanup/breakdown.json) | 43,653,431,296 bytes | 40.655 |

Sharing required equal SHA-256 content, separate single-link files and an atomic replacement check. The retained files and all aliases were checked again. Treat linked trial outputs as read-only and use a fresh destination for new trials. Compression preserved file IDs, write times, link counts and hashes. No pre-existing shared immutable file was modified in place. The desktop cache and active Release intermediates were retained. No external SSD, new workspace backup, lighting bake or destructive Git operation was used.

## Complete project removals

All paths below are relative to `GEngine-pre-editor/runtime/tmp/`. An arrow joins the shared parent to each listed directory. These were isolated UI, performance and direct-lighting test copies. Each had the same relative file set and SHA-256 values as its named surviving donor, with no independent source, required input, recovery dependency or outstanding Owner work found. The 16 donors were verified again after removal.

| Removed project directories | Matching retained directory |
| --- | --- |
| `phase33/system-performance-audit/stack/Project` | `phase33/Matched Box Stack 03` |
| `phase34/direct-pbr-01/sessions/image-zero/Project` | `phase34/direct-pbr-01/fixtures/zero` |
| `phase34/direct-pbr-01/sessions/` → `image-three/Project`, `hd-5-three/Project`, `hd-4-three/Project`, `hd-1-three/Project`, `after-three/Project` | `phase34/direct-pbr-01/sessions/final-three/Project` |
| `phase34/direct-pbr-01/sessions/image-spot-only/Project` | `phase34/direct-pbr-01/fixtures/spot-only` |
| `phase34/direct-pbr-01/sessions/image-point-only/Project` | `phase34/direct-pbr-01/fixtures/point-only` |
| `phase34/direct-pbr-01/sessions/image-instanced/Project` | `phase34/direct-pbr-01/fixtures/instanced` |
| `phase34/direct-pbr-01/sessions/` → `image-distributed/Project`, `hd-6-distributed/Project`, `hd-3-distributed/Project`, `hd-2-distributed/Project` | `phase34/direct-pbr-01/fixtures/distributed` |
| `phase34/direct-pbr-01/sessions/image-directional-only/Project` | `phase34/direct-pbr-01/fixtures/directional-only` |
| `phase34/direct-pbr-01/sessions/image-dense/Project` | `phase34/direct-pbr-01/sessions/final-overlap/Project` |
| `phase33/` → `performance-optimization/runs/after-lights/Project`, `33b/captures/33b-lights/Project` | `phase33/performance-optimization/runs/handoff-lights/Project` |
| `phase33/33b/captures/author-capacity/Project` | `phase33/33b/captures/owner-capacity/Project` |
| `phase33/` → `Menu Widget Review`, `Gizmo Input Review`, `Gizmo Input Before`, `Gizmo Activation Review`, `Axis Buttons Review` | `phase33/Box Motion Review` |
| `phase33/` → `system-performance-audit/mixed-import/Project`, `system-performance-audit/folder-prepared/Project`, `system-performance-audit/empty-sync-02/Project`, `system-performance-audit/empty-sync/Project`, `performance-optimization/runs/shipped-external-matched/Project`, `performance-optimization/runs/shipped-external/Project`, `performance-optimization/runs/after-empty/Project` | `phase33/performance-optimization/runs/handoff-empty/Project` |
| `phase33/system-performance-audit/shadows/Project` | `phase33/Shadow Admission` |
| `phase33/system-performance-audit/` → `motion-live/Project`, `motion-close/Project` | `phase33/Scene Authoring Mixed Review` |
| `phase33/native-probe-04/Performance Workshop` | `phase33/native-probe-03/Performance Workshop` |

The [full 277-directory list](logs/pre_editor/unified-showcase/stage3b/cleanup/removed-directories.txt) includes the project roots and all removed subdirectories. The [descriptor register](logs/pre_editor/unified-showcase/stage3b/cleanup/project-dispositions.csv) covers all 796 original descriptors and the reasons for retention. After confirmed removal, [34 obsolete recent entries](logs/pre_editor/unified-showcase/stage3b/cleanup/recents-done.jsonl) were pruned from 32 private profiles. All 12 desktop recent projects were valid. No project shortcut under the audited roots pointed to a removed project.

## What remains

| Root under C:/dev | Entry GiB | Exit GiB | Reason for retention |
| --- | ---: | ---: | --- |
| `GEngine-pre-editor` | 264.125 | 225.250 | Active Editor branch, unpublished Stage 3B and evidence |
| `GEngine-physics` | 12.951 | 11.910 | Active physics development and test history |
| `GEngine-rendering` | 12.280 | 11.544 | Active rendering development and diagnostics |
| `GEngine` | 1.796 | 1.796 | Main worktree and shared Git data |
| `cleanup-reports` | 0.000 | 0.000 | Prior cleanup records under 1 MiB |
| `GEngine-LocalProjects` | 10.710 | 10.710 | Canonical Showcase, source projects and separate reviews |
| `GEngine-References` | 0.289 | 0.289 | Technical references |
| `GEngine-shutdown-preservation` | 4.478 | 4.478 | Shutdown recovery payloads |
| `GEngineAssetLibrary` | 6.770 | 6.770 | Original packages, dependencies and installed examples |
| `GEngineProject` | 0.005 | 0.005 | Independent MySandbox project |
| `worktree-salvage` | 3.719 | 3.719 | Unique worktree salvage and manifests |

The largest Editor roots were logs (147.639 GiB), runtime (58.596 GiB) and bin (15.455 GiB). Nested amounts include `runtime/tmp` (41.726), static lighting and visibility logs (17.221), real-time lighting (16.829), original Night evidence (12.509) and `bin/Release` (9.924). Historical Debug and Release trees include tracked prerequisites, untracked installations, validation inputs and the Assimp donor verified by the build. Remaining archives include rescued frames and campaign closures.

- The canonical [Showcase](../GEngine-LocalProjects/GEngineShowcase/GEngine%20Showcase.geproject) retains its local profile and all 79 scenes. The older `runtime/LocalRelease/GEngine Showcase` (5.258 GiB attributed to LocalRelease) contains four files required by the [six-pass checkpoint](pre-editor-checkpoints/bistro-night-integrated-checkpoint.json). The Night descriptor, scene, GELM and GEHF all match. Both display-name entries remain valid.
- Kept the Daylight, Stage 4B through 4D, shader, lighting, visibility, Phase 43 and other historical controls. Named references include the Stage 4B preparation input, gizmo Workshop and two separately recorded smoke-test sources. Distinct assets, manifest dependencies or insufficient evidence of independence ruled out removal of other candidates.
- Kept RenderingShowcase and its source packages, both Temple projects, Pokémon projects, library examples, reference material and unrelated Owner work. The [comparison](logs/pre_editor/unified-showcase/stage3b/cleanup/comparison.json) found no unexpected project or lighting identity changes. All 761 surviving descriptors were rehashed.

## Protected work and build identity

The [entry](logs/pre_editor/unified-showcase/stage3b/cleanup/initial-protected.json) and [exit](logs/pre_editor/unified-showcase/stage3b/cleanup/final-protected.json) checks matched on 12,310 protected files by file ID, size and SHA-256. All four worktrees retained their branches, HEADs, index entries, staged state, changed-path inventories and untracked names through the cleanup and build. The delivery notes were updated after that comparison. The annotated tag `pre-editor-stage-3a-integrated-checkpoint` still peels to `001c7a0380805bbc09252a4e901cfaed816f366c`. No source changes, staging or publication were performed.

- All 20 canonical lighting and visibility inputs match. Across the inventory, 233 GELM, 32 GEHF and 82 GERV files retained their paths, IDs and sizes. The protected set includes the 25 matched Cycles EXRs. The [donor audit](logs/pre_editor/unified-showcase/stage3b/cleanup/evidence.json) verified all 588 texture payload hashes and 936 earlier recovery mappings to 562 distinct donor files. Recovery archives, manifests and package sources remain in place.
- All 13 inventoried MP4s remained. [Bistro_Night_Stage_3B.mp4](<ShowcaseVideos/Final 60 Hz/Bistro_Night_Stage_3B.mp4>) still hashes to `54518ed187fa79357b84fb0d0290d1ebf37cf35cc4e6144874c9478c0bba18e0`. The older `Bistro_Night_High_Fidelity.mp4` export path was already absent at entry. The [archived recording](logs/pre_editor/bistro-night/recording/final/verified-recording.mp4) has the [original hash](logs/pre_editor/unified-showcase/stage3b/cleanup/movies.json). The same 19 differences against the older research inventory were present before and after. There were zero current release mismatches.
- The [solution build](logs/pre_editor/unified-showcase/stage3b/cleanup/build.log) ran `GEngine.sln /t:GEngineEditor /p:Configuration=Release /p:Platform=x64` with zero warnings and zero errors. The incremental build retained the existing ordinary binary. The [before](logs/pre_editor/unified-showcase/stage3b/cleanup/prebuild.json) and [after](logs/pre_editor/unified-showcase/stage3b/cleanup/postbuild.json) records include 13 production hashes, 14 build files, 1,336 compiler and linker inputs and 74 runtime shaders. The [release record](docs/pre_editor/realtime_lighting/STAGE_3B_RELEASE_02.json) remains current.

| Release x64 executable | SHA-256 |
| --- | --- |
| [GEngineEditor.exe](bin/Development/Release/GEngineEditor/GEngineEditor.exe) | `6451331a46031c23c54b9962999fea0888ebedc73d802647ce9bf9b52967f5fe` |
| [GEngineEditor-Review.exe](bin/Development/Release/GEngineEditor/GEngineEditor-Review.exe) | `dce11acb4904d008dd3ef3a5cfe9b8d901a49e54634279ab3fdd88cf88c43d00` |

The [VS 2022](logs/pre_editor/unified-showcase/stage3b/cleanup/v17-evaluated.json) and [VS 18](logs/pre_editor/unified-showcase/stage3b/cleanup/v18-evaluated.json) startup and evaluated debugger settings select the same ordinary executable for F5 and Ctrl+F5 in Release x64. These were configuration checks. [Open-GEngine-Showcase.cmd](Open-GEngine-Showcase.cmd) provided the one [live launch](logs/pre_editor/unified-showcase/stage3b/delivery/start.json) with the canonical project and no measurement flags.

## Single post-cleanup switching check

The ordinary Editor opened project `c1a04ce5d1a40001` in Day. Three Content Browser double-clicks completed the requested sequence in PID 1092. Each [active document and presentation](logs/pre_editor/unified-showcase/stage3b/delivery/night2.log) matched either `project://Assets/Scenes/Showcase/Bistro Day.gescene` or `project://Assets/Scenes/Showcase/Bistro Night.gescene`. The field URIs share the prefix `project://Assets/Directional Lightmaps/`.

| Viewport | Local time | Document ID | High Fidelity field | Verified GPU bytes | Mean RGB error vs Stage 3A |
| --- | --- | --- | --- | ---: | ---: |
| [Day 1](logs/pre_editor/unified-showcase/stage3b/delivery/day1.png) | 09:48:12 | `c0495a0b1b16fccd` | `terrace-index.gehf` | 419,045,136 | 0.24547 |
| [Night 1](logs/pre_editor/unified-showcase/stage3b/delivery/night1.png) | 09:49:55 | `b157d18e00002026` | `Bistro Night.gehf` | 1,502,263,840 | 0.23580 |
| [Day 2](logs/pre_editor/unified-showcase/stage3b/delivery/day2.png) | 09:51:24 | `c0495a0b1b16fccd` | `terrace-index.gehf` | 419,045,136 | 0.24547 |
| [Night 2](logs/pre_editor/unified-showcase/stage3b/delivery/night2.png) | 09:52:59 | `b157d18e00002026` | `Bistro Night.gehf` | 1,502,263,840 | 0.23580 |

The [image comparison](logs/pre_editor/unified-showcase/stage3b/delivery/compared.json) sampled 183,287 displayed pixels per view outside overlays, in 8-bit RGB levels. Both 1,440 × 625 return crops were pixel-identical to their first views. Switching from Day to Night changed the mean absolute channel value by 79.13278 levels. Sunlit paving and the daytime sky gave way to illuminated storefronts, colored bulbs and a dark side street. No stale daylight frame remained.

- Both Day views used masked replay with 17 ordinary UV groups. Both Night views admitted 181,671,072 bytes of compact visibility, 1,591 draws, 2,832,120 triangles, 76,185,632 bytes of VDC3 lighting and 31,961,328 bytes for hybrid reflections with 32 local probes and five levels.
- All three switches reached zero managed bytes before incoming field admission. Returning to Day explicitly retired 181,671,072 bytes and 2,148 handles. The two Night admissions had 861,196,288 and 871,862,272 bytes available above the 1,024 MiB reserve. No allocation refusals, fallback, warnings, cancellations or restorations were recorded. The viewport used 1920 × 1080, 4× MSAA, 16× AF and High shadows. The saved 30 FPS cap and display preferences were preserved.
- [The final browser](logs/pre_editor/unified-showcase/stage3b/delivery/night2.png) shows the selectable Sponza, Sun Temple and Warehouse cards. The [project dependency check](logs/pre_editor/unified-showcase/stage3b/cleanup/available.json) resolved 503, 605 and 90 files respectively, including each scene and its model source sizes. Day and Night resolved 4,415 and 4,410. There were zero missing references. The additional scenes were checked for accessibility without extra openings. Earlier live views remain available for [Sponza](logs/pre_editor/unified-showcase/stage3b/review/sponza.png), [Sun Temple](logs/pre_editor/unified-showcase/stage3b/review/temple.png) and [Warehouse](logs/pre_editor/unified-showcase/stage3b/review/warehouse.png).

## Handoff and limits

The entry desktop inventory found no test Editor, project browser or competing development process to close. The former executable lock was absent. No forced exit, unsaved-work dismissal or manual edit to the desktop profile was needed.

At the [handoff sample](logs/pre_editor/unified-showcase/stage3b/cleanup/live.json) the only Editor was ordinary PID 1092, open in Bistro Night. Total RAM was 15.405 GiB. Available RAM went from 7.190 GiB at desktop inventory to 4.918 GiB. The Editor working set was 2.640 GiB with 12.428 GiB of private committed memory. NVIDIA reported 6,359 MiB used and 1,659 MiB free on the 8,192 MiB laptop GPU. These are point readings.

No performance qualification was repeated. The [Stage 3B performance report](docs/pre_editor/realtime_lighting/STAGE_3B_REPORT.md) retains its frame-time and lighting limitations. Owner acceptance remains pending. No Stage 3C work or Phase 43 approval occurred.
