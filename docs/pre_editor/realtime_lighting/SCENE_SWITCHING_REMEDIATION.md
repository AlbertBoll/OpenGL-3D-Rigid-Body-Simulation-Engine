# Bistro scene switching

The [post-cleanup check](../../../STAGE_3B_COMPREHENSIVE_DISK_CLEANUP_REPORT.md#single-post-cleanup-switching-check) repeated Day → Night → Day → Night once in the ordinary Release Editor. Both [return comparisons](../../../logs/pre_editor/unified-showcase/stage3b/delivery/compared.json) matched exactly in the viewport crops. The [final Night view](../../../logs/pre_editor/unified-showcase/stage3b/delivery/night2.png) shows the illuminated café and all five Showcase cards.

Stage 3B began at `001c7a0380805bbc09252a4e901cfaed816f366c` on `pre-editor/refactor`. The ordinary Release x64 Editor opened `C:\dev\GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject` through Recent Projects. Its [verified profile](../../../logs/pre_editor/unified-showcase/stage3b/entry/checked.json) chooses Day by default. The second recent project with the same display name is a different installation.

## Why Day could remain visible

- [Selecting Night](../../../logs/pre_editor/unified-showcase/stage3b/repro/selectNight.png) inspected a scene asset while Day remained live. Under slow rendering a [physical double-click](../../../logs/pre_editor/unified-showcase/stage3b/gate/doubleResult.png) also produced selection alone. ImGui spreads queued button edges over rendered frames and uses a 300 ms render-time interval. No scene open reached the host in that case. Scene cards now also recognize SDL's double-click on the same selected card when the second press reaches ImGui. Single selection identifies the active scene and offers **Open scene**. The context menu and Recent Projects use the same checked transaction.
- The old [opening preview](../../../logs/pre_editor/unified-showcase/stage3b/repro/temporaryEditDiscard.png) could show the outgoing resolve under the incoming label while retaining a dirty document for rollback. It now shows a neutral background until [incoming pixels exist](../../../logs/pre_editor/unified-showcase/stage3b/gate/directPreview.png).
- Cancelling after clean retirement [automatically reopened Day](../../../logs/pre_editor/unified-showcase/stage3b/repro/unloaded.log) and [lost the outcome](../../../logs/pre_editor/unified-showcase/stage3b/repro/afterCancel.png). Recovery now identifies the cancelled or failed request [during restoration](../../../logs/pre_editor/unified-showcase/stage3b/gate/recovery.png) and [after publication](../../../logs/pre_editor/unified-showcase/stage3b/gate/restored.png). A [forced read failure](../../../logs/pre_editor/unified-showcase/stage3b/gate/unavailable.png) kept Day. The test released its read-only exclusive handle and verified Night's hash. The [unsaved prompt](../../../logs/pre_editor/unified-showcase/stage3b/gate/unsaved.png) retained the test edit on [Cancel](../../../logs/pre_editor/unified-showcase/stage3b/gate/cancelDirty.png). Only a temporary sky visibility edit was discarded in the separate rollback test.

No trace identifies which case the Owner encountered. No successful Night publication in these checks resolved Day's field or retained a Day frame.

## Admission under pressure

An additional idle browser exposed a separate issue. [Night opened](../../../logs/pre_editor/unified-showcase/stage3b/gate/directNight.png) with only 276,455,424 bytes above reserve. Compact visibility fit, but even the 64-column hybrid required 298,194,080 bytes with both 64 MiB allowances. That trial did not qualify. The [upload layout](../../../GEngine/src/Renderer/IncidentLists.inl) now shares identical VDC3 lists and complete record prefixes after file verification. It stores a terminal site offset per patch. The [round-trip check](../../../logs/pre_editor/unified-showcase/stage3b/roundtrip.cpp) compared all 27,514,010 site lists, indirect values, moments and 8,036,061 columns. The first attempt used a global terminal and failed at a patch boundary. The corrected representation reduced residency from 2,073,651,532 to 1,848,865,128 bytes without changing the bake, the 1,024 MiB reserve or admission checks.

## Release observations

Project `c1a04ce5d1a40001` uses `project://Assets/Scenes/Showcase/` for the two documents and `project://Assets/Directional Lightmaps/` for their verified fields.

| Document | ID | Entities | Field | Applicable path |
| --- | --- | ---: | --- | --- |
| Bistro Day.gescene | `c0495a0b1b16fccd` | 1,304 | terrace-index.gehf | Masked replay, 17 ordinary UV groups |
| Bistro Night.gescene | `b157d18e00002026` | 1,319 | Bistro Night.gehf | Compact visibility, VDC3 and hybrid reflections |

The [first corrected Release](../../../logs/pre_editor/unified-showcase/stage3b/switch/start.json) used the solution's x64 Release target with a separate output name because Windows held the earlier executable open. The only diagnostic option recorded loading marks. No lighting timing was collected before this gate passed.

| Opening in PID 20116 | Command | Display MAE against the accepted view, 0–255 |
| --- | --- | ---: |
| [Fresh Night](../../../logs/pre_editor/unified-showcase/stage3b/switch/directNight.png) | Recent Projects, Open scene | 0.2322 |
| [Day](../../../logs/pre_editor/unified-showcase/stage3b/switch/day1.png) | Double-click | 0.2417 |
| [Night](../../../logs/pre_editor/unified-showcase/stage3b/switch/night1.png) | Select, Open scene | 0.2319 |
| [Day](../../../logs/pre_editor/unified-showcase/stage3b/switch/day2.png) | Context menu | 0.2417 |
| [Night](../../../logs/pre_editor/unified-showcase/stage3b/switch/night2.png) | Double-click | 0.2319 |

The [host log](../../../logs/pre_editor/unified-showcase/stage3b/switch/gate.log) confirms each document, verified field, 1,920 × 1,080, 4× MSAA and 16× AF. Each Night used 1,591 draws, 2,832,120 triangles, 96-column VDC3 and 32 probes with five levels. All four [outgoing waits and retirements](../../../logs/pre_editor/unified-showcase/stage3b/switch/gate.csv) reached zero live scene bytes before replacement. Both departing Night generations released 2,148 handles each. No allocation refusal, fallback or unexpected warning occurred. Board free memory stayed at or above 1,163 MiB.

The [pixel check](../../../logs/pre_editor/unified-showcase/stage3b/switch/compared.json) compares 35,612 unobstructed client pixels with the corresponding bilinearly scaled Stage 3A images. It covers the street, scooter, shopfront, windows, lights and surrounding surfaces. Day to Night changed by 84.14 codes on average. Both return pairs matched exactly in the larger central crop. This checks actual displayed content independently of the title and thumbnail.

The subsequent [upload revision](../../../logs/pre_editor/unified-showcase/stage3b/lossless.cpp) allows several 4–11 byte literal spans within the preceding KiB. It avoids nested lookups and reduces the same verified field to 1,502,263,840 bytes. This changes only the private GPU representation. The original pass, failed candidates and earlier [prefix check](../../../logs/pre_editor/unified-showcase/stage3b/switch/roundtrip.log) remain separate observations.

## First review executable

On 20 December 2026, the [preserved Review executable](../../../logs/pre_editor/unified-showcase/stage3b/review/start.json) ran without arguments, measurement code or environment switches. PID 24788 opened the [existing project](../../../logs/pre_editor/unified-showcase/stage3b/review/recent.png) in the normal browser and [chose Night directly](../../../logs/pre_editor/unified-showcase/stage3b/review/directPick.png). After that first open, [Sponza](../../../logs/pre_editor/unified-showcase/stage3b/review/sponza.png), [Sun Temple](../../../logs/pre_editor/unified-showcase/stage3b/review/temple.png) and [Warehouse](../../../logs/pre_editor/unified-showcase/stage3b/review/warehouse.png) opened through the Content Browser. The same process then completed the entire sequence by double-clicking its scene cards.

| Requested scene | Local open → presentation | Verified field bytes | Managed bytes at presentation | Mean display error |
| --- | --- | ---: | ---: | ---: |
| [Fresh Night](../../../logs/pre_editor/unified-showcase/stage3b/review/directNight.png) | 07:17:20 → 07:18:18 | 1,502,263,840 | 5,805,217,838 | 0.232 |
| [Day](../../../logs/pre_editor/unified-showcase/stage3b/review/day1.png) | 07:29:01 → 07:29:47 | 419,045,136 | 5,283,030,946 | 0.245 |
| [Night](../../../logs/pre_editor/unified-showcase/stage3b/review/night1.png) | 07:30:26 → 07:31:20 | 1,502,263,840 | 5,805,217,838 | 0.236 |
| [Day](../../../logs/pre_editor/unified-showcase/stage3b/review/day2.png) | 07:33:13 → 07:33:54 | 419,045,136 | 5,284,212,154 | 0.245 |
| [Night](../../../logs/pre_editor/unified-showcase/stage3b/review/night2.png) | 07:34:27 → 07:35:29 | 1,502,263,840 | 5,805,217,838 | 0.236 |

The [cumulative host log](../../../logs/pre_editor/unified-showcase/stage3b/review/night2.log) confirms the above IDs, URIs, lighting companions and active paths for every open. Both departing Night generations retired 181,671,072 bytes and 2,148 handles. Each of the three transitions between the Bistro scenes reached a zero managed-byte reading before the next field was admitted. Each Day bound 322 static draws and 17 masked groups. Each Night bound 1,591 static draws, VDC3 at width 96, compact visibility with 4× coverage and the 32-probe hybrid. No allocation refusal, shader fallback, cancelled request or unexpected restoration appeared in these eight opens.

| Day before opening | Night after the switch |
| --- | --- |
| [![Bistro Day in the complete Editor](../../../logs/pre_editor/unified-showcase/stage3b/review/day2.jpg)](../../../logs/pre_editor/unified-showcase/stage3b/review/day2.png) | [![Bistro Night in the same Editor](../../../logs/pre_editor/unified-showcase/stage3b/review/night2.jpg)](../../../logs/pre_editor/unified-showcase/stage3b/review/night2.png) |

[Display comparisons](../../../logs/pre_editor/unified-showcase/stage3b/review/compared.json) use the same small-window sample for direct Night. The maximized sequence uses 183,287 samples per view, omitting six camera guide boxes and retaining results with the guides separately. Day and Night differ by 79.13 codes on average across a 1,440 × 625 crop. Each return matches its scene’s first maximized capture exactly within that crop. The [uncut video](<../../../ShowcaseVideos/Final 60 Hz/Bistro_Night_Stage_3B.mp4>) shows the initial blank loading surface, incremental read-only preview, the lit café and five seconds of camera input. The [full report](STAGE_3B_REPORT.md) separates actual frame timing from capture rate.

## Ordinary Release delivery

The 20 December 2026 [solution rebuild](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/rebuild.log) produced [GEngineEditor.exe](../../../bin/Development/Release/GEngineEditor/GEngineEditor.exe). [Open-GEngine-Showcase.cmd](../../../Open-GEngine-Showcase.cmd) launched it with the same Showcase descriptor, without measurement options. All four presentations used [PID 7540](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/start.json). The first scene came from the project profile. The other three came from double-clicking the ordinary Content Browser cards. Local times below are Pacific.

| Captured viewport | Presented | Document ID | Verified High Fidelity field | Display MAE |
| --- | --- | --- | --- | ---: |
| [Day](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/day1.png) | 09:02:37 | `c0495a0b1b16fccd` | terrace-index.gehf | 0.245 |
| [Night](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/night1.png) | 09:04:23 | `b157d18e00002026` | Bistro Night.gehf | 0.236 |
| [Day return](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/day2.png) | 09:05:53 | `c0495a0b1b16fccd` | terrace-index.gehf | 0.245 |
| [Night return](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/night2.png) | 09:07:27 | `b157d18e00002026` | Bistro Night.gehf | 0.236 |

The [cumulative log](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/night2.log) confirms the document and field URIs, 1,920 × 1,080, 4× MSAA, 16× AF and the existing 30 FPS limit. Day used 17 masked replay groups. Both Night loads used 1,591 draws, 2,832,120 triangles, 96-column VDC3 and hybrid reflections with 32 local probes, edge 80 and five levels. The 181,671,072-byte compact allocation had 873,517,056 and 883,134,464 bytes available above the 1,024 MiB reserve respectively, exceeding the 315,888,800 bytes required including both margins. The outgoing Night released all 2,148 handles. Every switch reached zero managed bytes before the next field was admitted. There were no allocation refusals, unexpected restores, warnings or shader fallbacks.

The [display check](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/compared.json) used the same 183,287 native-reference samples and 1,440 × 625 client crop as the earlier review. The Day and Night crops differed by 79.13 color levels on average. Each return matched its first crop exactly. Relative to the earlier review, Day matched exactly and Night differed by at most one level. The final [live Night viewport](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/night2.png) shows the illuminated shopfronts, warm pavement, scooter and colored lights.

| Rebuilt Editor on Day | Same process on Night |
| --- | --- |
| [![Day return](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/day2.jpg)](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/day2.png) | [![Night return](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/night2.jpg)](../../../logs/pre_editor/unified-showcase/stage3b/ordinary/night2.png) |
