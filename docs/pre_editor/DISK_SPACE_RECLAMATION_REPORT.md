# Build 8 disk space reclamation

**16 December 2026 UTC · Local storage and recovery · Owner review pending**

**C: ended at 53.562 GiB free, up 14.409 GiB from the first sample.** The cleanup itself returned 31.338 GiB from the low-space benchmark state. The larger figure includes the temporary work needed to measure the two builds. [Matched comparison and review package](PROGRESSIVE_SCENE_LOADING_OWNER_REVIEW.md)

| Volume observation | Free space |
| --- | ---: |
| First monitored sample before staging | 42,040,385,536 bytes (39.153 GiB) |
| Minimum sampled | 23,862,628,352 bytes (22.224 GiB) |
| Immediately before reclamation | 23,862,726,656 bytes (22.224 GiB) |
| After cleanup and recovery checks | 57,511,755,776 bytes (53.562 GiB) |

The remaining gap to 100 GiB free was **46.438 GiB**. I found no safe way to close it within the authorized worktrees. Large remaining sets include independent project copies, archived packages, timing seeds, research captures and many names for the same physical cache records. They remain available. The [ten-second monitor](../../logs/pre_editor/progressive-loading/matched/space.csv) stayed above the 20 GiB suspension threshold. The [start reading](../../logs/pre_editor/progressive-loading/matched/cleanup-start.json) follows every timed visit and cancellation. No cleanup overlapped measurement.

## Storage returned

The first table measures pre-existing work. Amounts use NTFS allocation, including compression and hard links. Each physical duplicate contributes its old allocation once. File counts under readbacks count replaced copies. The [file journal](../../logs/pre_editor/progressive-loading/matched/offline-retired.jsonl), [compression journal](../../logs/pre_editor/progressive-loading/matched/packed.jsonl) and [readback journal](../../logs/pre_editor/progressive-loading/matched/readbacks.jsonl) retain the per-file accounting.

| Pre-existing category | Files | GiB |
| --- | ---: | ---: |
| Duplicate texture and model media in two closed shader test fixtures | 1,492 | 6.204 |
| Superseded, already incomplete shader test extractions, including compiler libraries | 96 | 1.234 |
| Generated texture records from the closed shader guard profile | 144 | 3.571 |
| Duplicated derived textures in closed private Phase 42 visits | 119 | 0.771 |
| Duplicate private IBL records | 3 | 0.354 |
| Identical numeric half-float and RGBA readbacks | 230 | 1.561 |
| Transparent PRE_EDITOR compression of test outputs, traces and historical observations | 190 | 0.825 |
| Transparent compression of historical Physics observations | 556 | 0.054 |
| Transparent compression of historical Rendering observations | 821 | 0.170 |
| **Pre-existing allocation recovered** | | **14.745** |

No additional current compiler intermediates, build products or IDE state were deleted. Visual Studio was open. The active incremental tree is small, old benchmark directories include evidence, and some historical outputs are explicitly protected. The discarded test extractions are separate from the complete Owner installations.

| Temporary comparison category | Files | GiB returned |
| --- | ---: | ---: |
| Two fresh Release installations | 648 | 1.272 |
| Detached performance fixture and cameras | 5,017 | 3.248 |
| Fresh timing and cancellation cache products | 2,801 | 11.559 |
| Temporary links to original timing seeds | 3,006 | 0 data |
| Raw observer traces retained in four verified ZIPs | 24 | 0.603 |

The [first three amounts](../../logs/pre_editor/progressive-loading/matched/retired.json) are observed volume changes while retiring each group. Removing extra link names did not free the 24.000 GiB they referenced. The four trace ZIPs occupied 0.088 GiB before cleanup. Their net reduction relative to raw traces alone is 0.515 GiB. The [offline replay](../../logs/pre_editor/progressive-loading/matched/reduced-again.json) reproduced all eight scored windows and both cancellation observations from the retained records. Reported drive changes include the cost of the new evidence, audit ledgers, filesystem metadata and unrelated volume activity. They are measured independently of the tables.

## Four-worktree audit

The [first physical inventory](../../logs/pre_editor/progressive-loading/matched/allocation.json) ran after the scored sessions with their scratch data still present. The [second inventory](../../logs/pre_editor/progressive-loading/matched/settled.json) followed reclamation. Counts use NTFS file IDs across the worktrees and exclude Git metadata, reparse points and the audit's own inventory CSVs. The scanner attributes shared storage to the first path encountered. A directory total is not the amount that deleting its contents would free. Modified paths below count tracked differences versus HEAD. The [opening state](../../logs/pre_editor/progressive-loading/matched/git-before.json) and [closing state](../../logs/pre_editor/progressive-loading/matched/git-after.json) include untracked names, staged differences and a digest of local branches and tags.

| Worktree under C:/dev | Branch | HEAD | Tracked differences | Before GiB | After GiB |
| --- | --- | --- | ---: | ---: | ---: |
| GEngine | `feature/imgui_editor` | `2829cfa7fa9e` | 1 | 0.952 | 0.952 |
| GEngine-pre-editor | `pre-editor/refactor` | `222905b5e1d7` | 33 | 264.943 | 233.840 |
| GEngine-physics | `physics/refactor` | `89030282c1b2` | 10 | 19.547 | 19.493 |
| GEngine-rendering | `rendering/refactor` | `9995074e7af1` | 45 | 12.450 | 12.280 |

All four remained registered. No worktree was removed and no salvage was needed (0 bytes). Git object storage and references were left alone. A read-only Git object count flagged the existing linked-worktree `refs` directory as zero-size garbage. It was left in place. No reset, clean, pruning, staging, commit, publication or change to C:/dev/GEngine-References took place.

### Major retained consumers

- PRE_EDITOR runtime holds 110.635 GiB, including 96.971 GiB under temporary paths. The Stage 4C timing copies account for 5.980 GiB, the Phase 42 Stage 1 seed 5.650 GiB and the working-pose reference 4.565 GiB. Their recovery and timing roles preclude treating them as expendable cache. Lighting readbacks and private projects also support historical launchers.
- PRE_EDITOR logs hold 103.584 GiB. Campaign C and its closure account for 8.469 and 7.920 GiB. Phase 42 accounts for 7.913 GiB. Across that worktree, ZIP files alone use 50.701 GiB. The binary tree holds 15.497 GiB, including current development files and protected release outputs.
- Physics intermediates account for 17.785 GiB. The worktree contains 15.509 GiB of CSVs, including historical qualification evidence. Rendering logs use 11.241 GiB. The primary worktree occupies under 1 GiB excluding Git data.

## Recovery and development workflow

**The normal Editor and Visual Studio need no restoration step.** The [before](../../logs/pre_editor/progressive-loading/matched/verified-before.json) and [after](../../logs/pre_editor/progressive-loading/matched/verified-after.json) checks agree on every field except the timestamp and available space. They include the same 40 production sources, installed runtime, historical tools, two complete 5,015-member Showcase projects (3,471,517,709 bytes each) and 11 recovery identities. Retained packages include the approved Shader Infrastructure distribution and Owner executable, Thumbnail Isolation, Campaign B, Asset Processing Build 9 and both Progressive builds with source overlays. The previous review and the differing entry executable are in the [entry archive](../../logs/pre_editor/progressive-loading/matched/entry.zip). The Owner should use the [exact Build 8 archive](../../logs/pre_editor/progressive-loading/workspace/release.zip).

- The [benchmark plan](../../logs/pre_editor/progressive-loading/matched/disposable.json) names only new private files or extra links. The [final verification](../../logs/pre_editor/progressive-loading/matched/storage-checks.json) rehashed all 1,652 original seed entries across the two workloads. Every temporary deployment had a checked retained source or package. The private caches were generated for these runs.
- Both shader fixtures were test-only copies verified against all 5,015 starting hashes. Only large duplicate source media were removed from these copies. Their project descriptors, scenes, settings and authored files remain. Each retired media item had two complete, independent matches in LocalRelease and the Asset Processing copy. Each removed runtime file matched an exact member of its verified archive. The [retirement plan](../../logs/pre_editor/progressive-loading/matched/offline-plan.json) also records matching survivors of the retired Phase 42 cache copies. All 1,710 recoverable entries were re-read after removal. The remaining 144 records were generated GDT1 texture cache entries from a cleanly exited isolated host. Their header checksums and cache keys were verified. They regenerate from the retained sources on demand. No byte-identical regeneration of disposable caches is claimed.
- The [readback plan](../../logs/pre_editor/progressive-loading/matched/readback-groups.json) covers 90 sets with at least three byte-identical raw results in the same completed experiment. Each set keeps an independent single-link recovery file. Only redundant scratch outputs share storage. SHA-256, file streams, permissions, allocation and paths were checked. Linked copies share their keeper's last-write time. The manifest preserves each prior timestamp. Treat these closed captures as immutable and split the links before any in-place edit. No project or source asset gained a link.
- [NTFS compression](../../logs/pre_editor/progressive-loading/matched/compressed.json) preserved each path, byte stream, SHA-256, file ID and last-write time. Files remained directly readable. The [checks](../../logs/pre_editor/progressive-loading/matched/storage-checks.json) verified all 1,567 compressed files and every readback group after the changes. The four Git indexes and existing edits remain outside the cleanup set.

### Optional restoration for retired experiments

Run from `C:\dev\GEngine-pre-editor` only if revisiting these historical tests. The [restore helper](../../logs/pre_editor/progressive-loading/matched/retire.py) uses exclusive creation and refuses conflicting edits. It reads the retained files and ZIP members and checks their hashes. Restore all scratch copies before re-running the old shader fixture checks, or replace `all` with `shader-infrastructure`, `shader-reload`, `p42-stage3-frozen` or `p42-stage-3b-selection`. Allow about 8.6 GiB plus the disk reserve for the full set. The separate [readback helper](../../logs/pre_editor/progressive-loading/matched/readbacks.py) can split the links into verified independent files with their original modification times. The commands below include both read-only checks and optional restoration. I ran the checks and left the retired files offline.

```powershell
python -B logs/pre_editor/progressive-loading/matched/retire.py verify all
python -B logs/pre_editor/progressive-loading/matched/readbacks.py verify
# Optional when reconstructing historical fixtures or editing the archived readbacks
python -B logs/pre_editor/progressive-loading/matched/retire.py restore all
python -B logs/pre_editor/progressive-loading/matched/readbacks.py restore
```

**Stop at Owner manual review.** Build 8 remains unchanged. Phase 43 remains rejected and unpublished.
