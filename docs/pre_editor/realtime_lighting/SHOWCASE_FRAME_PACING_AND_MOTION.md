# Unified Showcase · Frame pacing and camera motion

**Local Release for Owner inspection · 19 December 2026**  
[Open Showcase](../../../Open-GEngine-Showcase.cmd) · [Release manifest](../../../runtime/UnifiedShowcase/FramePacing/build.json) · [Measurement files](../../../logs/pre_editor/unified-showcase/motion/)

The [live Editor](../../../logs/pre_editor/unified-showcase/open-20261219-151200/owner.png) opened Bistro Night with [hybrid reflections active](../../../logs/pre_editor/unified-showcase/open-20261219-151200/confirmed.json). All [461,175 compared pixels](../../../logs/pre_editor/unified-showcase/open-20261219-151200/compare.json) below the viewport controls matched the prior candidate at this pose.

## Why the limiter said Inactive

The [saved display settings](../../../logs/pre_editor/unified-showcase/motion/display.txt) requested VSync and a 30 FPS cap. The engine gives actual swap intervals other than zero precedence, including adaptive VSync. On this 60 Hz display, Work Lamp ran at 59.99 FPS with interval 1 and no manual wait. The previous launcher also replaced saved preferences with Unlimited and VSync off on every launch. Both states used the same label.

The launcher now seeds display preferences once. **World Settings → Display** and profiler samples distinguish [Unlimited](../../../logs/pre_editor/unified-showcase/motion/limits/lamp_ui/display-panel.png), [Paused by VSync](../../../logs/pre_editor/unified-showcase/motion/limits/lamp_ui/vsync-panel.png), active waiting and active with no wait. Runtime information shows the last manual wait. The timer reports zero when its deadline has already passed. **Turn VSync off to use a manual cap.** The Owner's settings were preserved.

| Work Lamp test | Mean FPS | Mean manual wait |
| --- | ---: | ---: |
| [Uncapped baseline](../../../logs/pre_editor/unified-showcase/motion/baseline/lamp_0_0/summary.json) | 238.35 | 0 ms |
| [30 selected in UI](../../../logs/pre_editor/unified-showcase/motion/limits/lamp_ui/cap30-panel.png) | 30.01 | 30.99 ms |
| [60 selected in UI](../../../logs/pre_editor/unified-showcase/motion/limits/lamp_ui/cap60-panel.png) | 60.01 | 14.48 ms |

The final binary measured [30.00 FPS](../../../logs/pre_editor/unified-showcase/motion/release/lamp_30_0/summary.json) and [60.00 FPS after reopening](../../../logs/pre_editor/unified-showcase/motion/release/lamp_saved/summary.json) with the saved UI preference. An earlier restart lost foreground and was excluded.

## Uncapped camera motion

Release Editor on an RTX 3070 Laptop GPU, native 1920 × 1080 and authored 4× MSAA in all five large scenes. Work Lamp retained 16×. An instrumented Editor recorded five seconds of rotation and five seconds of mouse and keyboard navigation per scene. Poses confirm travel. Earlier rotation-only trials with missing keyboard scan codes were excluded. Actual swap interval and cap were zero. Frame times include UI and presentation.

| Scene | Rotation FPS | Navigation FPS | Combined FPS | P95 ms | P99 ms | Worst ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza](../../../logs/pre_editor/unified-showcase/motion/motion1/sponza/summary.json) | 105.17 | 114.29 | 109.70 | 10.95 | 12.02 | 12.89 |
| [Bistro Day](../../../logs/pre_editor/unified-showcase/motion/motion1/day/summary.json) | 62.15 | 83.10 | 72.63 | 22.95 | 26.31 | 28.17 |
| [Bistro Night](../../../logs/pre_editor/unified-showcase/motion/pressure/night/summary.json) | 31.37 | 32.88 | 32.11 | 35.24 | 36.25 | 37.49 |
| [Sun Temple](../../../logs/pre_editor/unified-showcase/motion/motion1/temple/summary.json) | 74.94 | 80.24 | 77.60 | 14.78 | 15.46 | 16.45 |
| [Warehouse](../../../logs/pre_editor/unified-showcase/motion/motion1/warehouse/summary.json) | 257.79 | 249.63 | 253.74 | 6.02 | 6.64 | 8.07 |

Only Night exceeded 33.33 ms in motion, on 76 of 320 intervals. The stationary café averaged 28.50 FPS. [60 FPS selected](../../../logs/pre_editor/unified-showcase/motion/pressure/night_60_0/summary.json) yielded 32.32 FPS with the limiter enabled and zero waits across 322 motion intervals. [VSync and 30 selected](../../../logs/pre_editor/unified-showcase/motion/ownerTiming/night_30_1/summary.json) yielded 32.38 FPS with the limiter paused.

The [delivery binary](../../../logs/pre_editor/unified-showcase/motion/release/night/summary.json) repeated Night at **32.22 FPS** in motion with 35.19 ms P95, 36.12 ms P99 and 36.87 ms worst. **69 of 321** intervals exceeded budget. The café hold averaged 28.58 FPS. Minimum free GPU memory was 1,141 MiB.

## Costs and corrections

- **Day.** [Masked fragment invocations](../../../logs/pre_editor/unified-showcase/motion/detail/day/costs.json) rose from 0.83 to 18.51 million between the fastest and slowest tenths of sampled masked passes. Both used the same coverage path. Masked GPU time rose from 0.82 to 13.04 ms and reached 18.30 ms on the worst timed frame.
- **Night.** [Separate GPU timestamps](../../../logs/pre_editor/unified-showcase/motion/detail/night/costs.json) put classification, refills, cached shading and precise evaluation at 6.52, 5.95, 5.66 and 6.01 ms on average. Refills rose from 0.63 to 1.41 million across the fast and slow tenths. No unplaced claims or overflow occurred. Planar selection and projection averaged 0.29 ms, reflection evaluation 1.05 ms.
- **Other scenes.** Opaque shading averaged 7.89 ms in Sponza, 11.82 in Sun Temple and 2.11 in Warehouse. Warehouse's worst frame spent 6.09 ms in presentation. CPU presentation can overlap GPU work. Across scenes, extraction averaged 0.44–3.79 ms and directional shadows at most 0.45 ms. Day varied from 180 to 726 visible items and 262 to 1,764 submitted draws. Texture and mesh upload counters, viewport generation and shadow storage stayed fixed. No resident object uploads or shader initialization coincided with scored motion.
- **Memory.** [Cold](../../../logs/pre_editor/unified-showcase/motion/baseline/night/GEngine.log) and [warm](../../../logs/pre_editor/unified-showcase/motion/motion1/night/GEngine.log) launches missed hybrid admission by 4.16 MiB and chose a larger allocation without reflections. Both were excluded. The corrected path keeps the usual 96-column stripe where it fits and processes 64 columns under pressure. This saves 16.875 MiB of scratch space with the same native targets, material samples, lighting capacity and 32 probes. [The corrected run](../../../logs/pre_editor/unified-showcase/motion/pressure/night/GEngine.log) kept reflections active and at least 1,143 MiB free. The 1,024 MiB reserve and both admission margins remain unchanged.

**Stage 3 priorities for separate authorization** include reducing masked overdraw in Day, improving lighting cache reuse and precise evaluation cost in Night, and reducing opaque shading cost in Sponza and Sun Temple. The 30 FPS floor remains open in Night. No AA options, scene settings or bake inputs changed. No publication or Phase 43 approval.
