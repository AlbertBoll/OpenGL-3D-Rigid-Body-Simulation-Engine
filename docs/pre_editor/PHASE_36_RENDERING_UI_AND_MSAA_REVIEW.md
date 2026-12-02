# Phase 36 · Rendering controls and MSAA comparison

**Recommend 4× MSAA for fresh workspaces.** At fixed 1080p, the ordinary Editor rendered Industrial Warehouse at 161.5 FPS with 4× and 95.8 FPS with 16×. Shadow Contact reached 241.3 and 208.8 FPS respectively. The fine lamp grille still benefited visibly from 16×. The delivered Editor retains the accepted 16× default, saved settings and all five sample levels. MSAA is a scene quality setting. Any future adoption of 4× should initialize newly authored content explicitly so that opening an existing scene in a fresh workspace honors its saved or historical implicit value. [Quality screenshots for Warehouse](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/warehouse-quality.png) · [Quality screenshots for Shadow Contact](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/contact-quality.png)

## Editor delivery

**World Settings → Rendering** now groups **Anti-Aliasing**, **Texture Quality** and **Render Resolution**. Single View edits its own resolution. With multiple views, **Target Viewport** follows the active scene view or can be pinned to a numbered view. The effective dimensions come from that view’s allocated color target. Match, all six scales, all four fixed presets and explicit Custom Apply use the existing workspace preferences and allocation checks. [Editor UX contract](EDITOR_UX_DESIGN_CONTRACT.md) · [Single View](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/workspace/single.png) · [Fixed presets](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/workspace/fixed-presets.png) · [Target selector](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/workspace/targets.png)

The ordinary Editor retained Viewport 2 as active while a pinned Viewport 1 changed to custom 960 × 960. Viewport 2’s 75% scale produced 517 × 451. Both settings survived an Editor restart. Closing the pinned view returned the controls to the surviving view, and both processes exited with the original Warehouse scene hash. [Pinned custom resolution](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/workspace/pinned-custom.png) · [Reopened workspace](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/reopen/restored.png) · [After closing the target](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/reopen/closed-target.png)

## Measured cost and image quality

Both sweeps used the saved scene camera, a 1920 × 1080 display rectangle, High shadows, 16× anisotropy, VSync off and unlimited FPS. Each of the eight distinct settings per scene had one 7.2-second settled, unselected interval and a separate selected screenshot. The two comparisons share the 1080p/4× observation. All requested configurations allocated on this device. The Editor validates attachment dimensions and sample counts against OpenGL and reports mismatches in World Settings. [Actual settings for every run](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/settings-readback.png) · [OpenGL attachment checks](../../GEngine/src/Core/FrameBuffer.cpp)

Timings are milliseconds. CPU sums instrumented scene-pass submission and Editor UI, excluding presentation. Scene GPU sums available scene-pass timestamps per frame, including resolve. Resolve measures the existing pass on the GPU timeline. Off uses a single-sample target and skips the color blit. VRAM is median **whole-board** usage. The raw results give per-pass percentiles, present waits, sample coverage and logical viewport attachment bytes. [Measurements](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/comparison.json) · [Resolve implementation](../../GEngine/src/Core/RenderTarget.cpp)

### Industrial Warehouse

| Render size | MSAA | FPS | Frame P95 / P99 | CPU P95 | Scene GPU P95 | Opaque GPU P95 | Resolve GPU P95 | VRAM MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1920 × 1080 | Off | 158.1 | 10.80 / 12.08 | 2.365 | 2.237 | 2.230 | 0.002 | 1917 |
| 1920 × 1080 | 2× | 165.2 | 10.09 / 10.19 | 1.137 | 2.831 | 2.772 | 0.054 | 1943 |
| 1920 × 1080 | 4× | 161.5 | 10.10 / 10.24 | 0.991 | 3.131 | 3.067 | 0.059 | 1973 |
| 1920 × 1080 | 8× | 153.8 | 12.03 / 12.07 | 1.440 | 3.506 | 3.416 | 0.082 | 2036 |
| 1920 × 1080 | 16× | 95.8 | 19.95 / 20.11 | 1.403 | 8.260 | 8.131 | 0.122 | 2150 |
| 1280 × 720 | 4× | 198.6 | 8.08 / 10.01 | 1.188 | 1.915 | 1.874 | 0.036 | 1915 |
| 2560 × 1440 | 4× | 135.0 | 12.10 / 13.99 | 1.150 | 4.443 | 4.354 | 0.086 | 2057 |
| 3840 × 2160 | 4× | 90.9 | 20.06 / 22.03 | 1.858 | 8.718 | 8.555 | 0.163 | 2282 |

All stationary settings submitted 264 opaque items in 70 draws. The cart shadow retained its shape and the partially occluded selected container retained its visible yellow edge. MSAA softened stair steps. Higher render resolution also recovered corrugated-roof detail and made the outline finer on the same display area. [Warehouse crops at 2× magnification](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/warehouse-quality.png) · [Original 1080p/4× selected capture](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/warehouse-1080-4/selected.png)

### Shadow Contact

| Render size | MSAA | FPS | Frame P95 / P99 | CPU P95 | Scene GPU P95 | Opaque GPU P95 | Resolve GPU P95 | VRAM MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1920 × 1080 | Off | 215.7 | 8.08 / 8.33 | 1.296 | 1.198 | 0.887 | 0.002 | 2531 |
| 1920 × 1080 | 2× | 240.3 | 8.03 / 8.08 | 1.219 | 1.220 | 0.875 | 0.334 | 2556 |
| 1920 × 1080 | 4× | 241.3 | 8.02 / 8.08 | 1.180 | 1.251 | 0.875 | 0.358 | 2586 |
| 1920 × 1080 | 8× | 240.5 | 8.05 / 8.16 | 1.216 | 1.397 | 1.297 | 0.072 | 2650 |
| 1920 × 1080 | 16× | 208.8 | 8.09 / 10.02 | 1.508 | 2.694 | 2.541 | 0.116 | 2778 |
| 1280 × 720 | 4× | 248.9 | 8.01 / 8.07 | 0.990 | 0.798 | 0.714 | 0.110 | 2529 |
| 2560 × 1440 | 4× | 221.6 | 8.08 / 10.03 | 1.893 | 1.586 | 1.491 | 0.077 | 2671 |
| 3840 × 2160 | 4× | 215.3 | 8.08 / 8.34 | 1.459 | 2.648 | 2.474 | 0.140 | 2881 |

All settings submitted 28 opaque items in 19 draws. At 4× the lamp handle and selected receiver perimeter were distinguishable. At 16× the grille pattern was more regular. At 720p much of the perforation detail disappeared. The cast shadow stayed in place across settings, with the largest visible edge differences where the fine grid crossed the shadow. No settled frame in either scene regenerated a shadow map. Each selected screenshot interval used one outline composite draw per rendered frame. [Shadow Contact crops at 2× magnification](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/contact-quality.png) · [Original 1080p/16× selected capture](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/contact-1080-16/selected.png) · [Matched crop pixel differences](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/image-quality.json)

At 1080p the Editor’s logical color, depth, resolve and picking attachment budget was 87.0 MiB at 4× and 276.9 MiB at 16×. The RTX 3070 Laptop GPU had 8 GiB and driver 610.88. Both connected displays ran at 60 Hz. Board medians across configurations ranged from 1365–1785 MHz, 81–90 W and 65–87 °C. FPS measures Editor throughput. Frame tails use consecutive observed presents, covering 97–100% of Warehouse and 65–99% of Shadow Contact intervals. Power, clock and desktop presentation variation limit fine distinctions, especially between 2× and 4×. The 4K captures show a 4K render displayed in the same 1080p rectangle. [Board and interval evidence](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/comparison.json)

## Original 16× performance reference

The entry and delivery Editors also ran the original **1451 × 674 Match Viewport, High shadows, 16× MSAA and 16× AF** Warehouse workload. Stationary FPS was 136.86 → 138.03, opaque GPU P95 was 4.423 → 4.474 ms, and frame P95/P99 was 14.02/14.06 → 12.12/13.99 ms. In motion, FPS was 134.38 → 132.78, opaque GPU P95 was 4.850 → 4.889 ms, and frame P95/P99 was 14.03/16.04 → 14.03/14.49 ms. Draw distributions matched and all 865,480 compared stationary scene pixels were identical. This single pair supports the UI change at the original quality setting. Cold first submission, first presentation, four-owner PCF CPU tails and whole-frame parity remain open. Historical strict single-view and OD-11 findings remain **INCONCLUSIVE**. Formal performance qualification remains **SUSPENDED**. [Original-quality comparison](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/default-comparison.json) · [Retained receiver dispositions](PHASE_36_FINAL_RECEIVER_REVIEW.md)

## Build and Owner inspection

The ordinary Release and Debug x64 GEngineEditor targets built with zero errors and zero actionable first-party warnings. Release reported zero warnings. Debug reported 290 existing C4996/STL4043 warnings from the bundled spdlog/fmt dependency. Changes in this delivery are confined to the Editor host, its header, the viewport control and the UX contract. [Release log](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/release-editor.log) · [Debug log](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/debug-editor.log) · [Source and binary identities](../../logs/pre_editor/phase-36/rendering-ui-msaa-01/delivery.json)

Launch `C:/dev/GEngine-pre-editor/bin/Release/GEngineEditor/GEngineEditor.exe` and open `C:/dev/GEngine-LocalProjects/RenderingShowcase/RenderingShowcase.geproject`. In **View → Viewport Layout → Two Views**, pin one target under **World Settings → Rendering** and change its resolution. For the quality comparison, open **Shadow Contact**, set **Fixed 1920 × 1080**, and compare the lamp grille and receiver edge at 4× and 16×. In **Industrial Warehouse**, compare the roof and container edges from the saved camera. MSAA edits are scene settings and support Undo.

Release SHA-256 is `23f22aa1121d2a3a2f1e7c371130900fbc8efda89c68684556a2edcf4e55b39f`. Phase 36 remains open for Owner review.
