# Final Bistro performance review

**Strict Bistro non-regression failed the final matched comparison.** Mean FPS fell 2.2%, frame P95 rose 1.525 ms and P99 rose 2.296 ms. Nine of 497 final frames exceeded 20 ms, compared with one of 511 reference frames. The earlier loading slowdown did not reproduce. The captures locate excess frame time in ordinary submission and work outside named pass timers. They do not identify a specific production change responsible for it. The measured Editor is the delivery for Owner inspection. [Frame counts and pass coverage](../../logs/pre_editor/post-phase-39/bistro-final-closure/window-audit.json)

| Frozen Bistro Exterior – Lighting Stress | Pre-occlusion Release | Final Release |
|---|---:|---:|
| Mean FPS | 63.39 | 61.98 |
| Frame P95 / P99, ms | 17.036 / 17.977 | 18.561 / 20.273 |
| Scene CPU P95 / P99, ms | 7.482 / 8.208 | 7.918 / 9.597 |
| Scene GPU P95 / P99, ms | 14.959 / 15.232 | 15.146 / 15.512 |
| Opaque CPU / GPU P95, ms | 2.258 / 5.583 | 2.560 / 5.633 |
| Editor UI / Present CPU P95, ms | 1.034 / 3.654 | 1.040 / 3.382 |
| Mean scene draws per frame | 3,181.49 | 3,180.63 |
| Collider draws / vertices | 0 / 0 | 0 / 0 |
| Peak logical GPU bytes | 5,567,716,356 | 5,567,718,404 |
| Open request to first presented frame, s | 21.609 | 20.699 |

One ordinary Editor process per executable opened Bistro through the Content Browser. Both used the same saved camera, single viewport, fixed 1920×1080, 4× MSAA, 16× AF, High shadows and lossless material profile. The stationary camera observed running simulation with 32 enabled lights and six shadow owners (one Directional, two Point, three Spot). The desktop was 2560×1440 at 60 Hz with the Editor configured for uncapped presentation. The reference ran first, reversing the preceding comparison. All complete frames in the original eight-second window had scene GPU timings. [Protocol](../../logs/pre_editor/post-phase-39/bistro-final-closure/protocol.md) · [Reference measurements](../../logs/pre_editor/post-phase-39/bistro-final-closure/reference-cpu-large/summary.json) · [Final measurements](../../logs/pre_editor/post-phase-39/bistro-final-closure/delivery-cpu-large/summary.json) · [Reference view](../../logs/pre_editor/post-phase-39/bistro-final-closure/reference-cpu-large/running.png) · [Final view](../../logs/pre_editor/post-phase-39/bistro-final-closure/delivery-cpu-large/running.png)

## Frame attribution

With collider visualization off and no local shape preview, the Editor skips collider preparation. A running single view uses its ordinary submission path. Both captures recorded one occurrence of every expected scene, UI and Present pass per frame, with zero debug draws and items throughout. Debug GPU P95 was 0.001 ms in both. The first presented scene occupied 5,567,679,008 logical bytes in both. The 2,048-byte difference at peak was in the submission-buffer category. Both exited normally, with zero allocation refusals and zero live logical bytes at shutdown. [Viewport submission](../../GEngineEditor/src/ProjectEditorHost.cpp) · [Debug pass](../../GEngine/src/Renderer/FrameSubmission.cpp) · [Reference allocations](../../logs/pre_editor/post-phase-39/bistro-final-closure/reference-cpu-large/gpu-memory.csv) · [Final allocations](../../logs/pre_editor/post-phase-39/bistro-final-closure/delivery-cpu-large/gpu-memory.csv)

Scene CPU P95 rose 0.436 ms. Opaque and picking CPU P95 rose 0.303 and 0.193 ms respectively. The slowest final frame took 22.724 ms, including 8.993 ms of named scene CPU work, 1.182 ms in Present and 0.015 ms in Debug. Of its 11.962 ms outside named scopes, 11.808 ms fell inside the scheduler frame. The ordinary timer covers extraction, submission setup and timing collection in that interval without resolving their individual contributions or driver waits. Main-window thread execution averaged 14.77 → 15.28 ms per frame. Median GPU conditions were 1,380 → 1,387.5 MHz, 73 → 79 °C, 87.5 → 89.3 W and 99% utilization in both. The two-second windows varied. Attribution to a particular code change remains **INCONCLUSIVE**. [Frame and thread attribution](../../logs/pre_editor/post-phase-39/bistro-final-closure/bistro-attribution.json) · [Scheduler](../../GEngine/src/Renderer/FrameScheduler.cpp) · [Timer boundaries](../../GEngine/src/Renderer/PassTiming.cpp)

## Scene opening and resource preparation

| Engine stage | Reference | Final |
|---|---:|---:|
| First loading feedback | 7.18 ms | 4.09 ms |
| Deserialization complete | 23.44 ms | 25.29 ms |
| Scene resources ready | 21.384 s | 20.460 s |
| Publication / input enabled | 21.429 / 21.432 s | 20.502 / 20.507 s |
| Cumulative image-worker time | 15.832 s | 14.499 s |
| Cumulative image admission time | 1.380 s | 1.377 s |
| Renderer preparation | 12.84 ms | 15.30 ms |

Both processes prepared 1,332 entities, recorded 283 worker reads and 969 batch hits, uploaded 202 textures and transferred exactly 3,677,139,956 bytes. Both full sessions recorded the same derived keys and action counts. Worker time overlaps main-thread activity. The benchmark pre-read the same 821 persistent cache files and 4,326 project inputs before each launch. That external conditioning took 15.71 and 4.10 seconds respectively. The table measures fresh-process opening with warmed files. [Input manifest, reference](../../logs/pre_editor/post-phase-39/bistro-final-closure/reference-cpu-inputs.json) · [Input manifest, final](../../logs/pre_editor/post-phase-39/bistro-final-closure/delivery-cpu-inputs.json) · [Loading traces and attribution](../../logs/pre_editor/post-phase-39/bistro-final-closure/loading-attribution.json)

The preceding 22.20 → 34.90 s loading result remains recorded. Across its loading-screen frames, cumulative Present time grew from 17.38 to 29.54 s as the frame count rose from 5,638 to 9,987. Time between scheduler frames was 3.24 versus 3.23 s. In the final pair, 5,393 versus 5,211 loading frames spent 16.66 versus 0.22 s in Present and 3.27 versus 18.89 s between scheduler frames. These counters locate elapsed time while asynchronous preparation runs. They cannot determine why waiting moved between scopes or establish a repeatable loading speedup. [Historical and final loading intervals](../../logs/pre_editor/post-phase-39/bistro-final-closure/loading-attribution.json)

## Disposition and delivery

The earlier authoring comparison remains a measured P99 failure (27.676 → 33.480 ms). Its worst candidate frame included 21.22 ms outside named scopes. The final pair also missed the 16.67 ms P95 and 20 ms P99 objectives despite averaging over 60 FPS. The attribution supports retaining the current executable for inspection. Production code and authored assets received no changes in this review. The existing final-binary Box Stack and initial-overlap evidence carries forward. Owner acceptance is pending, OD-11 remains INCONCLUSIVE and formal performance qualification remains SUSPENDED. [Unified authoring and simulation evidence](POST_PHASE_39_UNIFIED_COLLIDER_AUTHORING_REVIEW.md) · [Previous occlusion review](POST_PHASE_39_COLLIDER_OCCLUSION_REVIEW.md)

- [Final ordinary Release x64 Editor](../../bin/Release/GEngineEditor/GEngineEditor.exe) — SHA-256 `ee69717d1a76d8a0322d8cfc9a6732245a58273ccd818c7a578419dccf8439e5`.
- Preserved pre-occlusion reference — SHA-256 `9850ba34e0e884ddeaa5f3c6f5430b4d5af05c35f422b74401520aef5446a497`.
- For manual inspection, open `C:\dev\GEngine-LocalProjects\RenderingShowcase\RenderingShowcase.geproject`, open **Bistro Exterior - Lighting Stress** from **Assets → Scenes**, leave **Collider outlines** off, and choose **Simulation → Start** at the saved view.
