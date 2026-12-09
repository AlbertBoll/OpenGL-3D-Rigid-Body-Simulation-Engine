# Stage 4C qualification decision

**Owner manual inspection passed. Publication is held for an Owner disposition on authored Bistro frame-time tails.** The integrated ordinary Release x64 executable is `16e4c21a00a438d6da365678f7cd57b179c9b0990934ae54712c46bf55e0d62a`. The eight working source identities, installed receiver and retained visual evidence matched the inspection handoff. Stage 4B remains the published checkpoint at `a2387b7260f14677e27761e6c67971c1a4d0da07`. [Integrated inspection](PHASE_42_STAGE_4C_INTEGRATED_OWNER_INSPECTION.md) · [Qualification data](../../logs/pre_editor/phase-42/stage-4c/qualification-01/qualification.json)

## Affected workload results

Each entry uses 2,000 consecutive foreground Editor submission intervals following 120 warm submissions, with zero reported trace loss. The private projects preserved the authored entities, lights, camera and view settings outside the local probe. The LG display, 1600 × 960 client, fixed physical 1920 × 1080 render target, 4× MSAA, 16× AF and High shadows match the retained protocol. The Sponza controls use global lighting. The two retained Bistro Stage 4B visits have the accepted box-projected specular probe enabled. Stage 4C adds local diffuse. The fixed Stage 3A Bistro control uses global lighting. The frozen stress scenes retain their prior evidence. [Collector](../../logs/pre_editor/phase-42/stage-4c/qualification-01/visit.py) · [Reduction](../../logs/pre_editor/phase-42/stage-4c/qualification-01/assess.py)

| Authored workload | Parked FPS | P95 / P99 ms | Moving FPS | P95 / P99 ms | First presentation, s | Peak board, MiB |
|---|---:|---:|---:|---:|---:|---:|
| Sponza Stage 3A | 133.34 | 8.36 / 8.93 | 121.87 | 10.13 / 10.91 | 53.24 | 6,809 |
| Sponza Stage 4B | 131.27 | 8.91 / 9.33 | 130.55 | 8.92 / 9.29 | 54.94 | 6,807 |
| Sponza Stage 4C | 129.98 | 8.74 / 9.16 | 125.31 | 9.23 / 9.59 | 61.49 | 6,814 |
| Bistro Stage 3A, retained | 122.93 | 9.39 / 12.23 | 126.56 | 9.06 / 11.40 | 29.11 | 3,324 |
| Bistro Stage 4B B, retained | 114.12 | 11.10 / 17.55 | 131.26 | 8.49 / 8.90 | 42.48 | 3,329 |
| Bistro Stage 4B C, retained | 123.14 | 8.91 / 9.49 | 132.12 | 8.33 / 8.84 | 32.12 | 3,332 |
| Bistro Stage 4C | 118.76 | 9.61 / 10.39 | 126.82 | 9.13 / 10.30 | 37.72 | 3,342 |

All four Stage 4C states met ≥60 FPS, P95 ≤16.67 ms and P99 ≤20 ms. All passed against fixed Stage 3A. Sponza also passed against Stage 4B. The relative allowances remain a 5% average FPS decline, a P95 increase of max(5%, 0.2 ms) and a P99 increase of max(5%, 0.5 ms). [Full-precision comparisons](../../logs/pre_editor/phase-42/stage-4c/qualification-01/qualification.json)

| Bistro Stage 4C relative to Stage 4B | P95 increase / allowance, ms | P99 increase / allowance, ms | Result |
|---|---:|---:|---|
| Parked versus B | −1.493 / 0.555 | −7.167 / 0.878 | Pass |
| Parked versus C | +0.697 / 0.446 | +0.891 / 0.500 | Miss |
| Moving versus B | +0.637 / 0.425 | +1.403 / 0.500 | Miss |
| Moving versus C | +0.802 / 0.416 | +1.461 / 0.500 | Miss |

The parked result lies inside the two earlier Stage 4B observations. The moving tails exceeded both. In motion the external process CPU measurement rose from 7.58 / 7.54 to 7.86 ms per submission, and scheduled GPU 3D work from 2.54 / 2.54 to 2.56 ms per submission. In the retained integrated second-pose GPU queries, enabling Bistro diffuse moved the median scene cost from 2.599 to 2.608 ms and P95 from 2.619 to 2.642 ms (404 / 427 complete sampled frames). One new timed visit establishes the measured miss. It cannot attribute the moving tail change solely to diffuse shading or establish repeatability. Sponza's integrated second-pose median / P95 was 6.986 / 7.265 ms. Its sampled process-local residency rose about 5.6 MiB against either control. Sponza first presentation took 6.55 s longer than 4B in this single opening. Bistro peak local residency was 2,980.7 MiB, within 0.2 MiB of the predecessor visits. [Measurements](../../logs/pre_editor/phase-42/stage-4c/qualification-01/qualification.json)

All four timing visits closed the Editor normally. The Bistro WDDM observer returned STATUS_PROCESS_IS_TERMINATING after sampling through 1.33 seconds beyond the motion window. One lifecycle-only visit used the same binary, receiver, project, scene, display and client. It recorded eight valid process-local samples and both processes exited with code zero. That resolves the observer lifecycle check. The original teardown error and its samples remain in the evidence. [Measured visit](../../logs/pre_editor/phase-42/stage-4c/qualification-01/bistro-4c/session.json) · [Focused close](../../logs/pre_editor/phase-42/stage-4c/qualification-01/bistro-4c-close/session.json)

## Disposition and remaining visual work

**Recommended Owner disposition:** accept only the three Bistro comparisons identified above as Stage 4C exceptions on these authored cameras and settings. Keep the current numeric limits for every other workload and future increment. The accepted Stage 4B parked exception applies to its original checkpoint. The observed Stage 4C motion miss needs its own decision. The LG traces validated submissions and did not resolve physical scanout. The supplied manual PASS covers the integrated inspection. No additional panel-level observation is inferred. [Stage 4B disposition](PHASE_42_STAGE_4B_CLOSURE.md)

The reference improvements and limitations carry forward. Shaded paving error fell from 35.69 to 12.74, vault error from 7.20 to 5.53 and Bistro near-floor error from 37.15 to 9.54. At 24 occluded Sponza samples, error worsened from 9.17 to 12.06. Three Bistro sightlines were occluded, the saved Sponza view had no measured two-volume overlap, and the static Bistro room capture leaves the bowl and ice bucket outside its benefit. The documented one-code fallback differences, static-bake limitations, independent specular controls and global fallback retain their inspection results. [Reference and leakage evidence](PHASE_42_STAGE_4C_OWNER_INSPECTION.md)

After disposition, the next bounded visual improvement would be an authoring-only change to keep Sponza's diffuse influence on the correct side of the occluding bay boundary. Compare the same 24 samples, shaded paving, vault and outside-volume pixels at the existing poses. Retain a change only if leakage decreases while the accepted improvements hold. Stage 4D has not started. The historical stress-state exceptions, opening/residency and extended-dwell tails, dirty-shadow budgets, physical scanout, D0, PERF65-04, OD-11 and Milestone D exit retain their dispositions. Animation System + Animation Editor remains the next major campaign after necessary visual improvements and Phase 43 requalification. [Stage 3E checkpoint](../../pre-editor-checkpoints/phase-42-remediation-stage-3e.json) · [Performance residuals](PERFORMANCE_RESIDUALS.md)
