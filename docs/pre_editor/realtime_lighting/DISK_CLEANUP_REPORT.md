# Storage recovery for real-time lighting research

19 December 2026 · C: only · Stage 0 complete

**54.348 GiB free, up 31.282 GiB.** The 50–70 GiB working-space target was reached. All measured free-space readings remained above 20 GiB. The 0.223 GiB difference between the net volume change and the allocation saved includes the local audit, filesystem overhead and other drive activity.

| C: | Capacity GiB | Used GiB | Free GiB | Free bytes |
| --- | ---: | ---: | ---: | ---: |
| [Opening](../../../logs/pre_editor/realtime-lighting/entry.json) | 936.177 | 913.111 | 23.066 | 24,766,939,136 |
| [Closing](../../../logs/pre_editor/realtime-lighting/exit.json) | 936.177 | 881.829 | 54.348 | 58,355,494,912 |
| Change | 0 | −31.282 | +31.282 | +33,588,555,776 |

The entry reading was **23.066 GiB free**. The mandatory floor is 20 GiB. The inventory counts NTFS allocation once per file ID and skips reparse points. Its first-path accounting can assign a shared file to a different directory on a later scan. Use free-space readings to determine actual capacity. GiB means 2³⁰ bytes.

## Allocation released

| Operation | Distinct files | Before GiB | Retained GiB | Saved GiB |
| --- | ---: | ---: | ---: | ---: |
| Rebuildable GDT textures | 2,308 | 11.980 | 0 | 11.980 |
| Duplicate meshes and environment thumbnails | 873 | 1.269 | 0 | 1.269 |
| AutoPCH | 1 | 0.318 | 0 | 0.318 |
| Stock media in old staging copies | 635 | 2.159 | 0 | 2.159 |
| Lossless readback archives | 2,013 | 18.330 | 6.643 | 11.687 |
| Transparent build and log compression | 2,233 | 7.528 | 3.436 | 4.092 |
| **Total** | **8,063** | **41.584** | **10.079** | **31.505** |

Raw readbacks were in logs/pre_editor/bistro-night (1,256 superseded trial buffers), runtime/tmp/sla/readback (345), runtime/tmp/stability/frames (184), runtime/tmp/closeout (160) and runtime/tmp/native-ref (68). Their uncompressed contents total 24.943 GiB. Archive allocation is included above. Original paths and digests are in the 56 volume manifests. The first complete independent XZ decode of night01 recovered the original editTrialE/back.fp16 hash.

## What was eligible

The opening [inventory](../../../logs/pre_editor/realtime-lighting/entry.json) covered every C:\dev worktree, adjacent GEngine projects, local Editor and development scratch areas. There were no enumeration errors under C:\dev. PRE_EDITOR alone accounted for 274.53 GiB, including 163.16 GiB of logs, 92.13 GiB under runtime and 15.44 GiB under bin. Hard links made many apparent duplicates cost no extra storage. Two inaccessible directories in the system temporary area were skipped. No files outside the PRE_EDITOR worktree were changed.

**No tree or project directory was removed.** Only individual files were retired. Directory names below are relative to C:\dev\GEngine-pre-editor.

- In the private Editor cache beneath [Bistro Night](../../../logs/pre_editor/bistro-night/) Home, ReviewHome, legacyB/Home, legacyS/Home, legacyT/Home and [GPU residency](../../../logs/pre_editor/gpu-residency/) ReviewHome, 2,308 generated texture streams passed GDT1, key, header and checksum checks. There were 4,657 names for them. All links to each stream had to be accounted for. An additional 866 mesh streams and seven IBL files matched independent desktop copies by SHA-256. Profiles, preferences, launcher files, scenes and original assets remain. Private caches can grow back on first use. Rewarm before comparing timings. [Exact cache list](../../../logs/pre_editor/realtime-lighting/private-caches.json) and [completed removals](../../../logs/pre_editor/realtime-lighting/cache-done.jsonl).
- The Visual Studio AutoPCH file at .vs/GEngine/v17/ipch/AutoPCH/392bbbe4b6027140/MAIN.ipch had the expected compiler header and project path. The IDE and build tools were closed. No ordinary Release object, library or installation member was retired.
- Retired 127 identical stock media files per historical build copy under runtime/bq33 and runtime/tmp/{stage4b-corrected-source, stage4c-source, stage4c-integrated-source, post41ux/response/control-source}. Each matched the engine asset, installed asset and exact member in the preserved [local recovery ZIP](../../../logs/pre_editor/progressive-loading/workspace/release.zip). Original library and code paths stay unchanged. [Media manifest](../../../logs/pre_editor/realtime-lighting/media.json).
- Superseded raw GPU readbacks are stored losslessly in [local tar.xz volumes](../../../logs/pre_editor/realtime-lighting/readbacks/). Each volume has an original member list, sizes, modification times, SHA-256, compressed archive identity and completed paths. Every archived member had to decode and match its original hash before retirement. The final Night gallery, accepted frames, registration, Cycles data, timing tables and reports remain directly available. No rerender or rebake is needed to recover archived bytes.
- Windows LZX compression reduced 2,233 single-link, ignored experiment binaries, intermediates and logs by 4,393,828,352 bytes. The [sample](../../../logs/pre_editor/realtime-lighting/sample-lzx.jsonl) and [remaining results](../../../logs/pre_editor/realtime-lighting/rest-lzx.jsonl) compare hashes, modification times, IDs and sizes. Only physical storage changed. No restore step applies to these files.

## Recovery

For historical test replay only, run these commands in the PRE_EDITOR root. The standard-library Python tools use exclusive creation and refuse conflicts. A restore recreates bytes and last-write times with new NTFS file IDs and inherited permissions. It does not reproduce historical load timings. Keep the local archives and their sidecars.

~~~powershell
python -B logs/pre_editor/realtime-lighting/media.py verify
python -B logs/pre_editor/realtime-lighting/readbacks.py verify night01
# Only if the old build copies or trial are needed
python -B logs/pre_editor/realtime-lighting/media.py restore
python -B logs/pre_editor/realtime-lighting/readbacks.py restore night01
~~~

Search the .plan files for the relative path to find its volume. Each volume is a regular tar archive compressed with XZ and can also be read independently. Restore only the required volumes. Allow for expanded bytes plus the 20 GiB reserve. The current Editor and gallery need neither a restore nor an external drive.

## Preservation

The [independent acceptance](../BISTRO_NIGHT_OWNER_VISUAL_ACCEPTANCE.md), [machine record](../active/BISTRO_NIGHT_OWNER_VISUAL_ACCEPTANCE_01.json) and frozen [published checkpoint](../../../pre-editor-checkpoints/bistro-night-integrated-checkpoint.json) retain their separate roles. The six-pass solver outputs, matching GELM/GEHF, scene and descriptor, NVIDIA image, 25 matched Cycles EXRs, Sponza, Day and Temple projects, asset libraries, dependencies, showcase footage and prior recovery archives were excluded. The entry inventory found the Night MP4 and its matching evidence path. The [original Owner review](../BISTRO_NIGHT_OWNER_REVIEW.md) already documented the absence of five earlier clips from the output folder.

The four worktrees remain registered. No worktree removal, new salvage (0 bytes), Git cleanup, full backup, external SSD operation, publication, build, application launch or bake was performed for cleanup.

| Worktree | Branch | Unchanged HEAD | Tracked differences before and after |
| --- | --- | --- | ---: |
| GEngine | feature/imgui_editor | 2829cfa7fa9e | 1 |
| GEngine-physics | physics/refactor | 89030282c1b2 | 10 |
| GEngine-rendering | rendering/refactor | 9995074e7af1 | 45 |
| GEngine-pre-editor | pre-editor/refactor | d4a473bc5f2f | 0 |

The [before](../../../logs/pre_editor/realtime-lighting/before.json) and [after](../../../logs/pre_editor/realtime-lighting/after.json) snapshots are byte-identical, SHA-256 `917e69406dc3e25d1990f06b1bda5b3859237a33cdb43bf98bc481d03a5d57b7`. They cover 7,166 file identities and all four HEADs, tracked status and index entries. The [original read-only review check](../bistro_night/review.py) passed 317 installed, four product, 3,027 shared, 1,776 evidence and 190 source entries. The local origin ref and peeled tag still match `d4a473bc5f2f5a5860588bf5fe36487434e02a81`.

All [16 control checks](../../../logs/pre_editor/realtime-lighting/scene-controls.json) matched the legacy project, scene, lighting and reflection records for Sponza, Day and Temple, including the two repeated Day inputs. Both Night video paths matched the recorded SHA-256. The planned changes intersected none of 8,657 checked candidate and recovery paths. The seven 0.46 GiB intermediate shader ZIPs share a large prefix but remain recovery sources for earlier tests. They stay intact, along with the rescued frames, approved packages and their independent recovery copies.

## Remaining large consumers

The closing scan excludes this cleanup directory, including the 6.643 GiB of retained archives already charged in the table. PRE_EDITOR outside it is 236.38 GiB. Logs occupy 136.59 GiB, runtime 80.87 GiB and bin 15.44 GiB. Major retained groups include static lighting and visibility (17.27 GiB), Night (15.81 GiB), Campaign C and its independent closure (8.08 and 7.92 GiB), Release integration including rescued imagery (7.96 GiB), collider history (6.40 GiB), and Stage 4C timing data (5.98 GiB). These include costly data, private launch targets, recovery inputs or timing seeds.

Other substantial allocations are Physics (12.95 GiB), Rendering (12.28 GiB), local projects (10.70 GiB), the asset library (6.77 GiB), shutdown preservation (4.48 GiB) and existing worktree salvage (3.72 GiB). All remain in place. Allow headroom for cache regeneration before disk-intensive work.

## After the research

The Stage 0 figures above precede all experiments. After Stage 1, C: had **50.84 GiB free**, about **27.77 GiB above entry**, including retained measurements, isolated probes and their private cache. The study removed 1,280 byte-identical copies of installed assets and DLLs that it had created and compressed only its invalid repeated readbacks. [Private copy recovery](experiments/README.md#local-storage) is independent of historical archive recovery. The [final snapshot](../../../logs/pre_editor/realtime-lighting/finish.json) has the same SHA-256 as the opening and closing protected snapshots. The ordinary installation, original bake, shared inputs, prior evidence, recorded clips and all 16 legacy control checks matched again.
