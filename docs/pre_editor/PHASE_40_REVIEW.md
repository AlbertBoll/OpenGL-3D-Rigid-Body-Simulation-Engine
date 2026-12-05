# Phase 40 linear HDR, MSAA resolve and World Settings

**APPROVED_WITH_DOCUMENTED_EXCEPTIONS**

SHA-256 `86684acc5fe19a1ad2655597b69090768df737f65ffd9f4481a5387156e9ef20`. The Release build completed with zero warnings and zero errors. The Owner reported final visual and functional PASS for Candidate 04 and accepted the documented performance exceptions for this checkpoint. The original failures and thresholds carry forward to Phase 43. [Release Editor](../../bin/Release/GEngineEditor/GEngineEditor.exe) · [Owner guide](PHASE_40_OWNER_REVIEW.md) · [Build log](../../logs/pre_editor/phase-40/candidate-04/build-release-editor-rows.log)

## Rendering property rows

**Dynamic Range** and **Preview Brightness** follow **Effective Resolution** inside the existing Rendering property table. Both use its label, control width and responsive layout. The range selector uses the Anti-Aliasing combo implementation. Brightness uses the same floating-point drag/input component as Background Intensity and IBL Intensity, with the existing range of ±12 EV expressed as a percentage. Right-click reset sets 100% and keeps the current range. Diagnostics reports precise EV, multiplier and the actual presentation mode from the target. The production source change since the preceding handoff is confined to the Editor host. [Editor host](../../GEngineEditor/src/ProjectEditorHost.cpp) · [Actual World Settings](../../logs/pre_editor/phase-40/candidate-04/references/world-settings.png)

The ordinary Release Editor showed the same control edges for all six input rows at each tested width. With a normal panel the value column ran from x=2223 to 2538 in the captured client. In the narrow panel every control moved beneath its label and ran from x=2230 to 2524. Match Viewport showed the actual effective size in both layouts. The real input checks covered mode switching at equal brightness, ordinary and Alt dragging, Ctrl-click and double-click entry, Escape during text input and during a live drag, and a right-click reset. In two open viewports the first retained simulated SDR at 25% while the second used HDR at 50%. [Interaction evidence](../../logs/pre_editor/phase-40/candidate-04/interaction-results.json)

At HDR and 100%, the target reported **Production HDR**, 0 EV and 1×. At reduced brightness the existing HDR preview uses the retained radiance. Simulated SDR clips before the shared gain and display transfer. One click on the center probe read (16, 16, 16) with simulated SDR at −2 EV. All 24 reference patches from the current physical Editor captures matched the earlier native and embedded measurements. Switching range invokes the existing presentation update only when the target setting changes. The renderer, shaders, framebuffer allocation, authored content and RBS fixture retain their measured identities. The request limited this correction to the ordinary Release Editor build and interactive checks. The preceding Debug Editor build and earlier RBS runs retain their recorded identities. [Numerical and UI checks](../../logs/pre_editor/phase-40/candidate-04/interaction-results.json) · [Previous handoff](../../logs/pre_editor/phase-40/candidate-03/owner-review.json)

**Prospective Phase 41–42 UI requirement.** Organize Rendering into **Quality** and **Post Processing** as their providers ship. Keep ordinary brightness and quality controls simple, with precise rendering and exposure information available to advanced users. Bloom, production exposure, tone mapping and final visual-quality review belong to those phases.

The bounded performance campaign below is closed. Its 20 measured windows retain two relative frame failures, two overlapping Bistro Exterior HDR GPU cost failures and six absolute-target misses. The new UI binary has no new benchmark result. The same thresholds and Phase 43 carry-forward findings apply. [Performance evidence](../../logs/pre_editor/phase-40/candidate-02/performance.json)

## Measured build and retained evidence

The four-scene measurements and technical observations below refer to the bounded remediation build, Release SHA-256 `f598a59bcae6d4d6ef79983d97c9925e32ab2ab84bbd15f3d6aadfd3aabdac90`. One window per scene overlaps the combined-motion window. All measured windows and the previous failed candidate retain their original records. The remediation's two Release targets built with zero warnings and errors. Its Debug Editor and RBS built with zero errors and 812 warnings. Both ordinary RBS runs loaded Jolt, exercised the actual renderer and closed successfully. [Original findings](../../logs/pre_editor/phase-40/candidate-02/previous-PHASE_40_REVIEW.md) · [Measured executable identities](../../logs/pre_editor/phase-40/candidate-02/delivery-binaries.json) · [Remediation Release build](../../logs/pre_editor/phase-40/candidate-02/build-release-both-final.log) · [Remediation Debug build](../../logs/pre_editor/phase-40/candidate-02/build-debug-both-a.log)

## Matched performance

Each executable ran once per scene using lossless materials, 1920 × 1080 physical rendering, 4× MSAA, 16× AF, High shadows, 32 contributing lights, six independent shadow owners and the frozen camera, light and caster motion. The order was candidate then predecessor for Day, predecessor then candidate for Exterior, candidate then predecessor for Night, and predecessor then candidate for Interior. All eight measured processes retained their original data. Two private-path setup failures occurred before an Editor launched. [Predeclared protocol](../../logs/pre_editor/phase-40/candidate-02/bounded-plan.json) · [All measured windows and machine conditions](../../logs/pre_editor/phase-40/candidate-02/performance.json)

The arrows below run from the pinned predecessor to this candidate. Relative limits are 5% mean FPS loss, max(5%, 0.2 ms) additional frame P95 and max(5%, 0.5 ms) additional P99. The absolute objectives are 60 FPS, frame P95 ≤16.67 ms and P99 ≤20 ms. GPU transport uses the P95 of each frame’s sum of scene-color draws, resolve and compatibility display.

| Combined motion | Mean FPS | Frame P95 ms | Frame P99 ms | HDR GPU Δ P95 ms | Missed absolute targets |
| --- | --- | --- | --- | --- | --- |
| Sponza Day | 52.609 → 53.109 | 20.2711 → 19.7977 | 21.7047 → 20.2726 | +0.0389 | FPS, P95, P99 |
| Bistro Exterior | 53.703 → 52.975 | 24.4391 → 20.4360 | 32.3102 → 20.9527 | +0.6707 | FPS, P95, P99 |
| Sponza Night | 66.289 → 66.440 | 16.1400 → 16.0606 | 16.7875 → 16.5735 | +0.0737 | Pass |
| Bistro Interior | 73.835 → 70.740 | 15.0812 → 15.3761 | 18.2819 → 16.1669 | +0.4475 | Pass |

The first HDR candidate met the +0.60 ms GPU limit in all four combined-motion windows. Its highest increment was +0.4844 ms. Those measurements retain their original binary identity. [Original HDR cost and failed frame windows](../../logs/pre_editor/phase-40/performance.json)

| Scene | Original relative failures | Current relative failures | Current HDR GPU increments over +0.60 ms |
| --- | --- | --- | --- |
| Sponza Day | combined motion (P95/P99), first seven seconds (P95/P99) | lights and casters (P95/P99) | None |
| Bistro Exterior | stationary (FPS/P95/P99), camera motion (FPS/P95/P99) | None | combined motion (+0.6707 ms), first seven seconds (+0.7168 ms) |
| Sponza Night | stationary (P95/P99), lights and casters (P99) | None | None |
| Bistro Interior | camera motion (P95/P99) | stationary (FPS/P95/P99) | None |

| Current relative or incremental crossing | Mean FPS | Frame P95 ms | Frame P99 ms | Allowed P95 / P99 increase ms | HDR GPU Δ P95 ms |
| --- | --- | --- | --- | --- | --- |
| Sponza Day lights and casters | 52.868 → 52.602 | 19.9576 → 21.6285 | 20.3233 → 22.5040 | 0.9979 / 1.0162 | -0.0307 |
| Bistro Exterior combined motion | 53.703 → 52.975 | 24.4391 → 20.4360 | 32.3102 → 20.9527 | 1.2220 / 1.6155 | +0.6707 |
| Bistro Exterior first seven seconds | 51.496 → 54.016 | 29.8705 → 19.9979 | 39.0121 → 20.3953 | 1.4935 / 1.9506 | +0.7168 |
| Bistro Interior stationary | 94.082 → 87.127 | 11.8323 → 14.3772 | 12.2978 → 16.0713 | 0.5916 / 0.6149 | +0.0963 |

## Submission, resolve and driver waiting

The previous HDR path took the generic framebuffer save/bind/restore route for the dedicated single-color resolve. The replacement uses a same-format named blit and preserves scissor state. For the display layer the submission path now clears on the existing debug bind, and skips scanning the visible list when draw preparation found no helper candidates. Visible selection, guides, helpers and Collider geometry continue to use the scene depth/stencil and original sample coverage. With no overlay demand it releases the layer and issues no overlay clear, read or draw. Scene scheduling, shadow admission and presentation cadence retain their established paths. [Target implementation](../../GEngine/src/Core/RenderTarget.cpp) · [Submission](../../GEngine/src/Renderer/FrameSubmission.cpp)

| Combined P95 | Scene submission elapsed ms | Static preparation µs | Scene color GPU ms | Resolve + display GPU ms | Resolve + display CPU elapsed ms |
| --- | --- | --- | --- | --- | --- |
| Sponza Day | 9.115 → 6.024 | 328.7 → 277.3 | 11.525 → 11.464 | 0.061 → 0.164 | 0.176 → 0.119 |
| Bistro Exterior | 9.675 → 5.396 | 1679.8 → 1160.4 | 7.931 → 8.482 | 0.058 → 0.183 | 0.164 → 0.105 |
| Sponza Night | 5.557 → 4.809 | 232.4 → 237.9 | 7.863 → 7.843 | 0.067 → 0.172 | 0.102 → 0.105 |
| Bistro Interior | 3.442 → 3.978 | 1322.8 → 1494.7 | 5.080 → 5.434 | 0.050 → 0.157 | 0.171 → 0.229 |

| Combined motion | GPU median MHz | GPU median °C | Median power W | GPU median utilization % | Complete GPU transport intervals / frames |
| --- | --- | --- | --- | --- | --- |
| Sponza Day | 1410 → 1425 | 86 → 82 | 89.80 → 89.85 | 100 → 100 | 764/764 → 771/771 |
| Bistro Exterior | 1350 → 1275 | 84 → 87 | 89.83 → 83.19 | 100 → 100 | 788/788 → 779/779 |
| Sponza Night | 1275 → 1320 | 86 → 87 | 84.81 → 86.79 | 100 → 100 | 961/961 → 961/961 |
| Bistro Interior | 1395 → 1410 | 86 → 87 | 83.43 → 83.40 | 93 → 93 | 1075/1075 → 1029/1029 |

The scene pairs alternate which executable ran first. GPU clocks, temperature and process memory varied across runs on this 8 GiB laptop. Each comparison uses its own adjacent predecessor measurement. The single pair per scene supports the recorded screen and leaves run-to-run variability unresolved.

Foreground thread and process CPU clocks measured actual user and kernel execution at approximately 0.5-second intervals. The time outside thread execution includes driver blocking, GPU waiting, scheduler preemption and other waits. The following per-frame figures are window means. The native scene submission scope reports elapsed P95. The two quantities have different meanings. [CPU samples and attribution](../../logs/pre_editor/phase-40/candidate-02/cpu-attribution.json)

| Investigated window | Scene elapsed P95 ms | Main thread executing ms/frame | Main thread off CPU ms/frame | Whole process CPU ms/frame | Present elapsed P95 ms | GPU median MHz |
| --- | --- | --- | --- | --- | --- | --- |
| Sponza Day combined motion | 9.115 → 6.024 | 9.396 → 8.176 | 9.644 → 10.665 | 9.417 → 8.217 | 12.294 → 12.413 | 1410 → 1425 |
| Bistro Exterior stationary | 2.664 → 2.805 | 9.886 → 10.581 | 1.074 → 0.706 | 9.886 → 10.631 | 3.338 → 3.441 | 1410 → 1395 |

Day combined submitted debug draws in 0 of 764 reference frames and 0 of 771 candidate frames. The new Day scene submission P95 was 9.1153 → 6.0235 ms. The stationary Exterior debug draw counts and frame-to-frame timing are in the same native scopes. A submission timer encloses driver calls. These observations do not isolate a specific driver wait or implicate Collider rendering or Physics. [All per-window scopes](../../logs/pre_editor/phase-40/candidate-02/performance.json)

The first comparison recorded Day submission P95 of 5.6412 → 10.7651 ms and Exterior stationary FPS of 90.880 → 69.877, P95 of 12.0833 → 23.4699 ms and P99 of 12.6783 → 31.2953 ms. In the new Exterior stationary pair FPS was 91.382 → 89.060, frame P95 12.0455 → 12.3394 ms and P99 12.7000 → 12.6287 ms. Its color plus resolve increment was +0.4199 ms. The original increment was +0.1095 ms. The new pair changes execution order and includes the localized production corrections. Individual contributions to the earlier tails remain **inconclusive**. [Original measurements](../../logs/pre_editor/phase-40/performance.json) · [Current Exterior pair](../../logs/pre_editor/phase-40/candidate-02/runs/candidate/exterior-32/comparison.json)

## Opening, memory and target ownership

| Scene | Opening s | Process peak MiB | Board peak MiB | Logical peak MiB | Viewport peak MiB |
| --- | --- | --- | --- | --- | --- |
| Sponza Day | 67.23 → 62.70 | 3302.1 → 4749.7 | 7857 → 7898 | 7928.33 → 8007.43 | 87.01 → 166.11 |
| Bistro Exterior | 47.81 → 55.56 | 824.0 → 848.2 | 7415 → 7495 | 6520.91 → 6600.01 | 87.01 → 166.11 |
| Sponza Night | 68.52 → 71.10 | 1812.9 → 1803.3 | 7808 → 7897 | 7928.30 → 8007.40 | 87.01 → 166.11 |
| Bistro Interior | 32.04 → 32.57 | 579.2 → 577.2 | 5605 → 5695 | 4704.29 → 4783.39 | 87.01 → 166.11 |

Longer observed opening windows occurred in Bistro Exterior (+7.76 s), Sponza Night (+2.58 s), Bistro Interior (+0.54 s). Each result is one process opening per executable. Scene-opening and process-memory non-regression remain inconclusive across runs. Interaction evidence establishes functional responsiveness in the ordinary Editor. The missed frame tails prevent a general responsiveness pass.

Opening covers launch through the end of the native opening window. The maxima measure different lifetimes. The viewport ledger includes pending replacements and generations retained by consumers. All eight runs had zero admission refusals and zero logical bytes at exit. The limit was 8,589,934,592 bytes on the RTX 3070 Laptop. At 1920 × 1080 and 4× the linear multisample and resolved color pair uses 79.10 MiB. Its increment over RGBA8 is 39.55 MiB. Encoded presentation adds 7.91 MiB and an active 4× display layer adds 31.64 MiB. The overlay shares the existing D24S8. Picking has separate R32I and depth attachments. The observed viewport high-water increment includes all three costs. The fixed benchmark scenarios can activate overlays during interaction. [Ledger and window data](../../logs/pre_editor/phase-40/candidate-02/performance.json)

Native, embedded and additional viewports prepare replacements before commit. At 65 × 63 and 4× the bare target charged 245,700 bytes. Forced refusal preserved the previous scene, resolve and presentation identities. Holding the old resolved attachment across resize kept 32,760 bytes charged until release. The two-view resize and sample-change run peaked at 495,739,956 viewport bytes. Existing UI evidence covers 901 × 507, minimize/restore, 4× → 8× → 4× and the additional camera. The driver reported 2, 4, 8, 16 and 32 for RGBA16F multisample textures and D24S8 renderbuffers. The normal Editor settings are 1, 2, 4, 8 and 16. The 3× request was explicitly refused with 4× retained. [Driver formats](../../logs/pre_editor/phase-40/entry-01/driver-formats.json) · [Replacement peaks](../../logs/pre_editor/phase-40/hdr-reference/gpu-memory.csv) · [Odd second viewport](../../logs/pre_editor/phase-40/hdr-reference/odd-view-901x507.png) · [Restored Editor](../../logs/pre_editor/phase-40/hdr-reference/restored.png)

## Actual rendering and inspection evidence

Each scene target uses linear RGBA16F for direct and indirect lighting, sky, emissive surfaces and supported transparency. Multisample resolve writes matching single-sample RGBA16F. At 1× the original color attachment serves as the resolved input. Authored color textures follow their declared decoding. Material data maps remain linear. The scene shaders retain FP32 arithmetic, a finite binary16 write bound, the Phase 39 BRDF, independent shadow visibility, diffuse E/π and environment radiance scale. The per-viewport compatibility output is encoded RGBA8. The existing UI and native consumers use the same encoded bytes. [Receiver](../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag) · [Sky](../../GEngine/include/GEngine/Assets/Shaders/skybox_environment.frag) · [Owner guide](PHASE_40_OWNER_REVIEW.md)

Both Release and Debug RBS read (3.45782, 3.45782, 3.45782) for isolated direct lighting after ambient subtraction, (3.83936, 1.91968, 0.959839) for diffuse IBL, (3.98828, 1.99414, 0.99707) for metallic specular IBL, and (4, 2, 1) for the sky. The 0.18, 1, 4 and 16 references met the two-binary16-ULP tolerance per channel. Emission 4 at alpha 0.5 yielded 2 over black. The 4× edge yielded 800, 12, 12, 12 and 3,259 pixels at zero through four covered samples. [Release readings](../../logs/pre_editor/phase-40/candidate-02/rbs-release/fixtures/hdr-resolve.tsv) · [Debug readings](../../logs/pre_editor/phase-40/candidate-02/rbs-debug/fixtures/hdr-resolve.tsv)

The opt-in comparison clips only the simulated SDR reference, before the shared gain and sRGB transfer. Native backbuffer reads matched embedded presentation bytes in all 24 combinations of reference, exposure and mode. With comparison disabled the normal production shader contains no diagnostic operations. A change of comparison setting dispatches the existing display operation against the retained resolve. Both UI levels share one viewport-local EV value. Selection, Collider and UI colors bypass diagnostic exposure. The sole interactive readback is the explicit center probe. [Full screenshot gallery](../../logs/pre_editor/phase-40/candidate-02/comparison-gallery.html) · [Pixel differences and capture hashes](../../logs/pre_editor/phase-40/candidate-02/screenshot-pairs.json)

The masked Collider test found zero cyan pixels in the solid foreground and 2,594 in its cutout. Selecting the partially hidden box changed zero pixels inside the opaque foreground and produced 404 amber pixels in the exposed test area. Move displayed its three-axis handle. In the maintained RBS Sandbox a viewport pick selected wood_box and displayed its transform and outline. The Environment Editor completed the Sunny Country Road panorama. A separate fresh Editor restored the 512 × 288 Work Lamp thumbnail using 31 dependency signatures, zero newly hashed files and zero source bytes reread. [Overlay pixels](../../logs/pre_editor/phase-40/candidate-02/overlay-pixels.json) · [Gizmo](../../logs/pre_editor/phase-40/candidate-02/selection/move-gizmo.png) · [RBS body](../../logs/pre_editor/phase-40/rbs-selection/selected-focused.png) · [Panorama](../../logs/pre_editor/phase-40/candidate-02/gallery/panorama-settled.png) · [Cache proof](../../logs/pre_editor/phase-40/candidate-02/restoration.json)

All three RGB channels also matched the native backbuffer value at every pixel in the 24 sampled 5 × 5 patches in the final physical Editor captures. At 6.25% the HDR references gave 27, 71, 137 and 255. Simulated SDR gave 27, 71, 71 and 71. [Native and embedded physical pixel comparison](../../logs/pre_editor/phase-40/candidate-02/native-embedded-pixels.json)

## Handoff and retained findings

The exact predecessor is `bc013419f88d9132b1d4cd94786cb297d128648c`, tree `f408eaece923151a037bf0a34220b7c5c54f0a1c`, sole parent `4dc2cab0758e9269cc2c5ac5042f61dba9b78108`, annotated optimization tag object `fc1ca46f41c4270afced521bc014a5235813dac2`. Its ordinary Release SHA-256 is `ee69717d1a76d8a0322d8cfc9a6732245a58273ccd818c7a578419dccf8439e5`. Phase 40 uses 17 of the 18 authorized production files and one focused RBS fixture. The remediation changed four of these production files and the fixture. The 83 native BC7/BC5 images remain experimental and opt-in. All benchmark arms used the lossless profile. [Predecessor publication receipt](../../logs/pre_editor/post-phase-39/publication-01/publication-receipt.json) · [Authorized paths](../../logs/pre_editor/phase-40/entry-01/source-ownership.md) · [Observed Editor matrix](../../logs/pre_editor/phase-40/candidate-02/matrix-observed.json)

Phase 43 retains the previous Bistro Exterior strict failure with inconclusive causation, the outstanding loading, CPU, process-memory and first-use findings, and the Phase 38 strict 1 ms cold-processing failure with its scoped exception. OD-11 is inconclusive and formal performance qualification remains suspended. Integrated rendering performance, large-scene realism, adaptive high-resolution thumbnails and final material/presentation quality remain Phase 43 responsibilities. Basic and Advanced production controls and final exposure/tone mapping are prospective Phase 42 work. The Owner accepted these residuals for Phase 40 publication with the current gates in force. [Predecessor findings](POST_PHASE_39_OPTIMIZATION_CHECKPOINT.md) · [Owner inspection](PHASE_40_OWNER_REVIEW.md)
