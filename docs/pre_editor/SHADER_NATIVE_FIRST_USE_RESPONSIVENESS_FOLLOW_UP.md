# Native shader first use | Owner follow-up

**15 December 2026 · OpenGL · Manual review pending**

**The responsiveness requirement remains open.** Keep the [ordinary Release x64 candidate](../../logs/pre_editor/shader-infrastructure/release.zip) unchanged. Real-draw warm-up left **577–705 ms** scene gaps. A separate UI process handled input throughout native preparation, but scene commands still depend on the blocked renderer. Both experiments stayed outside production.

[Original review](SHADER_INFRASTRUCTURE_COMPLETION_OWNER_REVIEW.md) · [Source archive](../../logs/pre_editor/shader-infrastructure/release-source.zip) · [Candidate identities](../../logs/pre_editor/shader-infrastructure/closure.json) · [Follow-up evidence](../../logs/pre_editor/shader-native-presentation/evidence.json)

## What blocked presentation

The [ordinary edit](../../logs/pre_editor/shader-infrastructure/release/measurements.json) had 461, 517 and 470 ms gaps. The [event loop](../../GEngine/src/Core/BaseApp.cpp) polls input on the thread that runs [ImGui and presentation](../../GEngine/src/Renderer/FrameScheduler.cpp). Deferring activation until idle still delays new input during a driver call.

- Reused controls showed [495 ms with an active consumer](../../logs/pre_editor/shader-infrastructure/overlap2.json), [16 ms with an unused consumer](../../logs/pre_editor/shader-infrastructure/overlap4.json) and [461 ms at swap](../../logs/pre_editor/shader-infrastructure/swap1.json) without a presentation-thread finish.
- A [packed-program control](../../logs/pre_editor/shader-native-presentation/independent1.json) placed the presenter in a **nonsharing WGL context in the same process** as the active consumer and importer. The [probe](../../logs/pre_editor/shader-native-presentation/independent.py) verified object visibility. A triangle submitted in 0.004 ms, then swap took **547.13 ms** during 555.70 ms of first use. Another swap spanned worker startup for 202 ms.
- Windows lists [Radeon and NVIDIA adapters](../../logs/pre_editor/shader-native-presentation/displays.json). Fresh contexts on [display 0](../../logs/pre_editor/shader-native-presentation/view1/control/inspect0.log) and [display 1](../../logs/pre_editor/shader-native-presentation/view1/control/inspect1.log) used the RTX 3070 Laptop GPU, OpenGL 4.6, NVIDIA 610.88. Neither WGL GPU enumeration entry point was exposed. **Driver specificity remains unknown.** No second compatible renderer was available without changing the approved configuration.

## Real-draw warm-up during Sponza loading

The earlier [producer](../../logs/pre_editor/shader-infrastructure/overlap.py) drew zero vertices and left [488 ms](../../logs/pre_editor/shader-infrastructure/overlap3.json) of consumer work. The [three-vertex test](../../logs/pre_editor/shader-infrastructure/realize.py) used zeroed positions on a 1×1 target. Neither established fragment coverage.

A [private Release host](../../logs/pre_editor/shader-native-presentation/warm.cpp) extended loading after the first real viewport draw. Each case packed one fresh tint of the same opaque lightmapped recipe, with isolated compilation, zero cache hits, verified reflection and one cache write. The shared WGL worker and the actual consumer each replayed the draw on a matching offscreen target. After warm-up, each trial drew on the real target. The probe restored attachments and redrew the original before presentation. No trial shader was published.

[Recorded draw state](../../logs/pre_editor/shader-native-presentation/study2/study.log) included 16,920 indices, five attributes at 56-byte stride, 1920×1080 RGBA16F and D24S8 at 4× MSAA, LESS with depth writes, back-face culling and no blending. The worker used local VAO/FBO objects, the mesh and sampled resources, 99 uniform values, 23 sampler assignments and seven copied buffer ranges. Both replays and all three first uses matched the reference at **192,542 passing samples and 54,679 fragment invocations**.

[All timings in ms](../../logs/pre_editor/shader-native-presentation/study2/measured.json). Each row is one observation. Gaps include intervals crossing stage boundaries.

| Method | Request to import and validation | Warm-up | Next use | Warm-up start to present | Request to present / retire | Max scene gap | Max UI gap |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Zero vertices](../../GEngine/src/Renderer/ShaderGeneration.h) | 2,749.9 | 547.6 | 7.9 | 560.8 | 3,310.8 / 3,311.6 | 563.3 | 18.6 |
| Worker draw | 2,657.0 | 691.6 | 8.8 | 709.0 | 3,366.2 / 3,367.1 | 705.4 | 18.8 |
| Consumer draw | 2,507.7 | 557.2 | 4.6 | 568.3 | 3,095.0 / 3,095.6 | 576.7 | 19.5 |

Next use includes setup and waiting for coverage queries. Present marks return from that loading frame. **The consumer trial’s shorter total came from faster compilation and import.** From warm-up through presentation it took 568 ms versus 561 ms for zero vertices. One-time capture added 50 ms including the reference draw and 111.6 MB of managed storage. The [presenter](../../logs/pre_editor/shader-native-presentation/study2/presentation.csv) handled 6, 7 and 6 actions during warm-up. Scene observation lag reached 646 ms. The loading probe could still show the previous phase while the owner thread was blocked. [All 28 viewport captures](../../logs/pre_editor/shader-native-presentation/study2/captures.json) matched.

## What stayed interactive

In a [fresh nine-program reload](../../logs/pre_editor/shader-native-presentation/split1/GEngine.log), a [separate SDL/ImGui presenter](../../logs/pre_editor/shader-native-presentation/presenter.cpp) consumed [completed images and real task snapshots](../../logs/pre_editor/shader-native-presentation/Reader.h). Synthetic F9 events targeted that window and toggled details throughout activation. The scene process sampled the input sequence for timing only.

- [During 1.79 s of native preparation through publication](../../logs/pre_editor/shader-native-presentation/split1/measurements.json), the scene loop paused for 523, 621 and 581 ms. The UI returned from 107 swaps, with a 17.0 ms P95 interval and 19.9 ms maximum. All 18 actions reached ImGui within 18.5 ms and swap return within 32.4 ms. Physical input and scanout were unmeasured.
- The [old viewport](../../logs/pre_editor/shader-native-presentation/split1/update11.png) stayed identical across 26 captures while [controls changed](../../logs/pre_editor/shader-native-presentation/split1/update12.png) and preparation advanced from 0 to 2 of 3. Status held the last confirmed count during each block. Two swaps showed the published status with the old image still labeled G0. The [new image](../../logs/pre_editor/shader-native-presentation/split1/published.png) followed publication by 77.6 ms. Both full-resolution [transfers](../../logs/pre_editor/shader-native-presentation/split1/images.csv) verified byte-for-byte.
- Across the 11.16 s reload, 117 actions reached swap within 67 ms. One [UI interval](../../logs/pre_editor/shader-native-presentation/split1/presentation.csv) reached 102 ms before native preparation. Scene observation lagged by up to **570 ms**. Cold presenter startup also had 1.64 s and 6.22 s gaps across the two runs. Synchronous image replacement produced 42 and 74 ms gaps. Per-frame transfer remains unproven.

**Recommendation.** Keep the existing shader transaction and cache. For a future prototype, give a UI process ownership of input, ImGui and presentation. Keep scene GL resources in the renderer. Use a bounded queue for asynchronous frame delivery. Validate scene, extent and generation before display. Report worker progress independently of blocked frames. Retain the last completed image and label pending picks, edits and cancellations until acknowledged. Validate cold startup, transfer cost and interactive scene commands before considering a production change.

Both [reload](../../logs/pre_editor/shader-native-presentation/split1/gpu-memory.csv) and [warm-up](../../logs/pre_editor/shader-native-presentation/study2/gpu-memory.csv) runs exited cleanly with zero refusals and zero live managed bytes. The ledger excludes presenter and driver allocations. The original [integrity check](../../logs/pre_editor/shader-infrastructure/closure.py) verified the package, installed binaries, sources and previous evidence. No waiver, approval or publication occurred.
