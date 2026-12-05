# Phase 39 · Performance measurements

These measurements use the RTX 3070 Laptop 8 GiB on mains power, one ordinary Editor viewport at fixed 1920 × 1080, 4× MSAA, 16× anisotropy and High shadows. The native collector applies the same combined camera, light and caster motion for two seven-second gestures. Each stress scene retains its 32 contributing lights, six independent shadow owners and original geometry. The four pairs alternate run order. Values cover complete frame intervals in the combined-motion window. Query timings are delayed GPU elapsed intervals. Display-mode observations and clocks come from the individual runs. [Collector results and per-arm settings](../../logs/pre_editor/phase-39/comparison.json)

## Frozen workloads

Each cell reads Phase 38 → Phase 39. The preserved Phase 38 Editor uses its original shader package. Sampling stays on the historical path for these scenes.

| Lighting Stress scene | FPS | Frame P95, ms | Frame P99, ms | Scene CPU P95, ms | Scene GPU P95, ms | Board peak, MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Sponza Day | 51.12 → 52.34 | 20.66 → 20.25 | 21.20 → 20.74 | 5.36 → 6.95 | 19.34 → 18.96 | 7881 → 7867 |
| Sponza Night | 66.63 → 65.99 | 16.24 → 16.46 | 16.79 → 17.08 | 4.84 → 5.19 | 15.05 → 15.16 | 7836 → 7836 |
| Bistro Interior | 77.05 → 76.45 | 14.71 → 14.32 | 15.75 → 15.12 | 3.58 → 3.47 | 9.71 → 9.88 | 5634 → 5634 |
| Bistro Exterior | 51.65 → 51.77 | 23.47 → 21.03 | 28.79 → 28.73 | 9.50 → 8.42 | 19.00 → 19.31 | 7482 → 7482 |

| Phase 39 hardware and sampling | Frames / complete scene GPU intervals | Clock P50, MHz | Power P50, W | Temperature P50, °C | Logical GPU peak, MiB | 8 GiB minus peak board usage, MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Sponza Day | 760 / 760 | 1395 | 89.8 | 87 | 7928.3 | 325 |
| Sponza Night | 959 / 959 | 1305 | 85.6 | 87 | 7928.3 | 356 |
| Bistro Interior | 1124 / 1124 | 1470 | 89.6 | 86 | 4704.3 | 2558 |
| Bistro Exterior | 760 / 760 | 1275 | 82.3 | 87 | 6520.9 | 710 |

The sampled Phase 39 runs met all three 60 FPS / 16.67 ms P95 / 20 ms P99 objectives in Sponza Night, Bistro Interior. The remaining targets were missed in Sponza Day, Bistro Exterior. Each binary supplied one run per scene. These samples do not establish sustained qualification or resolve historical repeatability. Board readings cover the whole device. The high-water difference from 8 GiB cannot guarantee another allocation. [Original Phase 38 dispositions](PHASE_38_PUBLICATION_REVIEW_01.md)

## Cost of enabling IBL

The acceptance pair used the Bistro Interior review material assignments on a copy of the dynamic 32-light, six-shadow-owner workload. Both arms admitted the same High Studio Small 03 generation and kept the sky hidden. The enabled arm ran first. The disabled arm changed only **Enable IBL**. At the saved camera, 715,524 of 720,900 compared surface pixels changed. Median, P95 and P99 color draw counts matched at 284, 306 and 307. The four permanent stress scenes remained untouched. [Matched inputs, hardware and measurements](../../logs/pre_editor/phase-39/showcase/bistro-materials/receiver-pair.json)

| Combined camera, light and caster motion | IBL off | IBL on |
| --- | ---: | ---: |
| Frames with complete receiver intervals | 1,085 | 1,104 |
| Average FPS | 73.69 | 75.00 |
| Frame P95 / P99, ms | 15.216 / 18.161 | 14.748 / 16.050 |
| Receiver GPU P50 / P95 / P99, ms | 4.578 / 4.879 / 5.111 | 4.569 / 4.864 / 5.013 |
| Receiver CPU P95, ms | 1.190 | 1.168 |
| Scene GPU / CPU P95, ms | 10.010 / 3.760 | 9.996 / 3.560 |
| Peak device-wide usage, MiB | 5,753 | 5,753 |
| Peak environment allocation, bytes | 66,732,008 | 66,732,008 |
| Peak tracked allocations, bytes | 4,999,680,020 | 4,999,682,068 |

The dynamic receiver P95 difference was **−0.0154 ms** against the **+0.60 ms** incremental ceiling. In the stationary window it was **+0.0482 ms** (4.2516 → 4.2998 ms). Both values include surrounding color-pass work. During motion the median GPU clock was 1,440 MHz off and 1,485 MHz on, at 87 °C and 84 °C respectively. This pair supports compliance with the incremental limit at the measured settings. The negative difference is too small to establish a speedup. Both runs ended with zero live tracked GPU bytes. [Off capture](../../logs/pre_editor/phase-39/runs/ibl-ao-off/bistro-32/reference.png) · [On capture](../../logs/pre_editor/phase-39/runs/ibl-ao-on/bistro-32/reference.png)

## Earlier pair with original Bistro AO

The paired Bistro Interior workload admits Studio Small 03 at High in both runs. It keeps the sky hidden. Only the scene’s Enable IBL setting changes. The receiver number is the per-frame sum of opaque, masked and transparent color scopes with complete GPU timestamps. Percentiles are computed after summing each frame. GPU results describe elapsed drawing time and include the material work surrounding the texture samples.

| Measure | IBL off | IBL on |
| --- | ---: | ---: |
| Frames | 1033 | 1098 |
| Whole frame, P50 / P95 / P99 ms | 13.55 / 17.93 / 22.38 | 13.28 / 14.65 / 17.62 |
| Frames per second | 71.08 | 74.51 |
| Receiver GPU, P50 / P95 / P99 ms | 4.38 / 4.66 / 4.87 | 4.65 / 5.00 / 5.21 |
| Receiver CPU, P50 / P95 / P99 ms | 0.90 / 1.48 / 2.02 | 0.86 / 1.11 / 1.27 |
| Complete receiver GPU intervals | 1033 | 1098 |
| Color draw count, P50 / P95 / P99 | 280.00 / 312.00 / 312.00 | 290.00 / 312.00 / 313.00 |
| Whole scene GPU, P50 / P95 / P99 ms | 9.14 / 9.63 / 9.85 | 9.57 / 10.12 / 10.39 |
| Peak board-wide usage, MiB | 5753 | 5753 |
| Peak tracked GPU allocations, MiB | 4768.07 | 4768.07 |
| Environment allocation high-water, MiB | 63.64 | 63.64 |
| Zero live tracked bytes at exit | 0 | 0 |

This original pair produced a **+0.3461 ms** moving P95 receiver difference and a **+0.0051 ms** stationary difference across 370 and 351 stationary frames. The two saved-camera surface crops were identical. The source material AO channels suppressed the indirect result. The acceptance pair above retains the same binary and verifies a visible lighting change. Both sets of raw observations are preserved. [Original off capture](../../logs/pre_editor/phase-39/runs/ibl-off/bistro-32/reference.png) · [Original on capture](../../logs/pre_editor/phase-39/runs/ibl-on/bistro-32/reference.png)
