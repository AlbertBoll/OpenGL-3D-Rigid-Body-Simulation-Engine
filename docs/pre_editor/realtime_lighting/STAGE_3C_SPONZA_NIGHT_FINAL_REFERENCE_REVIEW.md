# Stage 3C-R3C-R · Sponza Night final research reference

**The bright roof streak is corrected on the complete Q6 field. Stage 3C remains OPEN and UNPUBLISHED.** Original Sponza Night stays canonical in Showcase. Corrected Q6 remains a separate local research scene.

[Inspect the three-way native comparison](stage3c/sponza-night-final/index.html) · [Before](stage3c/sponza-night/atrium-B.png) · [Corrected](stage3c/sponza-night-final/atrium-R.png) · [Forward Exact](stage3c/sponza-night/atrium-F.png) · [Retained Cycles comparisons](stage3c/sponza-night/index.html#entry/BC)

## Owner findings

The Owner manually inspected the complete Sponza Night Q6 reference and found it relatively close to Cycles. The Owner also found the subjective improvement over the original Sponza Night **not particularly large**. These are compatible observations. The [earlier three registered comparisons](STAGE_3C_SPONZA_NIGHT_HIGH_FIDELITY_REFERENCE_REVIEW.md) measured pixel error under defined display and lighting conventions. They do not measure the value of the visual change to the Owner. The roof has a matched Forward Exact view, with no independent Cycles render at that camera.

The R3C visual research objective is achieved. This records the Owner’s assessment of the previously delivered complete reference. The correction below was checked by the agent. There is no new manual sign-off, production adoption, performance waiver, stage approval or publication.

The Owner also reported **dark spots above the lion** in B only, absent in C and F. That separate observation remains open. The retained B and F and a fresh five-pose comparison did not reproduce a visible B-only darkening there. [Inspect the entry detail](stage3c/sponza-night-final/index.html#lion).

## Ordinary Release x64 inspection

Run [Open-Sponza-Night-Reference.cmd](../../../Open-Sponza-Night-Reference.cmd) from the worktree. In the Sponza folder of the startup sandbox, open **Sponza Night Q6** and wait for **Hybrid reflections active**. Pilot **PhysCamera006** at EV 0 for the roof and floor. **PhysCamera003** is the entry. Open **Sponza Night** for the authored comparison. Leave the comparison project unsaved.

The launcher checks the ordinary executable, corrected shader, scene files, lighting pair and resource headroom. Use `--verify` for a check without launch. After closing the Editor, use `--exact` for the slow Forward Exact control. The normal launcher requests Hybrid locally. The saved frame cap and default application selection are unchanged. An active complete field and an active Hybrid are separate states. If admission falls back to exact, that session cannot establish the Hybrid result.

The R3C inspection and delivery scripts pin the earlier package. Their original inputs remain historical evidence. The [current integrity check](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/verify.py) uses preserved copies for those earlier identities and checks the live Release against this correction.

The [ordinary Editor](../../../bin/Development/Release/GEngineEditor/GEngineEditor.exe) uses runtime-loaded GLSL. Only [pbr_cascade_shadow.frag](../../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag) changed in the renderer. The existing Release x64 executable and linked libraries were reused. The normal postbuild staging procedure updated one of 318 package files. Measurements used the separately instrumented Release Editor with the same engine, core and final shader. The ordinary executable was checked separately. The temporary per-ray instrumentation was confined to a private package.

| Identity | SHA-256 |
| --- | --- |
| Ordinary Release x64 Editor | `95636cdd06a7aa103ca617306584f3c207c4a8e1ccfd0df9a323b899dcb39ec8` |
| Release measurement host | `190a5c9107ad421c3a230c55b74e7668179794d10207c5c5a5c314904f1c875d` |
| [Original P3 shader](../../../logs/pre_editor/unified-showcase/stage3c/mixed-r3bp3/ordinary.frag) | `f6762d8d7929b462a75c5b10fec237bde3e2bda7ba6239dfcd763932289cbc4a` |
| [Corrected Release shader](../../../bin/Development/Release/assets/Shaders/pbr_cascade_shadow.frag) | `e93804b2faff1d3843b61e5b7aa5a07c20f8a1b97de321898b958a33bd17c381` |

## What produced the streak

At native pixel **(1395, 42)** from the top left, Hybrid produced RGB **(232, 166, 97)**. Forward Exact produced **(68, 40, 4)**. Corrected Hybrid gives **(74, 43, 5)**. The corresponding resolved scene-linear red values were 0.85449, 0.07166 and 0.08246. The thin bright line below the cornice is gone at normal viewing size. The approximation still leaves a small local difference.

The [focused trace](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/cause.json) covers eight positions with four sample lanes each. The private observer read back probe selection, material, directions and per-direction radiance, then compared the same directions against the existing triangle traversal. Its ordinary control reproduced the old peak exactly. Across the image, one Hybrid pixel and seven exact pixels differed from the archive by at most one display code.

1. **Visibility failed before interpolation.** The primary camera sees brick near (5.678, 11.223, 2.796) m. All eight candidates in its spatial cell are behind the geometric plane. Rays from their centers toward the receiver meet plaster, lamp glass or metal first. In the first sample, probes 77 and 15 were 4.281 and 4.417 m from the surface, but their filtered ranges toward it were only 1.646 and 0.113 m. Both the orientation and visibility ramps had fallen to zero. The old weight floors of 0.00001 and 0.0001 kept both weights positive. Normalizing them gave the second probe **48.44%** of the blend.
2. **The radial approximation reused a nearby lamp.** The second probe had no usable forward shell intersection on 52 of 53 accepted glossy directions at the peak. The original fallback sampled the world direction at that probe. In the strongest tap of lane zero, the shell parameter was −3.803 m. Its probe ray reached lamp glass at 0.099 m and supplied 60.844 red. The actual surface ray hit stone trim at 2.504 m and returned 0.222. The second probe supplied 97.6–97.9% of integrated glossy red across the four sampled brick invocations. A change of the second candidate to probe 105 on adjacent samples abruptly removed most of that energy.
3. **The relevant lobe bypassed correction.** The grazing normal–view cosine was 0.234–0.268, roughness 0.377–0.390 and metallic 0.0334. The old metallic cutoff of 0.065 excluded these samples. The first lane’s glossy red was 5.394 versus 0.0292 with actual visibility, before the roughness blend and final resolve. The sharp mirror weight and central anchor were zero. There was no projected eye in this view. The retained roof had only 6 high and 68 low requests, far below capacity. This isolates an unsupported spatial glossy lookup, independent of queue saturation, planar coverage, proxy takeover and the common diffuse field.

The raw [GPU readback](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/trace/editor-g8giubz3/matrix.csv), [trace mapping](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/instrument.py) and [geometric check](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/cause.py) are local evidence. Sample coordinates and probe numbers identify observations only.

## General correction and trade-off

The gather keeps the strongest joint facing and visibility support **before** applying numerical floors. For blocked candidates it weights the fallback floor by the square of the fraction of the receiver distance reached, with the existing spatial tolerance. A locally enclosed probe therefore ranks below a more open one at a similar distance. The blend remains normalized. Supported candidates keep the original weight at full visibility.

Where support is weak the existing relative contrast between the glossy result and the broad response can now request exact integration even on low-metallic materials. The new priority is the maximum of the original metal priority and contrast multiplied by missing support. It affects precision selection only. The normal per-sample Fresnel, 14 GGX directions, material response, roughness filtering, overlay order, mirror ownership, direct lights and correction taper stay intact. No extra traversal is added to the gather. No radiance scale, exposure change, blur, object, camera or screen exception is used.

The [first trial](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/focus/editor-pvrk7j11/comparison.json) added visibility-aware correction alone. The peak matched exact but 6,736 low requests entered the capacity fade and the roof averaged 20.75 ms. [Ranking with squared contrast](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/ranked/editor-51cwv7u8/comparison.json) reduced this to 40 low requests and 17.84 ms, with a faint 15-code residual at the original pixel. [The delivered combination](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/combined/editor-3ck19bum/comparison.json) uses ranking with the original linear contrast metric. At the roof it requested 0 high and 1,830 low entries, below the fade in both 8,192-slot partitions. Median evaluation dispatch time was 0.895 ms against 0.528 ms in R3C and 3.603 ms for the first trial. There was no new allocation.

## Matched image checks

All measurements used non-diagnostic Q6, native **1920 × 1080**, **4× MSAA**, **16× AF**, EV 0, High shadows and the existing 4,096 directional profile. Camera matrices and proxy and projected-view records matched per pose. The original pose and ordinary views use the retained R3C controls. The new nearby views use the old algorithm with the observation switch off and fresh exact controls. The final session also captured fresh Forward Exact for all ten stills. They agreed with the earlier controls to within one display code. The unchanged probe table matched by hash. Five compute configurations validated and all 14 non-mixed preprocessing comparisons matched P3.

Per-pixel error is the largest absolute RGB channel difference from Forward Exact in 8-bit display codes. The thresholds are descriptive. Each row covers 2,073,600 pixels. The nearby cameras translate along world Z with orientation, optics and exposure fixed.

| Roof offset | Before peak | Before >20 | Before >80 | Corrected peak | Corrected >20 | Corrected max near streak |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [−8 cm](stage3c/sponza-night-final/left8-R.png) | 170 | 529 | 20 | 12 | 0 | 11 |
| [−2 cm](stage3c/sponza-night-final/left2-R.png) | 173 | 532 | 22 | 12 | 0 | 10 |
| [Original](stage3c/sponza-night-final/atrium-R.png) | 164 | 534 | 21 | 13 | 0 | 11 |
| [+2 cm](stage3c/sponza-night-final/right2-R.png) | 176 | 523 | 17 | 12 | 0 | 10 |
| [+8 cm](stage3c/sponza-night-final/right8-R.png) | 175 | 522 | 20 | 12 | 0 | 10 |

The fixed region uses x 1360–1429 and y 34–109. Across the five images, 2,640 pixels above 20 fell to zero. At the original pose the full-frame RGB mean absolute error fell from 0.03359 to 0.01713 codes. Relative scene-linear RGB L1 fell from 0.03344% to 0.01537%. The bottom 260 rows of each roof view changed by at most one display code from the old Hybrid. Between consecutive positions the largest change in signed Hybrid-minus-exact residual fell from 176 to 12 codes. Re-admitting Hybrid after exact reproduced the roof display byte for byte. Twelve linear pixels changed by at most 0.000244.

| Still | Before / corrected peak vs exact | Corrected pixels >20 | Max change from old Hybrid | Linear L1 vs exact |
| --- | ---: | ---: | ---: | ---: |
| [Entry](stage3c/sponza-night-final/entry-R.png) | 11 / 11 | 0 | 4 | 0.00121% |
| [West window](stage3c/sponza-night-final/west-R.png) | 31 / 31 | 27 | 1 | 0.01966% |
| [Second window](stage3c/sponza-night-final/second-R.png) | 21 / 21 | 1 | 5 | 0.00989% |
| [Lantern exterior](stage3c/sponza-night-final/lantern-R.png) | 19 / 19 | 0 | 2 | 0.01434% |
| [Reflective floor](stage3c/sponza-night-final/floor-R.png) | 5 / 5 | 0 | 0 | 0.00140% |

The two reflected eyes retained identical alpha coverage, including 3,386 partial pixels among 719,272 covered at west and 1,629 among 672,010 at the second window. Covered linear RGB L1 was 0.00705% and 0.00900%. A repeat of the geometric glass grid on the complete packet identified 63 and 64 off-screen hits. All 127 matched exact display RGB, with maximum linear difference 0.000000954. This samples geometric-center rays only. In the two short west motion intervals the counts of residual changes over 20 stayed at 50 and 46. The lantern counts stayed at 0 and 1. These checks cannot establish stability across every camera path.

## Entry and the reported dark spots

The working hypothesis was a Hybrid runtime error. The [native entry B](stage3c/sponza-night/entry-B.png) and [F](stage3c/sponza-night/entry-F.png) were checked against their archived RGBA readbacks. [C](stage3c/sponza-night/entry-C.png) is the retained independent render. The earlier B / C viewer uses [B from linear RGB](stage3c/sponza-night/entry-B-scene.png). I also applied its display transform to both engine readbacks to separate display and grid effects from shading.

* In the [retained entry measurement](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/entry-original.json), 170 of 215,000 pixels around the arch, lamp and crest differed between B and F. Of these, 53 were darker in at least one channel, all by one 8-bit step. The signed range was −1 to +3. The 90 × 140 wall area just left of the lamp was byte-identical. At the dark vault mark (681, 231), B and F were both (168, 113, 50), with C at (173, 117, 53). The largest negative linear red difference in the region, −0.125 at (610, 436), was on bright lamp glass. B and F both displayed (255, 246, 241) there.
* A [wider check](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/lion.json) included the top of the image and the whole head, x 250–1099 and y 0–689. The maximum darkening against F was still one step in both display conventions. The whole frame had 47 native pixels darker by at least two steps in any channel, with the largest drop of eight at (1803, 881), outside the sculpture area.
* In the [bounded replay](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/entry/editor-pm23kwc6/comparison.json) each corrected Hybrid view had a fresh Forward Exact control with identical camera matrix and proxy records. Offsets are along camera right. Counts below use x 350–849 and y 130–559, measured from the top left. No nearby Cycles images were generated.

| Entry offset | Pixels darker in any channel | Darker by ≥2 | Signed RGB range | Full frame peak absolute difference |
| --- | ---: | ---: | ---: | ---: |
| −20 cm | 55 | 0 | −1 to +3 | 11 |
| −6 cm | 57 | 0 | −1 to +3 | 9 |
| Original | 51 | 0 | −1 to +3 | 11 |
| +6 cm | 59 | 0 | −1 to +3 | 11 |
| +20 cm | 56 | 0 | −1 to +3 | 12 |

In the [receiver shader](../../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag), `mxEvaluate` selects the triangle side with the same primitive index and validity bit in both modes. `meSurface` resolves the same local stencil and CTL1 contact overlap. Both use `mxSite` for base and overlap weights, irradiance and directional moments. The Hybrid skip requires a pure mirror with zero diffuse. Glossy directions can diverge through spatial probe selection, radial reprojection, a sharp anchor and selective exact correction. The entry had no projected eye. Its original 11 high and 331 low correction requests became 12 and 342, well below capacity. All 401 mappings and 224 probes were active in Hybrid. Re-entering Hybrid after Exact reproduced the entry display byte for byte.

**The reported B-only darkening remains unconfirmed.** Without a reproducible pixel or cluster, the measured differences do not identify a faulty Hybrid branch at that location. The roof correction cannot be credited with removing those spots. No speculative second change was made to interpolation, validity, contact, lighting or materials. A marked frame or a native pixel and the corresponding camera and comparison mode would locate the remaining report. There is no evidence here to attribute it to Cycles or to the Q6 field.

## Frame time and memory

The [final run](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/combined/editor-3ck19bum/) used the RTX 3070 Laptop GPU, 8 GiB, driver 610.88. Timings are uncapped whole-Editor frame starts from the 10 MHz clock. The reference uses the same 28 navigation poses and first 24 stationary frames per view from R3C. Warm-up, grabs, mode switches and loading are separate. All 148 timed frames are included. Timed triangle counts and dirty shadow counts matched. Submission draw counts differed outside west. These short, separate sessions do not isolate every timing difference to the shader.

| View | Frames | Prior mean ms | Final mean ms | Final FPS | GPU median ms | p95 host ms | Over 16.67 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Navigation | 28 | 14.36 | 14.76 | 67.74 | 14.33 | 17.23 | 2 |
| Roof and floor | 24 | 17.89 | 18.80 | 53.20 | 18.57 | 19.47 | 24 |
| West window | 24 | 20.48 | 21.03 | 47.55 | 20.71 | 21.86 | 24 |
| Second window | 24 | 16.29 | 20.03 | 49.93 | 16.66 | 25.92 | 14 |
| Lantern | 24 | 9.22 | 11.75 | 85.08 | 9.26 | 16.05 | 0 |
| Floor | 24 | 8.91 | 11.02 | 90.76 | 8.88 | 15.99 | 0 |

The roof cost 0.91 ms more on average. The main run had 64 intervals above budget. A 59.63 ms interval at the second window preceded uneven timing through the lantern and floor blocks. Their GPU medians were close to R3C, but the longer intervals are real. The floor had no exact tickets. The 60 FPS objective remains open.

The entry replay repeated only those three affected blocks, 24 intervals each. Mean host times were **16.19 / 9.08 / 8.90 ms** for the second window, lantern and floor, with 2 / 0 / 0 intervals over budget. GPU medians were 16.17 / 9.04 / 8.77 ms. The four entry, window, lantern and floor display grabs matched the main run exactly. The replay peaked at 6,422,250,837 managed GPU bytes and 4,407,353,344 working-set bytes. The board minimum was 1,148 MiB free, with zero managed refusals or bytes live at exit. This repeat did not reproduce the prolonged slowdown. The first result remains in the table.

The [scene log](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/combined/editor-3ck19bum/series0/scene.log) records 401 mapped draws and 224 active probes. The pair still used 1,237,467,532 GPU bytes, the projected target and light list 99,565,728 and Hybrid 25,468,640. Combined logical storage was **1,362,501,900 bytes**. Managed Hybrid peak was 6,420,743,509 bytes against 6,425,553,109 in R3C. The full [ledger](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/combined/editor-3ck19bum/gpu-memory.csv) peaked at 6,421,333,333, with zero refusals and zero managed bytes at exit. The minimum active device margin above the 1,024 MiB reserve was 153,505,792 bytes. The independent board minimum was 1,169 MiB free, against 1,238 in R3C. Peak sampled process working set was 4,327,653,376 bytes. Free physical and commit minima were 1,959,415,808 and 20,617,936,896 bytes.

The first active Hybrid observation took 100.26 s from a direct Q6 request with fresh private caches, including asset preparation and shader compilation. R3C’s 20.16 s came after loading the original scene first. The different starting states preclude a direct comparison. Two separate attempts fell back to exact before playback at [186,929,152](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/ranked/editor-0zn3hvqw/prefs/GEngine.log) and [219,697,152](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/timing/editor-ajpu19ju/prefs/GEngine.log) bytes above reserve. They exited cleanly and supplied no Hybrid timing. Admission remains tight.

## Reusable architecture and boundaries

| Reusable capability | Sponza Night instance and limit |
| --- | --- |
| [Generalized transport and recovery](STAGE_3C_HIGH_FIDELITY_TRANSPORT_GENERALIZATION_REVIEW.md) | Surface transport supports analytic sources and an environment with separately owned direct, indirect and emissive terms. Each bounce reads the complete prior generation. Authenticated pages and roots permit recovery without recomputing completed intervals. The authored 22 point lights, two directionals, paired proxy skins, visible-only swatch, panorama and six-update schedule belong to this reference. |
| Oriented addressing and adaptive contact refinement | Surface sides distinguish thin geometry. The CTL1 contact stencil refines selected neighborhoods while preserving shared transitions. The 22,956,322 base and 752,247 contact addresses are scene data. Exact geometry and layout identity determine reuse. |
| [Compact fields and deferred GPU admission](STAGE_3C_HIGH_FIDELITY_MIXED_RUNTIME_REVIEW.md) | The directory, compact irradiance, directional moments, reflected radiance and FP32 contact detail support mixed lighting. Runtime admission waits for retirement, checks upload and optional storage separately and publishes a whole resident generation. The Sponza packets and allocation measurements are specific to this layout and device. |
| [Hybrid reflection architecture](STAGE_3C_HIGH_FIDELITY_REFLECTION_ARCHITECTURE_REVIEW.md) | Current reflected cameras retain off-screen coverage. Spatial radiance approximates glossy hits. Exact sharp ownership and bounded per-sample corrections handle difficult visibility. The fix uses geometric support and material contrast. The candidate positions, visibility structure and light associations must come from each scene. |
| [Visibility-first material execution](STAGE_3C_HIGH_FIDELITY_PREBAKE_RUNTIME_GATE.md) | Resident opaque depth rejects hidden work before expensive shading. Conservative light membership and eligible material specialization retain per-eye shading, live direct response and shadows. The point-light specialization depends on actual light capabilities. |

The complete [Q0–Q6 roots](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/roots.json), [FP32 pages](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/field/), [recovery record](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/q0-314-recovery.json), [GELM0008 and GEHF0002](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/pair/), [inspection project](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/Review/) and all prior Cycles assets stay in place. All **23,708,569** sites are measured. Q6 is `5062652ca77cd2b6c6a3f658819eb3ae38f915bea19a492da54583659ead5466`. The renderer still consumes the same diffuse, contact and directional data. No field defect was established. No lighting bake, reference render or change to accepted Showcase resources took place.

**Emerald Square Night can use this foundation for a separately authorized architecture campaign.** Its source ownership, geometry, contact layout, probe coverage, build and recovery costs, device admission and visual and performance behavior need independent evaluation. This result cannot establish transfer of the scene’s lighting, accuracy or cost. Remaining risks include single-depth probe approximations, bounded correction saturation, difficult near-field and grazing materials, fine metal glints, cold stalls and limited device margin. No Emerald implementation, Stage 3D, Stage 4A or publication was initiated.

## Disk Cleanup

C: free space rose from **30.86 GiB** (33,137,848,320 bytes) to **53.44 GiB** (57,377,333,248 bytes). The volume increase was 22.57 GiB. **Net measured allocation reclaimed was 26.37 GiB** (28,319,817,592 bytes), counting distinct file identities once. The volume samples also include the intervening entry replay and other system activity.

| Reclaimed allocation | Bytes |
| --- | ---: |
| Private observer texture, mesh, shader and environment caches, including the [initial verified duplicates](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/duplicate-clean.json) | 25,720,655,872 |
| Redundant private observer package and shader | 574,926,712 |
| 232 readbacks after lossless archival, net of 953,454,592 bytes for archives and manifests | 2,024,235,008 |

The [main cleanup receipt](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3cr/cleanup.json) covers the second pass. Each candidate was scoped to this investigation, checked for exclusive ownership and rechecked by identity and content before removal. Recovery verified the individual raw buffer hashes. No shared immutable data, source edits, accepted Bistro Night, Bistro Day or Sponza Day resources, canonical Sponza Night, research scene, Q6 pair, FP32 generations, checkpoint records, Cycles evidence, prior comparisons, current Release or dependencies were removed. New measurements, failed admissions, the instrumented shader, clocks and recovery data are retained. The ordinary launcher passed `--verify` after cleanup. The final local integrity record is `logs/pre_editor/unified-showcase/stage3c/reference-r3cr/delivery.json`.

All four worktrees remain under `C:/dev` with their original heads. They are `GEngine` (2829cfa), `GEngine-physics` (8903028), `GEngine-pre-editor` (c964bbc) and `GEngine-rendering` (9995074). No worktree was removed and no salvage was needed (0 bytes). The retained FP32 generations and future cold asset caches still consume substantial storage. The launcher checks for more than 34 GiB free before opening this project.

**Stage 3C remains OPEN and UNPUBLISHED.**
