# Phase 36 · Stationary Warehouse performance isolation

**The ordinary Release Editor is available for Owner inspection. The stationary whole-frame non-regression requirement remains unmet.** The longer frame tails reproduced with both versions of popup routing. The main thread could spend about 10.3 ms at P95 inside the SDL swap-interval query, or spend that time in Present. It switched between those behaviors even with the delivered UI code held fixed. The bounded experiment found no production correction with a demonstrated frame-time benefit. [Ordinary Editor](../../bin/Release/GEngineEditor/GEngineEditor.exe) · [Delivery identities](../../logs/pre_editor/phase-36/final-performance-isolation-01/delivery.json)

## What the ordinary builds measured

| Stationary Warehouse, preceding → delivered | Frame P95 (ms) | Frame P99 (ms) | Opaque CPU P95 (ms) | Opaque GPU P95 (ms) | Present P95 (ms) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Original pair | 12.114 → 14.038 | 13.976 → 15.039 | 0.341 → 0.605 | 4.471 → 4.448 | 10.885 → 0.052 |
| Foreground, reversed launch order | 12.108 → 14.022 | 12.483 → 14.060 | 0.315 → 0.616 | 4.430 → 4.426 | 10.779 → 0.052 |

These frame intervals came from the original observer's timestamped pass-log arrivals. The new investigation measured consecutive engine frame starts directly. The original runs used two displays at 60 Hz. The isolation runs used the available 2560 × 1440 display at 165 Hz. All used the same scene bytes, camera, 1451 × 674 scene target, Match Viewport at 100%, 16× MSAA, 16× AF, High shadows, VSync off and unlimited FPS. The difference in display configuration limits direct comparison of absolute frame tails. [Original comparison](../../logs/pre_editor/phase-36/final-ui-default-01/default-comparison.json) · [Foreground follow-up](../../logs/pre_editor/phase-36/final-ui-default-01/stationary-followup.json) · [Isolation plan](../../logs/pre_editor/phase-36/final-performance-isolation-01/plan.json)

## Popup routing and opaque submission

Two foreground launches used the same instrumented Release executable. Each switched between the archived main-menu route and the delivered all-panel route in one live graphics context. Each row covers six stationary seconds. Frame times use the engine performance counter. The two right-hand timing columns show where the main thread spent time.

| Launch and route | Frames | Frame P95 / P99 (ms) | Opaque CPU / GPU P95 (ms) | Swap-interval query P95 (ms) | Present P95 (ms) |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 · Archived | 806 | 13.535 / 14.210 | 0.551 / 4.452 | 10.330 | 0.051 |
| 1 · Delivered | 813 | 12.187 / 12.441 | 0.278 / 4.537 | 0.006 | 10.880 |
| 1 · Archived | 809 | 12.272 / 12.554 | 0.300 / 4.558 | 0.005 | 10.946 |
| 2 · Delivered | 807 | 13.353 / 13.979 | 0.528 / 4.441 | 10.273 | 0.052 |
| 2 · Archived | 797 | 13.720 / 14.384 | 0.543 / 4.482 | 10.364 | 0.058 |
| 2 · Delivered | 801 | 13.549 / 14.217 | 0.513 / 4.503 | 10.344 | 0.051 |

**Idle popup cost.** Across 4,833 frames, the watched popup, dismissal and native-event counts were all zero. The measured popup-routing sections took at most 1.9 µs at P99 in any window. Every frame submitted 70 opaque draws for 274 items with the same camera, 16 allocated samples and zero shadow updates. The older scene reader resolved the Warehouse's omitted sample field to 16 before render-target admission. The 4× new-scene default had no settled-frame work in this scene. [Crossover data and source captures](../../logs/pre_editor/phase-36/final-performance-isolation-01/crossover-results.json) · [Editor popup dispatch](../../GEngineEditor/src/ProjectEditorHost.cpp#L3804) · [SDL input routing](../../GEngine/src/Managers/EventManager.cpp#L70) · [Scene reader](../../GEngine/src/Project/SceneDocument.cpp#L285)

**CPU and presentation.** In the four windows with short Present calls, the main thread consumed 99.1–99.6% of one logical CPU. Inner probes measured 33.7–34.1 million thread cycles at P95 inside `SDL_GL_GetSwapInterval`. In the other two windows the main thread used 30.5–31.3% of one CPU and spent about 10.9 ms at P95 presenting. Opaque submission itself used about 1.62–1.74 million thread cycles at P95 in the first case and 0.92–0.99 million in the second. This confirms additional CPU activity inside opaque submission under the first timing pattern. The counters cannot separate application instructions from driver execution. The manual limiter waited zero milliseconds throughout. [Engine pacing decision](../../GEngine/src/Core/BaseApp.cpp#L729) · [Native interval query](../../GEngine/src/Windows/SDLWindow.cpp#L367) · [Presentation](../../GEngine/src/Renderer/FrameScheduler.cpp#L271) · [Thread counters](../../logs/pre_editor/phase-36/final-performance-isolation-01/attribution.json)

The longer-tailed windows usually alternated between opaque timestamps becoming readable two and three frames after submission. Both ordinary builds from the earlier Render Resolution comparison already exhibited that pattern before the unified popup and authoring-default changes. Query availability is an observation of completed GPU timestamps. The captures do not measure queue depth, physical scan-out or the driver's choice of wait location. [Historical per-frame comparison](../../logs/pre_editor/phase-36/final-performance-isolation-01/historical-availability.json) · [Timestamp collection](../../GEngine/src/Renderer/PassTiming.cpp#L150)

## Isolated swap-interval check

One additional foreground launch kept the delivered UI route fixed. The engine queried the actual interval each frame, briefly reused the observed zero at cap zero, then resumed actual queries. The last query exceeding 5 ms occurred at **19.859 s**. The 388 queries in seconds 20–23 already took at most **0.0164 ms**. The hold began at 23 s. Direct boundary reads on either side of the hold returned zero. The middle window had no per-frame interval observations. [Control plan](../../logs/pre_editor/phase-36/final-performance-isolation-01/query-control-plan.json) · [Frame trace and boundary reads](../../logs/pre_editor/phase-36/final-performance-isolation-01/query-control-results.json)

| Final routing throughout | Frame P95 / P99 (ms) | Present P95 (ms) | FPS | Main-thread CPU seconds in window |
| --- | ---: | ---: | ---: | ---: |
| Query each frame, mixed wait locations | 13.270 / 14.142 | 9.413 | 131.98 | 5.266 |
| Hold observed interval | 12.170 / 12.531 | 10.853 | 136.62 | 1.813 |
| Resume queries every frame | 12.180 / 12.513 | 10.910 | 136.19 | 1.766 |

The wait moved before the intervention. Restoring the query changed P95 by +0.010 ms and P99 by −0.018 ms. The effect of removing the query *during a sustained expensive interval* remains unmeasured. The evidence supports retaining accurate per-frame VSync reporting. The driver or compositor condition that selects the wait location remains unresolved. [Transition timing](../../logs/pre_editor/phase-36/final-performance-isolation-01/attribution.json)

## Delivery and limits

The crossover used an AC-powered RTX 3070 Laptop GPU on driver 610.88. Window medians ranged from 1530–1575 MHz, 67–74.5 °C and 85.6–86.1 W. The adjacent windows used to compare different routes within the same wait pattern met the existing clock and temperature limits. The private observers shared the linked renderer and included both routes in one executable. Their absolute timings do not qualify the shipping binary. In the captured viewport crop, 17 of 865,480 pixels differed by more than two channel levels between crossover launches, with a maximum difference of four. Both historical ordinary comparisons had matched every compared pixel. [Captured Editor image](../../logs/pre_editor/phase-36/final-performance-isolation-01/crossover-final/reference.png) · [Image, GPU and foreground evidence](../../logs/pre_editor/phase-36/final-performance-isolation-01/crossover-results.json)

The ordinary Release binary and its eight delivered UI/default production inputs retain their reviewed hashes. The previous ordinary Release build recorded **0 errors and 0 warnings**. Debug recorded **0 errors and 870 existing bundled spdlog/fmt warnings**, with zero actionable first-party warnings. This investigation built private observers only. Warm receiver GPU results retain their accepted disposition. Cold first submission and first presentation remain open. Four-owner PCF CPU tails, historical strict single-view and whole-frame findings, and OD-11 remain **INCONCLUSIVE**. Formal performance qualification remains **SUSPENDED**. [Build logs and prior dispositions](PHASE_36_FINAL_UI_AND_DEFAULTS_REVIEW.md#build-and-owner-inspection) · [Verified identities](../../logs/pre_editor/phase-36/final-performance-isolation-01/delivery.json)

**Owner inspection.** Launch `C:/dev/GEngine-pre-editor/bin/Release/GEngineEditor/GEngineEditor.exe`, SHA-256 `7c444c93ce01b39b5c61afc434f04ce1b7a020e8f7b617649f0cad4203758abf`. Open `C:/dev/GEngine-LocalProjects/RenderingShowcase/RenderingShowcase.geproject`, choose **Scenes → Industrial Warehouse**, and inspect **World Settings → Rendering** for the historical 16× setting. A newly created Sandbox starts at 4×. Phase 36 remains open for Owner inspection. [Existing UI inspection evidence](PHASE_36_FINAL_UI_AND_DEFAULTS_REVIEW.md#popup-ownership)
