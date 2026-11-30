# Phase 33A final performance baseline

The starting Release is PerformanceOpt, SHA-256 `5ccf11a3b81c5b94c17bde9141162b95c2643e45c7bbd5c41f25103074d36e14`. The prior campaign measured 871 ms to the first visible Arena before asynchronous opening, then 1,352 ms after introducing it. This campaign paired the delivered asynchronous implementation with the final refinement on the same current display. [Previous measurements](PHASE_33A_PERFORMANCE_OPTIMIZATION_REVIEW.md) · [Starting package](../../../logs/pre_editor/phase-33/performance-optimization/owner-delivery.json)

## Gallery opening and switching

Both runs used Release x64, the same private project inputs, fresh Editor processes, isolated copies of the project and preferences, a maximized 2560×1360 client, 16× scene MSAA and High shadows. Windows reported one 2560×1440 display at 165 Hz. The RTX 3070 Laptop GPU ran on AC. VSync was off with a manual 165 FPS cap for these traces. The OS file cache was left in its normal state. Time to first visible scene ends at the first observed exported opaque frame. Engine frame intervals and owner-update times use the steady clock. [Control run](../../../logs/pre_editor/phase-33/performance-closure/control-switch.json) · [Candidate run](../../../logs/pre_editor/phase-33/performance-closure/candidate-switch.json)

| Elapsed time | PerformanceOpt | Final source |
| --- | ---: | ---: |
| Fresh Gallery process to first visible scene | 4,168 ms | 3,501 ms |
| Cold open request to first visible Gallery | 3,392 ms | 2,738 ms |
| Cold maximum owner update | 137.99 ms | 114.52 ms |
| Cold frame P50 / P95 / P99 / max through first scene + 0.5 s | 6.00 / 7.23 / 89.55 / 315.69 ms | 6.00 / 8.18 / 95.98 / 245.90 ms |
| Cold frames over 16.67 / 33.33 ms | 7 / 6 | 10 / 5 |
| Arena request to atomic session replacement | 1,349 ms | 1,131 ms |
| Arena request to first visible scene | 1,394.71 ms | 1,177.37 ms |
| Arena maximum owner update | 13.49 ms | 15.97 ms |
| Arena frame P50 / P95 / P99 / max through first scene + 0.5 s | 6.00 / 7.00 / 13.83 / 43.73 ms | 6.00 / 7.00 / 13.39 / 44.16 ms |
| Arena frames over 16.67 / 33.33 ms | 1 / 1 | 2 / 1 |

### Throughput inside the Arena switch

| Substage or resource | PerformanceOpt | Final source |
| --- | ---: | ---: |
| Worker jobs / peak waiting in the queue | 42 / 1 | 42 / 1 |
| Time queued before execution, all jobs | 1.06 ms | 0.80 ms |
| Preparation on the worker, elapsed / share of opening interval | 711.52 ms / 52.7% | 700.92 ms / 61.9% |
| Completed job to owner observation, cumulative | 151.59 ms | 133.51 ms |
| Image ready to first owner upload, P50 / P95 | 3.80 / 5.15 ms | 3.20 / 4.49 ms |
| Image ready to completed upload, P95 | 21.56 ms | 9.23 ms |
| Model ready to first mesh admission, median including texture preparation | 104 ms | 80 ms |
| Opening updates / updates containing uploads | 219 / 63 | 184 / 45 |
| Source payload uploaded | 126,187,616 B | 126,187,616 B |
| Average payload per active upload frame / nominal 4 MiB slice | 1.91 MiB / 48% | 2.67 MiB / 67% |
| Maximum upload operations in one update | 1 | 4 |
| Aggregate owner upload calls / maximum active-frame total | 96.95 / 3.64 ms | 100.49 / 4.48 ms |
| Final viewport admission | 13.41 ms | 10.23 ms |
| Atomic replacement including former session destruction / recent-project write | 6.71 / 0.79 ms | 6.19 / 0.87 ms |

The 42 requests covered four models, 37 images and one installed catalogue. The 37 image timings pair actual worker completion with the owner upload for that binding. The worker never accumulated a second waiting request. Both builds admitted the same indivisible 4,547,816-byte mesh. A single such mesh can exceed the 4 MiB row-upload budget. GL call time includes driver waits. An individual driver call can exceed the 2 ms scheduling slice. Nested spans overlap. [Queue and owner events before](../../../logs/pre_editor/phase-33/performance-closure/control-switch/closure-events.csv) · [Queue and owner events after](../../../logs/pre_editor/phase-33/performance-closure/candidate-switch/closure-events.csv) · [Reduction method](../../../logs/pre_editor/phase-33/performance-closure/results.py)

### Cold first use

The control allocated and first rendered to 3,481,600 pixels, then briefly resized to 2,741,064 pixels before the 1,040,656-pixel Gallery work area settled. The final first real scene target was the 1544×674 dock area. Logical attachment admission, completeness probes and first use of 16× MSAA remained active. Total measured target-reconfiguration time before publication was 6.5 / 4.8 ms, including cheap unchanged-size calls. The first directional shadow allocation cost 16.47 / 15.73 ms. [Target and allocation trace](../../../logs/pre_editor/phase-33/performance-closure/candidate-switch/optimization-timing.csv) · [Original target areas](../../../logs/pre_editor/phase-33/performance-closure/control-switch/closure-events.csv)

The control spent 57.6 ms constructing the submission and 117.9 ms preparing both selection variants. The final candidate distributed the required programs across owner updates while the worker prepared scene data. Submission preparation took 78.9 ms total with a 31.4 ms maximum step. Selection preparation took 84.3 ms total with a 20.2 ms maximum step. The final check of the two linked selection variants took less than 0.1 ms. [First-use stage spans](../../../logs/pre_editor/phase-33/performance-closure/candidate-switch/closure-events.csv)

The first real scene submission still cost 247.8 / 241.5 ms. The control’s first opaque pass measured 213.1 ms on the owner and 2.01 ms between GPU timestamps. A focused candidate trace measured two material-program preparations totaling 177.7 ms, including a 101.8 ms preparation. The slowest shader link was 95.3 ms. During the first scene submission the mesh-draw wrapper accumulated 212.0 ms. The 90 indexed draw API calls themselves accumulated less than 0.1 ms in that trace. Timing does not distinguish driver-internal specialization from synchronization after issue. [Control pass CPU and GPU records](../../../logs/pre_editor/phase-33/performance-closure/control-switch/passes-1.csv) · [Focused cold trace](../../../logs/pre_editor/phase-33/performance-closure/recovery/closure-events.csv)

## Uncapped comparison

The shipping executables ran in A–B–B–A order, with seven settled seconds per process. A is the accepted FinalAssetImport binary and B is the delivered PerformanceOpt binary. These are the versions relevant to the earlier 256.28 versus 240.08 FPS observation. All four used the same client, input scene, preferences, 165 Hz display, actual uncapped setting and public assets. FPS uses the full frame-ID span. Interval percentiles use consecutive observed native export completions. Clock and power figures are settled medians from one-second board samples.

| Run | FPS | P50 / P95 / P99 / max, ms | Consecutive coverage | GPU MHz / W | Scene GPU P95, ms |
| --- | ---: | --- | ---: | --- | ---: |
| A1 | 270.25 | 3.99 / 6.06 / 6.39 / 8.12 | 96.7% | 1,785 / 79.10 | 0.88 |
| B1 | 269.48 | 3.99 / 6.05 / 6.34 / 8.08 | 97.6% | 1,785 / 80.54 | 0.89 |
| B2 | 259.59 | 3.99 / 6.07 / 7.69 / 8.20 | 98.6% | 1,740 / 79.67 | 1.13 |
| A2 | 210.57 | 4.09 / 6.35 / 8.08 / 9.96 | 100% | 1,785 / 75.49 | 2.69 |

The first pair differed by 0.3%. The second pair reversed the ranking. Every observed settled interval stayed below 33.33 ms. The cause of the slower A2 run remains unresolved. The native profiler export measures application progress through presentation. Physical scanout is outside its scope. [A1](../../../logs/pre_editor/phase-33/performance-closure/ab1-accepted.json) · [B1](../../../logs/pre_editor/phase-33/performance-closure/ab2-control.json) · [B2](../../../logs/pre_editor/phase-33/performance-closure/ab3-control.json) · [A2](../../../logs/pre_editor/phase-33/performance-closure/ab4-accepted.json)

## Shipping executable confirmation

The two installed Release executables ran the same Gallery → material preview → Gallery → Arena interaction with manual 165 FPS on the same 165 Hz display. The engine's ordinary pass export provided timing without additional source instrumentation. A fresh launch reached its first visible Gallery frame in **4,303 / 3,889 ms** for PerformanceOpt and FinalPerf. From the last exported Gallery opaque frame to the first Arena opaque frame, elapsed time fell from **1,405.16 to 1,188.86 ms**, a **216.30 ms** reduction. The worst observed interval over the switch interaction was **42.07 / 44.03 ms**, with **99.7% / 100%** consecutive-frame coverage. This interval includes the interaction before the switch. The request-based timings above come from the paired source traces. [PerformanceOpt shipping run](../../../logs/pre_editor/phase-33/performance-closure/control-shipping.json) · [Final shipping run](../../../logs/pre_editor/phase-33/performance-closure/owner-switch.json)

| Executable and settled workload | FPS | P50 / P95 / P99 / max, ms | Consecutive intervals / coverage | Median GPU MHz / W |
| --- | ---: | --- | ---: | ---: |
| PerformanceOpt · Gallery · manual 165 | 163.78 | 6.00 / 8.02 / 8.20 / 10.16 | 1,145 / 100% | 1,785 / 63.63 |
| FinalPerf · Gallery · manual 165 | 164.30 | 6.00 / 7.99 / 8.05 / 15.98 | 1,148 / 100% | 1,785 / 66.73 |
| FinalPerf · Gallery · uncapped | 271.79 | 3.99 / 6.04 / 6.11 / 8.10 | 1,862 / 97.9% | 1,740 / 82.35 |
| FinalPerf · three-light scene · VSync | 164.97 | 6.00 / 7.94 / 8.01 / 8.17 | 1,154 / 100% | 1,770 / 60.25 |

Every observed settled interval in these four runs stayed below 33.33 ms. The uncapped final Gallery pass timings summed to 0.89 ms at GPU P95. The three-light scene used its saved 4× MSAA and High quality. Its first rendered frame issued five shadow draws each for Directional, Point and Spot. The Editor displayed **Plane** for a single selection, then **8 entities selected** for the group, and completed selection compositing in both interaction windows. The unselected viewport crop matched the prior delivery at all 652,700 pixels. Windows exposed only the internal display during this campaign. [Uncapped frame and power data](../../../logs/pre_editor/phase-33/performance-closure/owner-free.json) · [Three-light and selection data](../../../logs/pre_editor/phase-33/performance-closure/owner-lights.json) · [Shadow passes](../../../logs/pre_editor/phase-33/performance-closure/owner-lights/passes-1.csv) · [Image comparison](../../../logs/pre_editor/phase-33/performance-closure/pixels-owner-lights.json)

The final executable SHA-256 is `6f172bc4668f0a6becdda7ad83860364ba47708bcaee9179bbf4cbc0fa9c793f`. The exact installed executable supplied all three FinalPerf rows. [Installed package manifest](../../../logs/pre_editor/phase-33/performance-closure/delivery.json)
