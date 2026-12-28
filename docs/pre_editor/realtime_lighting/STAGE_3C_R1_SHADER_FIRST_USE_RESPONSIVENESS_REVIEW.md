# Stage 3C R1-S | Cold shaders and first use

**Owner review candidate. Stage 3C OPEN. Phase 43 NOT APPROVED.** The compact path now completes during the locked, cancellable opening trial. The slowest native calls can still hold the last visible image. The 100 ms interaction target is assessed separately for SDL dispatch and visible feedback.

## Identity and scope

- The [ordinary VS 2022 Release x64 Editor](../../../bin/Development/Release/GEngineEditor/GEngineEditor.exe) is `3b612d73abaaf1b4ac912a7a0ace9d21c125cd4079cc35a63cb0707e09e210e1`. [Solution target and inputs](../../../logs/pre_editor/shader-r1s/build04/input.json), [build log](../../../logs/pre_editor/shader-r1s/build04/msbuild.log) and [result](../../../logs/pre_editor/shader-r1s/build04/result.json) cover GEngineEditor and its dependencies. Zero warnings, zero errors. This was an incremental solution target build.
- [R1](STAGE_3C_RENDERER_RESOURCE_ARCHITECTURE_R1_REVIEW.md) Release `20c0b478e5e4b8fce5a554ad69a88452fc7f6ec3f43ee38de358801a951023eb` was preserved before editing. The [44-member recovery ZIP](../../../logs/pre_editor/shader-r1s/R1-delta.zip) has SHA-256 `59638d060624560748520b751ba95dafd01fbc65f06c543bb1eb488e93b72a30`. Its [member ledger](../../../logs/pre_editor/shader-r1s/entry.json) covers the incoming source, opening trace, three changed build products and supporting records. Keep the unchanged [R1 product set](../../../logs/pre_editor/resource-r1/continuation/build02/products.json) and recovery chain with this delta.
- Published G2 remains `6a2295d5d3c8dd39dfa6de72f7eb9aeb081f8f31` on `pre-editor/refactor`. [Provisional G3](STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G3_REVIEW.md) and the [accepted progressive loader](STAGE_3C_R1_PROGRESSIVE_LOADING_RESPONSIVENESS_REVIEW.md) retain their earlier evidence and limitations. No replay of those campaigns. No GI generation, shader source, asset, material, quality, admission policy, FPS preference or backend change.

## What blocked R1

The [original console](../../../logs/pre_editor/resource-r1/continuation/editorR101/console.log), [event trace](../../../logs/pre_editor/resource-r1/continuation/editorR101/opening.csv), [frame clock](../../../logs/pre_editor/resource-r1/continuation/editorR101/passes-1.csv.clock.csv) and [pass timings](../../../logs/pre_editor/resource-r1/continuation/editorR101/passes-1.csv) locate several independent costs.

1. Seven indirect receiver variants already used the isolated compiler. Zero-vertex driver activation of the mapped opaque, profile and cutout receivers took 1,469.63, 1,065.31 and 1,624.12 ms. Those intervals align with 1,470.61, 1,065.95 and 1,625.10 ms gaps on the opening frames. A separate context did not prevent same-process serialization.
2. Forward trials established residency. Frame 59260 recorded 544.71 ms of opaque GPU work and 54.22 ms masked. The next frame spent 572.67 ms in present. The old readiness test allowed input before compact admission had finished.
3. The 9,008.82 ms SDL interval began about 2.77 ms before input enabled. Frame 59262 occupied 9,005.61 ms and pulled 17 compact programs through synchronous creation. Whole-session demand totals were 17 source links, five binary hits, 8,127.34 ms of linking and 52.26 ms of import. The approximately 881 ms difference between the interval and session linking is **unassigned**. These counters have different scopes. Packing, reflection, extraction, resource admission and first dispatch share this path. GPU durations overlap CPU work. The first compact masked pass recorded 275.11 ms on the GPU and another poll gap reached 260.01 ms.

## Targeted changes

The [source comparison against the saved R1 bytes](../../../logs/pre_editor/shader-r1s/build04/r1s.diff) isolates this work from the pre-existing G3, loading and R1 changes.

- `SceneRenderResources.cpp`, `SceneShaderReload.inl`, `SceneShaderTasks.inl`, `SceneShaderProgram.h` and `ThumbnailService.cpp` use the existing material and receiver recipes. A visible geometry or default material card requests Standard programs before creating its surface. The incoming compact scene prepares cutout replay with the real material and pairs the unmapped replay with its receiver. Only the projected mask recipe accepts its exact additional binding 5, one unsigned 32-bit array at offset zero with stride four. All prior checks remain.
- `ShaderBackend.h`, `ShaderCompilation.cpp`, `ShaderCompilerProcess.h` and `ShaderGeneration.h` reuse the private compiler child and the owned shared WGL importer. Up to four independent requests can be in flight. Immutable input packing, binary lookup, validation and import use the existing generation. The child checks ARB/KHR completion when supported, with a bounded polling interval followed by the mandatory status check. A positive hint does not guarantee a cheap final check. Only the importer exercises eligible receivers and compute programs, one activation per owner release, using zero vertices or zero groups. Local reflection requiring resident handles waits for the real view.
- `FrameSubmission.h`, `FrameSubmission.cpp` and `CompactVisibility.inl` select the actual rate, field format, stripe, slots and local reflection specialization after the forward residency fence and the existing hardware, draw and pressure checks. The renderer requests the exact batch and keeps the complete forward image available. It rechecks the plan on retry and claims only a fully matching batch, without re-linking or packing twice on the successful retry. A separate forward trial separates resident view creation from first local reflection dispatch. The existing last-use fence and accounting own the handles.
- `SceneShaderReload.h`, `ProjectEditorHost.cpp` and `OpeningViewport.inl` keep the normal SDL loop and ImGui input running while native activation or a trial fence is pending. During these intervals the Editor ends the CPU UI frame without submitting a swap. It retains the previous image, and only real submissions count for presentation. The preview, loading details and cancellation use their ordinary routes. The outgoing session remains recoverable until a complete locked trial is presented. Shader failure follows the opening failure path. The review-only private program cache override requires the existing loading trace and an absolute path.
- The existing cache still checks driver and binary format, exact stage sources, definitions, dependencies, identity, checksum and linked layout. Its limits remain 128 MiB and 256 records. New roots are registered together against the published snapshot. Required generation candidates must match the requested identity, current source bytes and published snapshot before adoption. No scene pointers, GL target ownership or mutable material state pass to the compiler. Canceled work cannot install a replacement. No new worker pool, warm-everything startup list or background GL calls on general-purpose workers were added.

## Focused test

The [cold launch](../../../logs/pre_editor/shader-r1s/editorCold05/plan.json) and [fresh-process warm launch](../../../logs/pre_editor/shader-r1s/editorWarm03/plan.json) used the same stock executable, local Showcase project and NVIDIA RTX 3070 Laptop GPU, 8 GiB, driver 610.88, OpenGL 4.6. The only application argument was the ordinary project selection. The [guarded driver](../../../logs/pre_editor/shader-r1s/ordinary_r1s.py) used foreground Windows clicks on the confirmed Night card. It used R1's measurement layout with VSync and limit off temporarily. Five preferences were saved and restored. No alternate render host or scene loader supplied these results.

The [private seed](../../../logs/pre_editor/shader-r1s/E-seed.json) copied 232 previously cached program records, excluding the 24 written during R1's Night visit. This was a **scene-cold** test with a new NVIDIA GLCache directory. The [pre-launch inventory](../../../logs/pre_editor/shader-r1s/editorCold05-visit.json) had none of those keys or driver files. Each excluded key was subsequently built from source in the isolated child and written once. The [warm inventory](../../../logs/pre_editor/shader-r1s/editorWarm03-visit.json) contained them and all 24 restored successfully. The other 42 opening programs hit in both visits. No fallback compilation. No purge of the accepted user store or global driver state. Driver-internal caches outside the redirect and OS file caching are uncontrolled.

[Cold log](../../../logs/pre_editor/shader-r1s/editorCold05/console.log) · [Cold event trace](../../../logs/pre_editor/shader-r1s/editorCold05/opening.csv) · [Cold measurements](../../../logs/pre_editor/shader-r1s/editorCold05-measurement.json) · [Warm log](../../../logs/pre_editor/shader-r1s/editorWarm03/console.log) · [Warm event trace](../../../logs/pre_editor/shader-r1s/editorWarm03/opening.csv) · [Warm measurements](../../../logs/pre_editor/shader-r1s/editorWarm03-measurement.json)

| Request through readiness | R1 observation | R1-S cold | R1-S warm |
| --- | ---: | ---: | ---: |
| Feedback presented | 6.08 ms | 6.27 ms | 9.12 ms |
| Verified surface transfers completed | 31.29 s | 29.15 s | 29.97 s |
| Maximum poll interval across transfers | 42.86 ms | 41.54 ms | 41.72 ms |
| First visible geometry | 31.54 s | 29.39 s | 30.22 s |
| Scene resources ready | 52.55 s | 49.36 s | 47.61 s |
| Trial begins | 115.35 s | 108.00 s | 48.08 s |
| Input enabled | 116.00 s | 117.29 s | 50.30 s |
| SDL interval crossing input enabled | 9,008.82 ms | 26.32 ms | 26.07 ms |
| Longest SDL interval from request to return command | 9,008.82 ms | 169.67 ms | 164.50 ms |
| Whole-session synchronous demand link time | 8,127.34 ms | 0 ms | 0 ms |

The old input marker preceded the long synchronous frame, which returned about 125 s after the request. The new marker follows actual compact use. The measured cold visit took 66.99 s longer than warm. The comparison is one observation per condition, with different file and driver history. It establishes where the time was spent and how long input waited. It is not a loading speed guarantee.

### Shader breakdown

Aggregate milliseconds from the same 24 recipe keys. Stage submission includes stage creation and compile calls. Link submission times only the call to link. The completion column measures the child flush and poll window. Final status includes linked program finalization and uniform lookup. The driver can charge compilation to any of these calls. Layout inspection and binary export are in the child. Import and verification include the shared context's binary load, reflection, layout comparison and applicable packed interface checks. The columns overlap across programs and should not be added to wall time.

| Group | Stage | Link submit | Completion | Final status | Layout | Export | Import | Verify | Importer first use |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Cold receivers, 7 | 228.52 | 0.024 | 21,755.17 | 27,997.19 | 33.75 | 11.99 | 97.43 | 85.03 | 6,220.96 |
| Cold compact, 17 | 197.05 | 0.057 | 3,269.00 | 1,608.39 | 39.03 | 3.42 | 33.01 | 64.84 | 909.26 |
| Warm receivers, 7 | — | — | — | — | — | — | 89.19 | 78.43 | 30.63 |
| Warm compact, 17 | — | — | — | — | — | — | 28.09 | 72.80 | 13.48 |

The seven receivers used four batches. Their worker-side packing totaled 36.85 ms and isolated compiler waits totaled 51,459.36 ms. The 17 compact programs used one generation, 23.67 ms packing and 5,481.63 ms of compiler waits. For example, the local probe profile returned a positive hint in one poll (0.164 ms) and still took 2,399.064 ms in the final status path. The three mapped receiver activations lasted 2,562.37, 1,295.88 and 2,362.72 ms. Thirteen eligible compact compute activations peaked at 195.85 ms. Four direct preview activations outside the 24 totaled 3,018.38 ms cold and 27.18 ms warm. Even a valid program binary can leave expensive native work.

### Actual interaction and remaining stalls

The [input comparison](../../../logs/pre_editor/shader-r1s/input-check.json) uses SDL performance ticks and Windows QPC at 10 MHz. The trace records poll intervals at or above 5 ms. The loader's separate `response` and `gap` rows describe time between advances of the loading step. They can legitimately include long driver or GPU waits while the event loop is running. The [frame clock](../../../logs/pre_editor/shader-r1s/editorCold05/passes-1.csv.clock.csv) measures actual scheduler boundaries. None of these clocks measures physical display scanout.

- Real desktop mouse input opened Details 5.24 ms after the observed release. During the 2,562.37 ms opaque activation, a [second click on Less](../../../logs/pre_editor/shader-r1s/editorCold05/react.json) changed ImGui state 1.05 ms after SDL received the release. **The change reached swap return 2,241.50 ms after that release.** The longest interval between scheduler submissions during this wait was 2,563.75 ms. Polls overlapping importer activations peaked at 7.23 ms cold and 5.64 ms warm. Visible feedback still misses the target on this driver.
- The [cold pass timings](../../../logs/pre_editor/shader-r1s/editorCold05/passes-1.csv) show three Bistro poll gaps over 100 ms. The first trial took 149.61 ms, including 91.67 ms submitting opaque work. Compact admission took 155.73 ms inside a 169.67 ms interval, including 88.57 ms creating resident views and storage. First evaluation took 121.70 ms inside a 146.26 ms interval. The first forward trial's opaque GPU time was 796.62 ms. The three trial fences spanned 782.07, 510.12 and 501.12 ms while events continued. An extra forward trial costs time and separates storage creation from dispatch.
- [Warm timings](../../../logs/pre_editor/shader-r1s/editorWarm03/passes-1.csv) still show 104.65 and 164.50 ms intervals during compact discovery and allocation. Warm first evaluation took 12.09 ms. The first-use difference cannot be assigned entirely to one shader. The final dispatch includes real probe work, readback and command submission. The longest poll **starting after input enabled** before Ctrl+N was 27.01 ms cold and 27.18 ms warm.
- Outside Bistro, initial Sandbox startup reached 230.03 ms cold and 204.95 ms warm. On the [earlier build](../../../logs/pre_editor/shader-r1s/editorCold03-measurement.json) showing the first geometry card on maximize crossed a 1,166 ms poll gap. On the final build its two cold activations took 1,734 and 945 ms off the event loop. From the maximize action to the Night request the peak poll interval was 60.41 ms. Returning to Sandbox still reached 175.29 ms cold and 134.40 ms warm.
- The [separate Escape check](../../../logs/pre_editor/shader-r1s/editorCancel01/interrupt.json) interrupted the first pending trial fence. The [event trace](../../../logs/pre_editor/shader-r1s/editorCancel01/opening.csv) shows 14.39 ms to SDL dequeue, 15.03 ms to ImGui cancellation, 472.46 ms to start recovery after GPU completion, 1,074.33 ms to release incoming resources and 1,378.67 ms to input in the [restored clean Sandbox](../../../logs/pre_editor/shader-r1s/editorCancel01/recovered.png). The worst overlapping poll was 63.91 ms. The canceled generation never enabled input. The [session](../../../logs/pre_editor/shader-r1s/editorCancel01/cost.json) closed normally with [zero managed bytes and refusals](../../../logs/pre_editor/shader-r1s/editorCancel01/gpu-memory.csv). Cancellation acknowledges intent promptly and still waits for safe ownership boundaries.

**The approximately 100 ms target remains open.** These runs cover the primary single viewport. Tiled or secondary-only views can alternate extents on shared submission storage and retain their existing path. A missing preparation context prevents a required compact batch from being claimed. Other devices, non-binary drivers, live source edits, capped timing, sustained navigation, unsaved-document restoration and cancellation inside a cold compiler child were not qualified by this focused visit. The [prior native first-use investigation](../SHADER_NATIVE_FIRST_USE_RESPONSIVENESS_FOLLOW_UP.md) describes same-process presentation limitations. R1-S retains one ordinary Editor window and backend.

### Progressive presentation and R1 invariants

[Early preview](../../../logs/pre_editor/shader-r1s/editorCold05/preview.png) progressed through 563 cold and 569 warm preview samples. Geometry, texture and material counts reached 1,296, 203 and 115. The [cold ready image](../../../logs/pre_editor/shader-r1s/editorCold05/presented.png) and [warm ready image](../../../logs/pre_editor/shader-r1s/editorWarm03/presented.png) matched exactly in the 1,320 × 690 RGB viewport interior at (530, 297). This compares the two candidate views. The old R1 presentation screenshot predates its first compact frame.

- Both visits activated `b157d18e00002026` with 1,319 entities, 1,591 mapped static draws, 2,832,120 triangles, 2,148 handles and no fallback. The original 268,435,456-byte combined policy and 1,073,741,824-byte GPU reserve remained in effect. The base took 89,509,000 bytes. The separately admitted three verified surface stores took 1,488,385,444 bytes, with a 1,490,482,596-byte transfer peak and 1,577,894,444 total live lighting bytes. VDC3 still used stripe 96, 2,097,152 incident slots, 170,557,472 cache bytes and 276,042,912 total compact bytes including 32 local probes at edge 80, five levels.
- [Cold admission](../../../logs/pre_editor/shader-r1s/editorCold05/bnight-entry.json) and [warm admission](../../../logs/pre_editor/shader-r1s/editorWarm03/bnight-entry.json) each measured 7,370 − 5,940 = 1,430 MiB, above the strict 1,324 MiB guard. [Cold](../../../logs/pre_editor/shader-r1s/editorCold05/cost.json) and [warm](../../../logs/pre_editor/shader-r1s/editorWarm03/cost.json) minima were both 1,704 MiB. The [cold](../../../logs/pre_editor/shader-r1s/editorCold05/gpu-memory.csv) and [warm](../../../logs/pre_editor/shader-r1s/editorWarm03/gpu-memory.csv) ledgers peaked at 6,070,342,514 managed bytes, then reached zero with zero refusals. Both logged retirement of all compact handles and normal process exit. The ledger excludes untracked driver allocations.

### Corrections and evidence boundaries

The [first build](../../../logs/pre_editor/shader-r1s/build01/msbuild.log) used the wrong project error field. The first input attempt stopped at a DPI coordinate guard. The [first mask admission](../../../logs/pre_editor/shader-r1s/editorCold02/console.log) rejected the previously unseen projected index block. The next cold visit succeeded but combined storage and dispatch in a 298.91 ms interval. The final build split those steps and added demand-based thumbnail preparation. A later foreground loss ended a partial cold attempt cleanly. Two warm starts also stopped before scene input due to foreground checks. These are excluded from completed measurements.

The warm visit completed and returned to Sandbox. The optional second card lookup then [failed its image comparison](../../../logs/pre_editor/shader-r1s/editorWarm03/actions-error.txt) before clicking. Its driver therefore reported failure. Only the completed warm opening and return supply warm data. The cancellation result comes from the independent [verified foreground run](../../../logs/pre_editor/shader-r1s/editorCancel01/actions.json). The [integrity record](../../../logs/pre_editor/shader-r1s/verification.json) binds the candidate, logs, measurements, settings, recovery and cache identities.

## Owner review in the ordinary Editor

1. Save existing work first. Use [Open-GEngine-Showcase.cmd](../../../Open-GEngine-Showcase.cmd) with the candidate above and normal preferences. Leave caches intact. The normal launch can be warm or cold depending on local history. The isolated test did not prime the normal program store.
2. Retain R1's launch checks. At least 7,300 MiB free on the board, more than 40 GiB on C and more than 4,520,749,868 bytes each of available RAM and commit are required for the measured setup. Use a clean Sandbox and the saved compact profile, single primary 1920 × 1080 viewport, 4× MSAA, 16× AF, Full textures, High shadows and High Fidelity. Defer if recent free GPU memory is at or below 7,264 MiB or pressure is unstable. Retain the 1,260 MiB running guard, the 1,024 MiB absolute reserve, the 600 MiB host and 35 GiB running disk guards. Cancel or close safely on pressure.
3. In the Content Browser open Scenes, then Showcase. Double-click **Bistro Night**. Check first feedback, progressive geometry and materials, and the loading details. Exercise Details and Less. During preparation use Escape or Cancel once and verify the original document or clean Sandbox returns. Recheck headroom before reopening.
4. Allow the next visit to complete. Check the final café, paving, string lights and scooter reflections, including the transition from the forward trial. The trial remains locked until the scene is ready. In Free View use a right drag and short W presses. Check responsiveness immediately after activation, then use Ctrl+N to return to Sandbox and close normally. Keep the preferred FPS setting. The saved cap can change total opening time.

## Disk Cleanup

The [NTFS allocation record](../../../logs/pre_editor/shader-r1s/space.json) covers only 960 untracked single-link files created for this work. Lossless compression of 25 CSV traces reclaimed 27,131,904 bytes. Compressing 935 private seed copies verified against their originals reclaimed 169,676,800 bytes. Total allocation fell from 306,061,312 to 109,252,608 bytes, **196,808,704 bytes reclaimed (187.69 MiB)**. Hashes, lengths, modification times and file IDs remained unchanged.

| C drive | Free bytes | Free GiB |
| --- | ---: | ---: |
| Task entry | 61,278,662,656 | 57.07 |
| Before compression | 60,620,615,680 | 56.46 |
| After compression | 60,813,737,984 | 56.64 |

Free space reflects other activity and retained evidence. Headroom remains above the preferred range. All four worktrees remain in place. No worktree was removed and salvage was zero bytes.

| Worktree | HEAD | Branch |
| --- | --- | --- |
| `C:/dev/GEngine` | `2829cfa` | `feature/imgui_editor` |
| `C:/dev/GEngine-physics` | `8903028` | `physics/refactor` |
| `C:/dev/GEngine-pre-editor` | `6a2295d` | `pre-editor/refactor` |
| `C:/dev/GEngine-rendering` | `9995074` | `rendering/refactor` |

The final integrity check covers all 337 Release products, 313 shared runtime file identities, 189 installed project assets and 214 shared dependencies, the G2 tag, earlier recovery archives, 1,783 Day and 1,933 Gameplay solver blocks, profiles and measurements. The accepted asset and cache directories, original build recovery files, shared links, toolchains and external SSD were left untouched by cleanup. Keep the local project and recovery chain with this build. The postflight record is stored in `logs/pre_editor/shader-r1s/postflight.json`.

**Stopped for Owner review. Stage 3C remains OPEN. Phase 43 remains NOT APPROVED.** No staging, commit, tag, push, Trees, Ivy, Botanical Rendering or other stage was started.
