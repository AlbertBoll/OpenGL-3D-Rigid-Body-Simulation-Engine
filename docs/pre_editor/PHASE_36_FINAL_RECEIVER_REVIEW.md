# Phase 36 receiver performance remediation

**BLOCKED_BEFORE_READY.** The candidate passed the published opaque GPU gates for stationary Warehouse, moving Warehouse and stationary four-owner PCF. Moving Warehouse CPU submission P95 fell from 0.334 to 0.236 ms. First opaque submission still took longer in every matched launch. First-use parity remains open and gates the Render Resolution implementation. [Matched results](../../logs/pre_editor/phase-36/receiver-final-03/matched-results.json) · [First-use timelines](../../logs/pre_editor/phase-36/receiver-final-03/first-use-timelines.json)

The comparison baseline is published Phase 35 at `98de7dbaf1790a70845f58903fbf493fcc1ee395`. The preceding Phase 36 delivery failed the four-owner PCF P50 and P95 gates. Its Release executable, runtime shader and review were preserved before this change. [Previous review](PHASE_36_RECEIVER_SPECIALIZATION_REVIEW.md) · [Entry identities and scope](../../logs/pre_editor/phase-36/receiver-final-03/scope.json)

## Matched ordinary Editor results

Twelve fresh ordinary Editor processes supplied three counterbalanced pairs per scene. Each used the same physical viewport, saved camera, quality settings, 10-second settling period, 18-second stationary window and 160 camera movements. The RTX 3070 Laptop GPU used driver 610.88 on AC. The internal 2560 × 1440 display ran at 165 Hz and the external 3840 × 2160 display at 60 Hz. Both displays returned to their initial modes. All nine primary workload pairs met clock and temperature admission. [Frozen protocol and executable identities](../../logs/pre_editor/phase-36/receiver-final-03/matched-plan.json) · [Display configuration](../../logs/pre_editor/phase-36/receiver-final-03/comparison-display.json) · [Restored configuration](../../logs/pre_editor/phase-36/receiver-final-03/restored-display.json)

| Opaque GPU workload | Published Phase 35 P50 / P95 / P99 (ms) | Candidate P50 / P95 / P99 (ms) | Median paired P95 increment / limit (ms) | Result |
| --- | ---: | ---: | ---: | --- |
| Warehouse, stationary | 4.238 / 4.493 / 4.668 | 4.227 / 4.475 / 4.679 | +0.0082 / 0.1348 | Pass |
| Warehouse, moving | 4.549 / 4.896 / 5.188 | 4.552 / 5.020 / 5.284 | +0.0696 / 0.1469 | Pass |
| Four-owner PCF, stationary | 0.960 / 1.280 / 1.314 | 0.986 / 1.300 / 1.333 | +0.0195 / 0.0500 | Pass |
| Four-owner PCF, moving, supplementary | 0.976 / 1.335 / 1.424 | 1.003 / 1.350 / 1.387 | +0.0102 / 0.0500 | Two of three pairs hardware-matched |

Percentile columns give medians across processes. The signed increments preserve the individual pairs. Stationary four-owner PCF P50 increased by 0.0256 ms against its 0.0300 ms limit. The previous candidate increased P95 by 0.0737 ms. All primary opaque percentiles met both the existing increment and run-spread limits. In the supplementary PCF motion comparison, pair B ran at 1,680 versus 1,785 MHz, outside the 3% allowance. [Per-pair percentiles, admission, clocks, power and temperatures](../../logs/pre_editor/phase-36/receiver-final-03/matched-results.json)

Warehouse retained 70 opaque draws while stationary and up to 72 during movement. Four-owner PCF retained 19. Stationary shadow maps stayed cached in both builds and rotation updated Directional shadows. The Warehouse crop matched 865,476 of 865,480 pixels, with a maximum difference of one 8-bit channel code. Four-owner PCF matched every pixel. [Warehouse candidate](../../logs/pre_editor/phase-36/receiver-final-03/steady-final-warehouse-ordinary-a/reference.png) · [Warehouse baseline](../../logs/pre_editor/phase-36/receiver-final-03/steady-final-warehouse-published-a/reference.png) · [PCF candidate](../../logs/pre_editor/phase-36/receiver-final-03/steady-final-pcf-ordinary-a/reference.png) · [PCF baseline](../../logs/pre_editor/phase-36/receiver-final-03/steady-final-pcf-published-a/reference.png)

| Warehouse, published → candidate | Stationary | Moving |
| --- | ---: | ---: |
| Opaque CPU submission P50 (ms) | 0.257 → 0.166 | 0.226 → 0.137 |
| Opaque CPU submission P95 (ms) | 0.404 → 0.304 | 0.334 → 0.236 |
| Opaque CPU submission P99 (ms) | 0.536 → 0.421 | 0.418 → 0.317 |
| Frame interval P95 (ms) | 12.115 → 12.110 | 14.002 → 14.007 |
| Frame interval P99 (ms) | 13.396 → 13.648 | 16.005 → 16.024 |
| Median process FPS | 133.43 → 135.83 | 131.10 → 132.55 |

Warehouse moving Present CPU P95 increased from 11.328 to 11.562 ms. Its paired increment was 0.546 ms, while the paired frame interval P95 changed by 0.0005 ms. Present includes waiting. Warehouse frame P99 exceeded the spread limit in the moving comparison and in the stationary candidate. Stationary PCF submission CPU P95 rose from 0.231 to 0.287 ms and P99 from 0.337 to 0.427 ms. The paired increases of 0.0540 and 0.1034 ms exceeded the recorded diagnostic allowances by 0.0040 and 0.0034 ms. Candidate PCF CPU P95 also exceeded the spread limit. These observations limit any broader CPU or whole-frame conclusion. [All CPU, presentation and interval series](../../logs/pre_editor/phase-36/receiver-final-03/matched-results.json)

## Cold submission and first presentation

| Fresh process, median | Warehouse Phase 35 → candidate | Four-owner PCF Phase 35 → candidate |
| --- | ---: | ---: |
| First opaque CPU (ms) | 407.067 → 420.905 | 407.621 → 420.744 |
| First opaque GPU timestamp interval (ms) | 3.976 → 211.334 | 1.121 → 420.083 |
| Launch to first observed scene presentation (s) | 3.310 → 3.422 | 3.211 → 3.251 |

First opaque CPU differences in pair order were **+10.70, +8.97, +31.03 ms** for Warehouse and **+58.92, +7.44, +5.20 ms** for PCF. The launch-to-scene differences were −17, +137, +111 ms and +146, −45, +163 ms respectively. Cold CPU submission was consistently slower. First presentation varied in both directions, and its median was higher in both scenes. The warm GPU allowances apply to the settled rendering measurements. The evidence does not establish first-use parity. [Per-process CPU and timestamp intervals for the first four opaque frames](../../logs/pre_editor/phase-36/receiver-final-03/first-use-timelines.json)

A separate first-frame trace used the exact four-owner scene and current ordinary engine library. Complete and Profile had already linked in 300.5 and 269.4 ms. Their first native draw calls then took **213.5 and 202.9 ms**, accounting for 416.4 ms of the 432.6 ms opaque CPU scope. The remaining 17 draws together took 0.43 ms. The GPU timestamps spanned 434.9 ms. The third opaque frame measured 0.166 ms CPU and 0.472 ms between GPU queries. This locates the cold cost at first submission of both linked programs. The trace cannot distinguish driver code generation from waiting inside those calls. The private observer made no scene edits and exited normally. [First-frame calls](../../logs/pre_editor/phase-36/receiver-final-03/leases-cold-four-owner/receiver-events.csv) · [Delayed pass queries](../../logs/pre_editor/phase-36/receiver-final-03/leases-cold-four-owner/passes-1.csv) · [Observer and fixture identities](../../logs/pre_editor/phase-36/receiver-final-03/leases-cold-four-owner/session.json)

## Receiver isolation

Each probe used the preceding ordinary Phase 36 Editor and a separate copy of the fragment shader with the same four shadow owners, camera, 1,451 × 674 viewport, High shadows, 16× MSAA and 16× anisotropy. Each produced an exact match across the 865,480-pixel scene crop. These short sessions guided the implementation. Board temperature and clocks varied across them. [Isolated shader and binary identities, timings and hardware](../../logs/pre_editor/phase-36/receiver-final-03/isolation-results.json)

| Four-owner PCF probe | Opaque GPU P50 / P95 (ms) | First opaque CPU (ms) |
| --- | ---: | ---: |
| Preceding ordinary receiver | 1.024 / 1.340 | 410.3 |
| Nine separate depth reads | 1.020 / 1.349 | 408.0 |
| Both published filter tables constant in Profile | 0.982 / 1.298 | 450.8 |
| Small-view uniform light records | 1.037 / 1.376 | 489.5 |
| Published traversal and sampling on the same executable | 0.972 / 1.302 | 461.5 |
| Only the eight Point PCF offsets constant | 1.022 / 1.344 | 412.9 |
| Eight Point offsets and explicit sampler units in GLSL | 1.033 / 1.368 | 423.5 |

The four plane gathers retained the original nine comparisons and edge handling. The short runs support constant filter offsets for the Profile program. They do not isolate a register count or a single driver instruction as the cause. The linked Complete program keeps indexed filter tables and shares its Directional cascade kernel across owners. Both programs still come from one shader source. [Filter tables and Directional dispatch](../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag)

## CPU submission and program preparation

Across 70 sampled Warehouse frames, the median frame submitted 70 opaque draws in 15 consecutive material-packet groups. It visited 420 material slots, 237 of them empty. Material binding cost 0.060 ms at P50 and 0.082 ms at P95. The following compatibility-binding and receiver-uniform block cost 0.059 and 0.371 ms respectively. These wall times include driver calls. [Measured scopes](../../logs/pre_editor/phase-36/receiver-final-03/binding-costs.json) · [Raw observations](../../logs/pre_editor/phase-36/receiver-final-03/binding-scope-before/bind-scope.csv)

The opaque pass now compares the immutable texture and sampler leases from adjacent paired material packets. A change of program or declaration reassigns sampler uniforms. The first draw of each pass establishes its bindings again. Profile uses the pooled shadow samplers, while Complete and legacy callers retain their applicable shadow bindings. This reuses existing packet lifetimes and the graphics-owner submission path. [Material and shadow bindings](../../GEngine/src/Renderer/FrameSubmission.cpp)

The original PBR program description took 16.335 ms in the Warehouse observer. Its adapter formerly scanned and copied the shader once per frame-uniform name. The new single scan emitted byte-identical frame substitutions in all 72 checked shader/sky combinations, including repeated, multiline and array declarations. For the current PBR fragment, that substitution took 10.805 ms before and 0.440 ms after in the native CPU check. This measurement excludes GL compilation, linking and first draw. [Program adapter](../../GEngine/src/Renderer/SubmissionGpuLayout.h) · [Byte comparison and timing](../../logs/pre_editor/phase-36/receiver-final-03/packing-equivalence.json)

## Shadow preservation and filter switching

The ordinary Release Editor reproduced all 865,480 saved reference pixels in each local Point and Spot contact-hardening scene. The existing native observer recorded 1.604 ms for Spot Hard → Contact hardening and 1.012 ms on return. Point Contact hardening → Profile took 1.089 ms and the return took 0.880 ms. The transitions compiled zero stages, linked zero programs and submitted zero shadow-map draws. Both observers undid all four edits and closed with the original scene hash. [Ordinary image comparisons](../../logs/pre_editor/phase-36/receiver-final-03/local-contact-images.json) · [Actual filter changes and first draws](../../logs/pre_editor/phase-36/receiver-final-03/first-use-events.json)

In the Spot observer the two opaque programs linked in 294.7 and 257.8 ms. Their first draw calls occupied the graphics owner for 216.4 and 185.6 ms. The full opaque scope measured 417.5 ms on the CPU and 414.6 ms between asynchronous GPU timestamp queries. Those timestamps span the command sequence, including possible queue starvation during first submission. The available observations do not separate driver realization, queue idle time and pure device execution inside that interval. [Native call sequence](../../logs/pre_editor/phase-36/receiver-final-03/leases-first-spot-hard/receiver-events.csv) · [Raw pass timings](../../logs/pre_editor/phase-36/receiver-final-03/leases-first-spot-hard/passes-1.csv)

## Build and runtime identities

| Ordinary Visual Studio targets | Time | Warnings | Errors |
| --- | ---: | ---: | ---: |
| Release x64 GEngineEditor and RigidBodySimulation | 33.98 s | 0 | 0 |
| Debug x64 GEngineEditor and RigidBodySimulation | 37.06 s | 0 | 0 |

The Release RBS opened its Jolt distance-chain scene, responded to the native close request and exited with code 0. Both configurations installed the same fragment shader. [Release build](../../logs/pre_editor/phase-36/receiver-final-03/release-integrated.log) · [Debug build](../../logs/pre_editor/phase-36/receiver-final-03/debug-integrated.log) · [RBS compatibility](../../logs/pre_editor/phase-36/receiver-final-03/rbs-compatibility/smoke.json)

| Installed Release file | SHA-256 |
| --- | --- |
| `C:/dev/GEngine-pre-editor/bin/Release/GEngineEditor/GEngineEditor.exe` | `77cbc88d8fbd09fb4942d0a7cb6cabc91263d5584bd6904c5d16410fba109f05` |
| `C:/dev/GEngine-pre-editor/bin/Release/assets/Shaders/pbr_cascade_shadow.frag` | `cec0118d07f0195b083813fb50ce26edd1e3d048b646c67a72fbd54e382f39be` |

The three changed production files and their entry and candidate digests are recorded with the installed identities. [Candidate identity record](../../logs/pre_editor/phase-36/receiver-final-03/candidate-inputs.json)

## Owner reproduction and disposition

Open `C:/dev/GEngine-LocalProjects/RenderingShowcase/RenderingShowcase.geproject` in the ordinary Release Editor. Open **Scenes → Industrial Warehouse** with High shadows, 16× MSAA and 16× anisotropy. Compare first appearance with settled rotation. In **Shadow Contact**, select a light, switch **Properties → Shadow Filter** between PCF and Contact hardening, then undo. The contact reference and paired run evidence above record the exact work used for comparison.

Phase 36 remains unapproved. The per-viewport Render Resolution controls remain pending under the existing UX contract. Historical Phase 35 strict single-view and whole-frame performance results and OD-11 remain **INCONCLUSIVE**. Formal performance qualification remains **SUSPENDED**. [Render Resolution contract](EDITOR_UX_DESIGN_CONTRACT.md#render-resolution)
