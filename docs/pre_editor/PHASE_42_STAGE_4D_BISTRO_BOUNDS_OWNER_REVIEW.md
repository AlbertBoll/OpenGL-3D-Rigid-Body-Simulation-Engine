# Bistro bar and floor correction

**Owner visual and temporal acceptance is pending.** The Bistro candidate improves all four measured regions. Its parked P99 exceeds two relative allowances and needs a separate disposition. The published baseline is `fd016bd590b9cc5af80cfd8c3e8a61e2033eb190`. [Comparison plate](stage_4d/bistro_bounds/bistro-comparison.png) · [Candidate timing](stage_4d/bistro_bounds/cost.json)

The Owner accepted the Stage 4D Sponza parked P95 exception against fixed Stage 3A. The original measurement was 8.3636 → 8.9007 ms, an increase of 0.5371 ms against a 0.4182 ms allowance. The exception covers that 0.119 ms excess on that visit only. The original Stage 4D record retains the measured miss. [Stage 4D findings](PHASE_42_STAGE_4D_OWNER_REVIEW.md) · [Original cost data](stage_4d/cost.json)

The review copy extends the dining-room probe's maximum X from 3.052 to 7.25 m and its minimum Z from −4.430 to −6.15 m. The retained surface samples put the bowl and bucket near X = 6.5 m and the far floor near X = 3.3 m. Extending the two faces reaches all three with the existing box projection, 0.5 m fade and measured room panorama. Those two numbers are the entire scene-file diff. Open the review copy with the published Stage 4C integrated Release Editor. [Inspect Bistro](<stage_4d/bistro_bounds/Inspect Bistro.cmd>) · [Recreate the project](stage_4d/bistro_bounds/prepare.py)

## Matched reference and motion

All 2,647 Bistro reference inputs matched. The retained six-bounce EXR and display PNG matched their Stage 4D hashes. The published Editor rendered the same camera at fixed 0 EV, PBR Neutral and sRGB. All three edge checks found zero offset on the 768 × 432 comparison grid. The table gives mean absolute RGB error in 8-bit display codes. [Matched views and close-ups](stage_4d/bistro_bounds/bistro-comparison.png) · [Measurements and image identities](stage_4d/bistro_bounds/images.json)

| Saved-camera region | Published bounds | Extended bounds, specular only | Extended bounds, specular and diffuse |
|---|---:|---:|---:|
| Bar bowl | 50.08 | 30.68 | 30.31 |
| Ice bucket | 35.81 | 20.59 | 18.88 |
| Far left floor | 44.56 | 33.38 | 6.51 |
| Near floor | 9.54 | 36.05 | 6.20 |
| Whole comparison crop | 18.56 | 18.22 | 8.56 |

Room reflections replace the dark studio bands on both metal objects. The bowl still has a flatter centre and a weaker foot highlight than Cycles. Diffuse light carries the warm floor through to the bar. The revised coverage is also visible at the retained +0.75 m camera translation and through the 17.97 s foreground turn. A cooler patch persists at the left doorway. The clip contains 65 samples and supports gross motion inspection. Fine shimmer and physical scanout remain open. [Camera motion](stage_4d/bistro_bounds/bistro-motion.webp) · [Published translated view](../../logs/pre_editor/phase-42/stage-4c/integrated-01/focus-recovery/views/bistro-on-1-editor.png) · [Candidate translated view](../../logs/pre_editor/phase-42/stage-4d-bistro/views/combined-1/combined-1-editor.png)

The wider box increases the number of saved-camera samples that receive over 10% local weight despite an obstructed line to the capture, from **3 to 82** on the retained four-pixel sampling grid. Across those 82 samples the error falls from 20.44 to 12.79, but 16 individual samples worsen. This visibility tradeoff and the remaining highlight error belong to the visual decision. [Visibility measurements](stage_4d/bistro_bounds/images.json) · [Original geometry and sightlines](../../logs/pre_editor/phase-42/stage-4c/bistro-geometry/geometry.npz)

## Incremental cost

One foreground Release visit measured the authored Bistro on the LG display and RTX 3070 Laptop at fixed 1920 × 1080, 4× MSAA, 16× AF and High shadows. Both windows used the retained warm-up and 2,000 consecutive submission intervals. The executable, 12 DLLs, 39 shaders, settings and cache seed matched the published setup. A preparation attempt hit the Windows path limit before Editor launch. The measured visit used a shorter scratch path. [Session and draw settings](../../logs/pre_editor/phase-42/stage-4d-bistro/cost/bistro-on-02/session.json) · [Timing comparisons](stage_4d/bistro_bounds/cost.json)

| Bistro workload | Published FPS / P95 / P99 ms | Candidate FPS / P95 / P99 ms | Relative result |
|---|---:|---:|---|
| Parked | 118.76 / 9.609 / 10.385 | 124.32 / 9.187 / 11.637 | P99 exceeds predecessor and probe-off allowances |
| Moving | 126.82 / 9.131 / 10.300 | 135.76 / 8.601 / 9.896 | Pass against predecessor, probe-off and fixed 3A |

Both states pass ≥60 FPS, P95 ≤16.67 ms and P99 ≤20 ms and pass against fixed 3A. Against the immediate predecessor, parked P99 rose 1.2518 ms with 0.5193 ms allowed, **0.7325 ms over**. Against probe-off it rose 0.7228 ms with 0.5457 ms allowed, **0.1771 ms over**. Parked FPS and P95 pass both comparisons. These observations establish the two misses for this visit. They do not establish their cause or repeatability. [Original controls](stage_4d/cost.json) · [Candidate windows](../../logs/pre_editor/phase-42/stage-4d-bistro/cost/bistro-on-02/validated-submissions.json)

At the translated pose, delayed scene GPU queries moved from 2.608 / 2.642 ms median / P95 across 427 frames to 2.666 / 2.714 ms across 426. First presentation was 36.64 s versus 37.72 s in the retained visit. Peak board use rose from 3,342 to 3,356 MiB. Peak process-local allocation differed by less than 0.2 MiB, and the engine charged the same 2,737,606,164 bytes at presentation. The Editor and WDDM observer closed normally. [GPU, opening and memory records](stage_4d/bistro_bounds/cost.json)

The historical 4B/4C Bistro exceptions retain their checkpoint scope. Frozen stress-scene results, extended Bistro Exterior P99, cold-open and revisit tails, switch recovery, residency headroom, dirty-shadow budgets, physical scanout, PERF65-04, D0, OD-11 and Milestone D exit retain their existing dispositions. [Published residuals](PHASE_42_STAGE_4D_OWNER_REVIEW.md#motion-and-cost) · [Performance register](PERFORMANCE_RESIDUALS.md)

## Next separate task

Official-style daylight authoring for Sponza and Bistro follows this review as a separate showcase task. Use the sunlit paving and shaded vaults in Intel's Sponza and the bright street and shaded terrace in ORCA's Bistro to judge the lighting hierarchy, architectural volume and depth from foreground to background. The accepted matched rigs remain the comparison baselines. XeGTAO, SSR, dynamic GI and tessellation stay deferred until a named visible defect demonstrates a need. Phase 43 requalification awaits a separate Owner decision. [Daylight references](stage_4d/reference-index.json) · [Controlling roadmap](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md)

The handoff retains the editable Bistro, full-resolution captures, motion clip and original timing traces. The project comparison covered 2,654 files, and all four frozen stress descriptors and scenes matched their recorded identities. Cleanup removed the private capture and timing projects, profiles, derived caches and QA previews. [Delivery and cleanup](../../logs/pre_editor/phase-42/stage-4d-bistro/delivery.json)
