# Stage 3C · R1 progressive scene loading responsiveness

**28 December 2026 · P0 remediation candidate · Owner manual review required**

The worst interval between Editor event polls during the Sponza Night Gameplay drag fell from **2,020.48 ms to 51.74 ms** in the two completed, uncapped Release checks. Bistro Day opened by double-click with an **81.44 ms** maximum. The existing panels and progressive Viewport stayed in use. In a separate check with the saved **30 FPS** cap I measured **one 141.50 ms gap** before geometry appeared. First geometry also took **21.86 s** in that check. The approximate 100 ms target remains open in that configuration.

## What blocked the Editor

I reproduced the operation with a foreground mouse drag from the Gameplay scene card in the Showcase Content Browser to the Viewport. The [original trace](../../../logs/pre_editor/loading-r1/editorBefore/latency.json) puts delivery **1.12 ms** after SDL dequeued the button release. The shared request started at 1.61 ms. The first swap carrying feedback finished at 8.52 ms, the outgoing GPU boundary passed at 9.49 ms and the saved document had been read by 26.58 ms. The longest poll interval in the first second was 8.24 ms.

**The two-second freeze began 10.717 seconds after the drop.** The opening scheduler combined static-lighting admission and the first resource step in one Editor update. The old `deserialized` marker followed lighting admission. Reading that marker as the duration of scene-file parsing would have misidentified the cause.

| Work in that single update | Elapsed on the Editor thread |
| --- | ---: |
| Reflection visibility and radiance validation and GL install | 168.86 ms |
| Prepared directional lightmap admission | 40.78 ms |
| High Fidelity CPU preparation and authentication | 973.14 ms |
| Three checked High Fidelity uploads | 539.83 + 82.23 + 46.79 ms |
| Entire High Fidelity call, including the preceding two rows | 1,674.56 ms |
| Entire opening plan, including the above work | 1,890.09 ms |
| Next resource slice in the same tick | 127.79 ms |
| Whole scheduler step | 2,018.79 ms |

There were seven gaps over 100 ms on that drop. In addition to the freeze, one **248.45 ms** interval at 4.175 s lies outside the timed work. After previews began, a resource slice and preview combined for **107.32 ms**, the end of model binding took **140.21 ms** between polls and three environment and program preparation intervals reached **124.26, 134.05 and 179.02 ms**. The [program records](../../../logs/pre_editor/loading-r1/editorBefore/console.log) show warm binary hits with zero source compile time. The three-program group spent 204.42 ms in CPU source packing across its work, 57.62 ms in import and 28.80 ms in first use. These group timings overlap scheduler work. They cannot be summed to give a frame time.

The existing asset inventory, directional file preparation, model and image jobs already run off-thread. Loading still includes incremental ECS construction, scene image transfers, program preparation and a complete first-view trial. No long native dispatch, worker join, thumbnail update or outgoing fence wait was identified as the cause of the two-second gap. One baseline shader-import trace record interleaved with a budget row. The event intervals and the independent seven scheduler gap records agree. The final build keeps timing writes on the owner thread and uses the existing shader records.

## Targeted implementation

- [Shared opening schedule](../../../GEngineEditor/src/SceneOpening.inl) and [Editor host](../../../GEngineEditor/src/ProjectEditorHost.cpp) retain the [Stage 3B transaction](SCENE_SWITCHING_REMEDIATION.md). Drop, double-click and explicit scene opens share the checked request. Model placement stays separate. Existing dirty-document confirmation, overlap rejection, change watch, neutral state before safe incoming pixels, progressive display and input-disabled trial are retained. The scheduler yields after lighting instead of also starting model work in that tick.
- [Reflection visibility](../../../GEngine/src/Renderer/ReflectionVisibility.inl) prepares and authenticates immutable GERV and GERC inputs on the existing authoring queue. The graphics owner checks the paths, pins, companions, pressure and GL limits before installation. [Scene document resources](../../../GEngine/src/Project/SceneDocumentResources.cpp) reuse the existing lighting preparation worker for GEHF and poll completion. The staged document holds the prepared inputs, pending allocations and original revision and dependency epoch through final admission. A resumed plan avoids forecasting its own already charged stores a second time.
- [Surface upload](../../../GEngine/src/Renderer/HighFidelityLighting.inl) keeps one charged page of at most 1 MiB and the transient allowance. On the GL owner it copies to the destination, clears and refills the same page **from the destination**, fences, then polls with zero timeout. A pending fence returns control to the Editor. Every byte, including short tails, must compare equal before page reuse. The opening slice yields at the first pending fence, four completed pages or approximately 2 ms of work. Synchronous callers retain direct verification. No GL work was moved onto the file workers.
- The existing revision-keyed geometry digest cache is populated as each model binds. Final lightmap and reflection validation still resolves the actual draws. [Packed shader generation](../../../GEngine/src/Renderer/SubmissionGpuLayout.h) finds required literal prefixes before applying the matching declaration grammar. The [focused comparison](../../../logs/pre_editor/loading-r1/adapter01/console.log) produced 144 identical outputs covering 3,264,976 bytes and two identical rejections across installed vertex and fragment sources, repeated PBR work and targeted grammar cases. Mean CPU time over eight PBR passes changed from 41.17 to 4.23 ms. No shader asset or lighting formula changed in this remediation.
- [Retirement](../../../GEngineEditor/src/OpeningViewport.inl) drains workers and respects the transfer boundary on cancellation. Successful replacement retains the previous session until the trial has displayed and passed the change check. Once committed, retiring images use the existing handle, lease and last-use rules in approximately 3 ms slices. Aliases of the same handle retire together. The document retains the rest until normal destruction. A close requested after irreversible commit runs after retirement. Loading-time ImGui presses, text, wheel and pending scene double-clicks are dropped at handoff or recovery. Releases, pointer tracking and focus events are preserved.
- [Event polling](../../../GEngine/src/Managers/EventManager.cpp) and [opt-in clocks](../../../GEngine/src/Core/OpeningTrace.h) extend the existing loading CSV when `GENGINE_REVIEW_LOADING_TRACE` is set. The accompanying declarations are in [SceneDocument.h](../../../GEngine/include/GEngine/Project/SceneDocument.h), [ReflectionVisibility.h](../../../GEngine/src/Renderer/ReflectionVisibility.h) and [HighFidelityLighting.h](../../../GEngine/src/Renderer/HighFidelityLighting.h). No second loader, loading UI, external profiler or permanent monitoring service was added.

## Ordinary Release measurements

The [final build](../../../logs/pre_editor/loading-r1/buildLoad03/result.json) used Visual Studio 2022 Community MSBuild on `GEngine.sln /t:GEngineEditor /p:Configuration=Release /p:Platform=x64 /m:2 /nr:false`. The [build log](../../../logs/pre_editor/loading-r1/buildLoad03/msbuild.log) records zero warnings and zero errors. A competing process initially held the preflight guard. The build ran after it cleared.

**Release x64** `bin/Development/Release/GEngineEditor/GEngineEditor.exe`

**SHA-256** `4afc5cb07e89740962b9c2f12d73d0b4c3fae80f048bbe2a5a37e866e6dc8474`

The four sessions used the ordinary executable and local Showcase project, an RTX 3070 Laptop GPU with 8,192 MiB and driver 610.88, native 1920 × 1080, 4× MSAA, 16× AF, Full textures and High shadows. Existing foreground input helpers operated the actual window. The first three sessions used the repeatable G3 review layout with the cap off. The last used the saved layout, overlay and 30 FPS cap. Its local directory name `editorOwner` means saved settings only. No human acceptance is inferred.

| Session and action | Feedback ms | First visible geometry s | Max poll gap ms | Gaps >100 ms | Elapsed s |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Before](../../../logs/pre_editor/loading-r1/editorBefore/latency.json) · Gameplay drop | 8.52 | 12.781 | 2,020.48 | 7 | 33.878 |
| Before · new Sandbox | 39.75 | — | 171.41 | 1 | 0.356 |
| [Intermediate](../../../logs/pre_editor/loading-r1/editorLoad02/latency.json) · drop and Escape during upload | 9.25 | — | 205.88 | 2 | 8.062 to recovery |
| Intermediate · Gameplay drop | 8.12 | 9.379 | 141.98 | 1 | 28.655 |
| Intermediate · new Sandbox | 42.79 | — | 131.19 | 1 | 0.367 |
| [Final](../../../logs/pre_editor/loading-r1/editorLoad03/latency.json) · drop and Escape during upload | 9.93 | — | 50.64 | 0 | 7.953 to recovery |
| **Final · Gameplay drop** | **7.83** | **10.014** | **51.74** | **0** | **27.662** |
| Final · new Sandbox | 41.28 | — | 51.06 | 0 | 0.369 |
| **Final · Bistro Day double-click** | **8.26** | **22.521** | **81.44** | **0** | **45.222** |
| [Final · saved 30 FPS](../../../logs/pre_editor/loading-r1/editorOwner/latency.json) · Gameplay drop and Cancel | 34.41 | 21.862 | 141.50 | 1 | 49.381 to recovery |

[Independent reduction and image comparisons](../../../logs/pre_editor/loading-r1/verification.json) use the SDL performance counter at 10 MHz. Time starts at the dequeued drop release, the second left-button press for double-click, or the request for Ctrl+N. Feedback ends at the first returned frame swap. The explicit overlay marker for the completed Gameplay drop was 8.68 ms. Total ends at editing enabled or recovery complete. The maximum includes adjacent native poll boundaries crossing either end. Only intervals of at least 5 ms are logged. This measures event service and presentation inside the app. It excludes prior OS queuing and display scan-out. Startup is separate. The final uncapped initial application request reached its first scheduler tick after 809 ms, with a 208 ms startup poll gap.

The intermediate run exposed two large first-store intervals on direct destination verification. Escape took **315.46 ms** from the input helper starting the action until SDL dequeue. The same build still concentrated **135.28 ms** in final resource binding and **117.29 ms** in outgoing retirement. This motivated the checked staging-page round trip, digest distribution and incremental retirement.

For the completed final Gameplay drop, the plan peaked at **44.91 ms**. Reflection installation took 21.22 ms and the lightmap call 40.94 ms on different updates. Surface preparation spanned 1.56 s on the worker and verified transfers spanned 2.22 s across updates. No individual surface slice reached the 5 ms trace threshold in that run. Mesh digests took 150.00 ms cumulatively and at most 6.65 ms per timed model. The resource and environment scopes peaked at 23.81 and 18.48 ms. Gameplay and Bistro Day each had their longest gap at the trial Viewport. New Sandbox retirement split into a 10.92 ms outgoing scope, image slices and a 32.37 ms final destructor.

Total times are single observations with existing caches. The [baseline](../../../logs/pre_editor/loading-r1/editorBefore/console.log) and [final](../../../logs/pre_editor/loading-r1/editorLoad03/console.log) lightmap worker times alone varied from 7.78 to 3.51 s for Gameplay. Bistro Day spent 15.49 s preparing its directional inputs. The entire elapsed difference cannot be attributed to these changes.

## What the Editor actually displayed

- The [Gameplay card drag](../../../logs/pre_editor/loading-r1/editorLoad03/drag.json) delivered a scene payload at 1.57 ms. While GEHF was being prepared, the existing [details panel](../../../logs/pre_editor/loading-r1/editorLoad03/details.png) opened **1.97 ms** after the click release was dequeued. The click occurred 6.37 s into the request, before geometry appeared.
- [Gameplay in progress](../../../logs/pre_editor/loading-r1/editorLoad03/travel.png) shows 77 geometry items, 7 textures and 35 materials ready. Across **298** drawn and displayed preview frames the counts rose from 1 to 137, 0 to 77 and 33 to 61. Neutral draws peaked at 199 and fell to zero. The direct and environment stages followed. During navigation **144** updated views reached presentation in 6.25–17.97 ms from the preview camera change, with a 10.23 ms median. The [final view](../../../logs/pre_editor/loading-r1/editorLoad03/complete.png) shows the lit arcade, lanterns and reflected highlights. Scene `96dcf5ea39ca73fb` had 176 entities and 436 baked draws.
- After Ctrl+N returned to [Sandbox](../../../logs/pre_editor/loading-r1/editorLoad03/back.png), a [real double-click](../../../logs/pre_editor/loading-r1/editorLoad03/bday.json) opened [Bistro Day progressively](../../../logs/pre_editor/loading-r1/editorLoad03/cafe-check.png). Across **601** displayed previews, geometry advanced from 2 to 1,296, textures from 0 to 203 and materials from 0 to 115. Neutral draws peaked at 1,085 and fell to zero. The [published frame](../../../logs/pre_editor/loading-r1/editorLoad03/cafe-preview.png) preceded [movement](../../../logs/pre_editor/loading-r1/editorLoad03/cafe-final.png). Scene `c0495a0b1b16fccd` had 1,304 entities and 322 baked draws. No during-load camera result is claimed for Bistro.
- The preview log requires both a new draw and its displayed image. A navigation count requires an input-driven camera update reaching that path. The preview baked flag remained off. Final bindings were checked separately at publication. In the unregistered RGB rectangle from (515, 270) up to (1850, 990) exclusive on 2560 × 1360 window captures, Gameplay matched [the G3 reference](../../../logs/pre_editor/gameplay-g3/editor01/edit.png) at 99.283% of pixels, with 0.0057 mean absolute channel error on a 0–255 scale. Bistro Day matched [its reference](../../../logs/pre_editor/gameplay-g3/editor01/bistroday.png) at 99.508%, with 0.1467 mean error. These are localized checks of two views.

## Admission, cancellation and lifetime

The review retained the 7,300 MiB launch check, projected free **above 1,324 MiB**, 1,260 MiB running guard, absolute 1,024 MiB reserve and host and disk guards. The [final session](../../../logs/pre_editor/loading-r1/editorLoad03/plan.json) started at 7,726 MiB free. The table distinguishes historical debit estimates from sampled free board memory during each transaction. The 75 ms samples include other GPU clients and can miss shorter peaks.

| Final action | Sandbox free MiB | Estimated debit MiB | Projected free MiB | Observed minimum free MiB |
| --- | ---: | ---: | ---: | ---: |
| [Escape test](../../../logs/pre_editor/loading-r1/editorLoad03/cancel-entry.json) | 7,347 | 5,761 | 1,586 | 6,708 |
| [Gameplay](../../../logs/pre_editor/loading-r1/editorLoad03/drag-entry.json) | 7,371 | 5,761 | 1,610 | 1,560 |
| [Bistro Day](../../../logs/pre_editor/loading-r1/editorLoad03/bday-entry.json) | 7,361 | 5,167 | 2,194 | 2,391 |
| [30 FPS Cancel](../../../logs/pre_editor/loading-r1/editorOwner/drag-entry.json) | 7,344 | 5,761 | 1,583 | 2,394 |

- The [final opening record](../../../logs/pre_editor/loading-r1/editorLoad03/opening.csv) shows the first Gameplay request going from 190,320,440 managed bytes after cache retirement to **859,864,540** at Escape. This includes 267,752,188 combined static bytes, a pending 400,743,336-byte store and a 1,048,576-byte transfer page. Escape was dequeued 14.34 ms after the helper began the action. Restoration began 2.73 ms after dequeue and completed in **55.57 ms** from dequeue. The [same clean Sandbox](../../../logs/pre_editor/loading-r1/editorLoad03/recovered.png) returned at 190,320,440 bytes, revision 1, no selection. Reopening then succeeded.
- Gameplay retained its 268,435,456-byte combination ceiling with 683,268 bytes remaining. Three verified GEHF stores totaled 508,346,372 bytes and their transfer forecast was 510,443,524. Existing sharing covered 24 planes totaling 1,006,632,945 bytes. Gameplay presented at **6,206,049,273** managed bytes, including 4,675,250,789 texture and 335,544,320 shadow bytes. Both the [before](../../../logs/pre_editor/loading-r1/editorBefore/gpu-memory.csv) and [final](../../../logs/pre_editor/loading-r1/editorLoad03/gpu-memory.csv) sessions peaked at 6,222,968,257 managed bytes. These are engine charges and do not measure physical residency savings.
- Ctrl+N returned to 174,193,028 bytes with zero texture and shadow bytes. Bistro Day presented at **5,281,860,774** bytes, including 3,836,567,294 texture and 335,544,320 shadow bytes. All four Editor processes exited cleanly with zero managed bytes live and zero allocation refusals. No forced low-memory run or simultaneous pair of complete large scenes was required.

## Saved layout and remaining limitations

At 30 FPS the [Gameplay drag](../../../logs/pre_editor/loading-r1/editorOwner/drag.png) reached a [navigable preview](../../../logs/pre_editor/loading-r1/editorOwner/moving.png). **120** camera updates reached presentation over four seconds, with 33.64 ms median and 41.30 ms maximum latency. The [Cancel button](../../../logs/pre_editor/loading-r1/editorOwner/stopbutton.png) worked while 137 geometry items, 66 textures and 56 materials were ready. Recovery began 33.57 ms after the dequeued button release. The [restored Sandbox](../../../logs/pre_editor/loading-r1/editorOwner/recovered.png) took **167.03 ms** from release across multiple polls, with a 71.55 ms maximum gap during recovery. Managed usage went from 5,334,195,721 to 192,542,756 bytes with zero texture charge. The 2,222,316-byte difference from the pre-load value equals the planned view allowance. [Exit usage](../../../logs/pre_editor/loading-r1/editorOwner/gpu-memory.csv) was zero.

**One interval exceeded the target.** It began 4.339 s after the drop while the surface worker was active. Between [frames 2292 and 2293](../../../logs/pre_editor/loading-r1/editorOwner/passes-1.csv.clock.csv) the UI frame took 0.925 ms and no timed update or opening-render scope accounted for the **141.50 ms** poll interval. The unmeasured boundary includes frame pacing, context and swap-interval queries and scheduling. The trace cannot identify which contributed. This remains unresolved. No gap from first geometry through cancellation exceeded 71.55 ms.

**Transfer throughput depends on frame pacing.** With the saved cap, the single-page fence usually advanced one page per tick. The verified transfer interval took 16.40 s, extending the safe neutral period before first geometry. This run ended by deliberate cancellation, so a complete 30 FPS load time is unavailable. The implementation keeps the existing page budget and avoids spinning on GPU completion. Allocation, readback after signaling, individual image and mesh operations, cold shader compilation, linking, first use and final destruction can still run longer than a scheduling slice. The 100 ms goal is an engineering target. The measurements cannot establish a worst-case guarantee.

The focused runs cover a clean Sandbox, the shared open path, both cancellation points, a completed switch and normal close. Dirty-document recovery, minimization, input flooding, forced asset invalidation, request overlap, cold caches and every legacy scene were not separately exercised here. The older transaction safeguards and per-scene resources remain in place. Owner verification remains required.

## Preservation and scope

The worktree is `C:\dev\GEngine-pre-editor` on `pre-editor/refactor` at [G2](STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G2_PUBLICATION_REPORT.md) commit `6a2295d5d3c8dd39dfa6de72f7eb9aeb081f8f31`. The [G3 review](STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G3_REVIEW.md) and its provisional acceptance stand. No phase or publication operation was requested.

**Prior R1 provenance remains incomplete here.** I could not locate `STAGE_3C_RENDERER_RESOURCE_ARCHITECTURE_R1_REVIEW.md` in this checkout, local history for that path or the available C:\dev search. I did not recreate that report or resume the resource campaign after the clarification. The [remediation entry](../../../logs/pre_editor/loading-r1/entry.json) records 24 tracked differences already present. This includes the earlier G3 and documentation changes and the three GPU-budget and policy files changed in this session before the clarification. The latter include adapter-matched DXGI budget observations and reserve handling. Their bytes are pinned unchanged across this remediation. The before and after Editors both include them. The earlier [private resource experiment](../../../logs/pre_editor/resource-r1/packed01/cost.json) stopped under its host-memory guard at 614,322,176 bytes available. Its experimental packing was never installed. None of this establishes a full prior R1 pass or new Bistro Night admission.

The local [G3 recovery manifest](../../../logs/pre_editor/resource-r1/entry.json) identifies the 67-member delta over G2, including the G3 scene and GERC companion. At initial inspection the installed executable was a later link, SHA-256 `62aed6b442c9e605e1242ddc29655c5c0a35fe063104947c7f985b08f8f2b0d3`. The other 336 products matched. A private reconstruction matched the reviewed SHA-256 `ceb5a5893d59cc3c2aeb1912257727c81e98981aac8958b1e2c3d43566bff227` exactly. Both identities remain in `logs/pre_editor/resource-r1/G3-delta.zip`, SHA-256 `c628d4d916d2e87be4e9d7ca68b57a9823706ab46d0df7b265fe52dafa361266`. The local licensed project, original recoveries and shared assets are still required.

The responsiveness work did not change the combination allowance, lighting formats, accepted GI, scene bindings, textures, filtering, shadow settings or the distinction between a complete scene and a placed model. No GI was regenerated. Earlier G1/G2, Day Cinematic, original Night and Q6, Night Cinematic, Bistro Night and Emerald results retain their prior dispositions. Bistro Day was the safe second scene. No later development was started.

## Ordinary Release manual review

1. Start [Open-GEngine-Showcase.cmd](../../../Open-GEngine-Showcase.cmd) from this worktree with other GPU-heavy programs closed. Use the local `GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject` and the Release above. Keep the saved 30 FPS layout for the first check, native 1080p, 4× MSAA, 16× AF, Full textures and High shadows. The launcher checks for a running Editor, C: room and 7,300 MiB free board memory when available. Retain the review guards. From Sandbox the recorded debits require more than 7,085 MiB free before Gameplay or 6,491 MiB before Bistro Day. Defer if current pressure is unsafe.
2. In a clean Untitled Sandbox open the Content Browser's Showcase scenes. Drag **Sponza Night Gameplay** into the Viewport. Watch for immediate feedback, toggle details while lighting prepares, and check pointer, keyboard and window response. A neutral Viewport is expected until incoming geometry is safe. Watch geometry fill in, materials replace neutral draws and lighting appear. Navigate using the usual right-button camera control as soon as available.
3. During one load use **Escape** or **Cancel** before final handoff. Check that Sandbox returns with its previous selection and dirty state, with no delayed editing action. If an unsaved document prompt appears, use **Cancel** to keep the work. Never discard valuable edits for this check.
4. Reopen and let Gameplay finish. Check that the lit arcade, panes, reflected highlights, camera and normal editing return. Pay particular attention to the interval before the first geometry at the saved cap. Return to a clean Sandbox with **Ctrl+N**. If pressure permits, double-click **Bistro Day** and check the advancing courtyard and final terrace. Close normally and restore any preferences changed for inspection.

Please record the scene, cap and loading stage of any remaining pause, whether details or cancellation responded, and whether stale input reached the next document. Owner manual review is pending.

## Disk Cleanup

Only the current task's independent timing evidence was compressed losslessly on NTFS. The [allocation record](../../../logs/pre_editor/loading-r1/space.json) covers 17 untracked single-link CSVs checked for path, file ID, allocated size, modification time and SHA-256. Physical allocation fell from 71,000,064 to 23,175,168 bytes, **47,824,896 bytes reclaimed (45.61 MiB)**. The measured savings came from frame and pass traces (45,879,296 bytes), opening traces (1,286,144), GPU traces (581,632) and one host trace (77,824). All evidence remains readable in place.

| C: observation | Bytes free | GiB free |
| --- | ---: | ---: |
| Responsiveness entry | 62,414,102,528 | 58.13 |
| Immediately before compression | 62,018,936,832 | 57.76 |
| Immediately after compression | 62,066,761,728 | 57.80 |

The separate change in volume free space during compression happened to equal the allocation savings. Free space remains above the 20 GiB floor and preferred 40–50 GiB range. No broader cleanup was necessary. The external SSD was untouched. All four worktrees remain under C:\dev at `GEngine`, `GEngine-physics`, `GEngine-pre-editor` and `GEngine-rendering`. No worktree or file was removed. No salvage was needed (0 bytes).

The [integrity check](../../../logs/pre_editor/loading-r1/postflight.json) covers the Release and shared file identities, restored preferences, project and scene resources, G3 and earlier recovery dependencies, 1,783 Day blocks and 1,933 G2 blocks. Retain the local Showcase and recovery dependencies together with the executable.

**Stopped for Owner manual review. Stage 3C remains OPEN. Phase 43 remains NOT APPROVED.** No staging, commit, tag or push.
