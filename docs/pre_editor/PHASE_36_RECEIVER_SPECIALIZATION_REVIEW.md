# Phase 36 linked PBR receiver remediation

**BLOCKED_BEFORE_READY.** The moving Warehouse recovered its published Phase 35 opaque GPU performance. Four-owner PCF still exceeds both its P50 and P95 limits in three hardware-matched pairs. The P95 increases were 0.0768, 0.0737 and 0.0697 ms against a 0.0500 ms allowance. The previous remediation’s median paired increase was 0.1218 ms. [Current paired results](../../logs/pre_editor/phase-36/receiver-specialization-02/matched-results.json) · [Previous remediation](PHASE_36_SHADER_PERFORMANCE_REMEDIATION.md)

## Comparison with published Phase 35

The comparison uses the ordinary Release Editor, its installed shader assets, the authored 274-entity Industrial Warehouse and the four-owner Shadow Contact fixture. Each fresh process settles for 10 seconds, records 18 stationary seconds and follows the same 160 camera movements. The fixed order reverses the builds in the middle pair. The physical viewport is 1,451 × 674, with unlimited FPS, High shadows, 16× MSAA and 16× anisotropy. The RTX 3070 Laptop GPU ran on AC with driver 610.88. The internal panel used 2,560 × 1,440 at 165 Hz for both builds. The external display remained at 3,840 × 2,160 and 60 Hz. [Frozen order, identities and admission rules](../../logs/pre_editor/phase-36/receiver-specialization-02/matched-plan.json) · [Device](../../logs/pre_editor/phase-36/receiver-specialization-02/device.txt) · [Display configuration](../../logs/pre_editor/phase-36/receiver-specialization-02/comparison-display.json)

The recorded gate uses the median of three paired differences. The allowed positive increments for P50, P95 and P99 are respectively the larger of 0.030 ms or 3%, 0.050 ms or 3%, and 0.100 ms or 5%. Both builds must meet the existing run-spread limits. Pairs must agree within 3% in median GPU clock and 3 °C in median board temperature.

| Opaque GPU workload | Phase 35 P50 / P95 / P99 (ms) | Candidate P50 / P95 / P99 (ms) | Paired P95 change / allowance (ms) | Result |
| --- | ---: | ---: | ---: | --- |
| Warehouse, stationary | 4.144 / 4.389 / 4.534 | 4.124 / 4.453 / 4.593 | +0.0645 / 0.1317 | Within all timing bands, two of three pairs clock-matched |
| Warehouse, moving | 4.508 / 4.891 / 5.132 | 4.484 / 4.821 / 5.163 | −0.0798 / 0.1467 | Pass for this opaque GPU workload |
| Four-owner PCF, stationary | 0.960 / 1.279 / 1.317 | 1.028 / 1.353 / 1.386 | +0.0737 / 0.0500 | Fail at P50 and P95 |
| Four-owner PCF, moving (supplementary) | 0.977 / 1.328 / 1.432 | 1.042 / 1.388 / 1.423 | +0.0297 / 0.0500 | P50 exceeds its 0.0300 ms limit |

Each percentile column is a median across processes. The paired-change column preserves pairing before taking the median. All 12 ordinary Editor processes completed. The internal panel returned to its original 60 Hz setting and both displays matched their initial configurations. [Per-process measurements and thermals](../../logs/pre_editor/phase-36/receiver-specialization-02/matched-results.json) · [Restored displays](../../logs/pre_editor/phase-36/receiver-specialization-02/restored-display.json)

Warehouse submitted 70 opaque draws while stationary and up to 72 during movement in both builds. Stationary shadow maps stayed cached. Camera movement refreshed the Directional maps. All three moving pairs met hardware admission. For stationary pair B, graphics clocks differed by 4.31% (1,567.5 versus 1,500 MHz), so the full three-pair stationary result remains unqualified. Both admitted stationary pairs met their individual P95 allowances. [Paired measurements](../../logs/pre_editor/phase-36/receiver-specialization-02/matched-results.json)

The four-owner scene has two Directional and two Point lights, all set to PCF, with 19 opaque draws. It uses the Profile receiver and the per-view light records. Its fixed-camera capture reproduced all 865,480 compared pixels. In the Warehouse comparison, 865,424 of 865,480 pixels matched exactly. Seventeen differed by more than two 8-bit channel values, with a maximum difference of four. These figures apply to the saved camera and the measured image region. [Warehouse reference](../../logs/pre_editor/phase-36/receiver-specialization-02/steady-final-warehouse-published-a/reference.png) · [Warehouse candidate](../../logs/pre_editor/phase-36/receiver-specialization-02/steady-final-warehouse-ordinary-a/reference.png) · [Four-owner candidate](../../logs/pre_editor/phase-36/receiver-specialization-02/steady-final-pcf-ordinary-a/reference.png)

| End-to-end observation | Phase 35 FPS / frame P95 / P99 (ms) | Candidate FPS / frame P95 / P99 (ms) | Opaque CPU submission P95, Phase 35 → candidate (ms) |
| --- | ---: | ---: | ---: |
| Warehouse, stationary | 133.56 / 12.107 / 12.191 | 134.85 / 12.108 / 12.232 | 0.406 → 0.611 |
| Warehouse, moving | 132.11 / 12.116 / 14.142 | 129.45 / 12.211 / 14.223 | 0.331 → 0.566 |
| Four-owner PCF, stationary | 256.01 / 7.669 / 8.068 | 253.16 / 7.982 / 8.090 | 0.233 → 0.230 |

Moving Warehouse frame P50 rose from 6.033 to 7.945 ms. Its paired opaque CPU submission P95 change was +0.203 ms. That scope includes calls into the driver. Its increase remains unattributed. The canonical Standard material visits six sampler slots, including an optional emissive slot for basic materials. The contribution of that extra visit was not timed independently. The stationary four-owner PCF regression persisted with zero shadow-map redraws and comparable CPU submission. [Frame and submission distributions](../../logs/pre_editor/phase-36/receiver-specialization-02/matched-results.json) · [Material binding loop](../../GEngine/src/Renderer/FrameSubmission.cpp#L428)

### Linked shader evidence

The driver returned two opaque fragment programs from the four-owner fixture. The inspector identified the actual injected variant definition and cross-checked the active legacy cube sampler. The Profile program declared 21 temporary vectors and contained 20 explicit-LOD texture instruction sites, eight gather sites and 67 buffer-load sites in the driver’s intermediate assembly. The complete receiver declared 32 temporary vectors. The earlier Phase 35 receiver remapped onto the same pool declared 21 and 22 in its two material schemas. Profile has recovered that static temporary count while its four-owner execution remains slower. Physical register allocation, spilling, executed texture instructions and occupancy remain unmeasured. The evidence narrows the remaining GPU work to the ordinary material and two-Directional/two-Point receiver path. [Current linked programs](../../logs/pre_editor/phase-36/receiver-specialization-02/linked-receivers.json) · [Earlier linked programs and isolations](../../logs/pre_editor/phase-36/receiver-remediation-01/receiver-isolations.json)

## Receiver and program lifetime

The built-in Standard material now has one opaque material interface and two linked receivers per graphics context. Both come from the same GLSL file. The Profile receiver handles independently owned Directional and Point maps, Directional Contact hardening, Point PCF and the single primary projected Spot lookup. A view with a Point Contact owner, additional projected Spot work or caller-owned legacy targets uses the complete receiver. Masked, transparent and custom materials keep their existing program path. The original derivative normal basis and the extended tangent, channel and emissive behavior remain selectable through the shared opaque interface. [Material provider](../../GEngine/src/Renderer/SceneRenderResources.cpp#L101) · [Receiver GLSL](../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag#L135) · [View selection](../../GEngine/src/Renderer/FrameSubmission.cpp#L2474)

The provider selects, links and reflects both program descriptions at material admission. The exact source generation owns the pair through the existing context cache. Draws borrow the selected program. In a compatible view the first two matching material groups exercise both receivers as part of their ordinary draws. A first view that already needs local Contact, or has just one matching group, exercises the other receiver once using at most three vertices and an empty scissor rectangle. The draw is included in submission counters. In the Point Contact trace this produced 20 first-frame draws and 19 thereafter. [Program ownership](../../GEngine/src/Assets/ShaderBackend.h#L17) · [First use](../../GEngine/src/Renderer/FrameSubmission.cpp#L2484) · [Changed files and input hashes](../../logs/pre_editor/phase-36/receiver-specialization-02/candidate-inputs.json)

The regular receiver omits Point blocker search, independent Spot page lookup and the legacy Directional and Point sampling paths at compile time. Both receivers retain the same BRDF, attenuation, shadow ownership and projection data. Interior Directional Profile and PCF kernels use four raw gathers for the original nine nearest-depth comparisons. Edge samples keep the existing nine-tap path. The Spot page keeps its linear sampling and the Point filter keeps its cube-direction offsets. [Directional and Point filters](../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag#L371) · [Complete source delta](../../logs/pre_editor/phase-36/receiver-specialization-02/receiver-changes.patch)

## First draw and filter edits

| Fresh ordinary process, three-run median | Warehouse Phase 35 → candidate | Four-owner PCF Phase 35 → candidate |
| --- | ---: | ---: |
| Launch to first observed scene presentation (s) | 3.373 → 3.544 | 3.225 → 3.340 |
| First opaque CPU submission (ms) | 404.979 → 415.795 | 406.871 → 408.239 |
| First opaque GPU timestamp interval (ms) | 3.959 → 197.121 | 1.182 → 399.671 |

Warehouse candidate pair B took 576.562 ms on first CPU submission and 4.080 s to first scene. The other two candidate submissions took 415.795 and 407.580 ms. First-presentation parity remains unestablished. [First-use samples and subsequent frames](../../logs/pre_editor/phase-36/receiver-specialization-02/first-use-timelines.json) · [Launch and scene times](../../logs/pre_editor/phase-36/receiver-specialization-02/matched-results.json)

The earlier single-program probe reduced first opaque CPU submission to 259.879 ms, with a cached four-owner PCF GPU P95 of 1.476 ms. It ran on the dual-display 60 Hz desktop. Its image matched every pixel of the retained reference region. This probe motivated the bounded specialization. The acceptance comparison uses fresh runs of both published Phase 35 and the ordinary candidate. [Single-program probe](../../logs/pre_editor/phase-36/receiver-specialization-02/kernel-first-use/matched-summary.json)

In the native Spot fixture, the complete and Profile programs finished linking before the first scene submission. Their individual link calls took 342.2 and 250.7 ms. The two first opaque draw calls took 221.7 and 171.9 ms on the graphics-owner thread. The opaque pass spanned 409.2 ms on the CPU and 408.3 ms between GPU timestamps. Delayed pass queries bracket the full draw sequence, including time when the driver can leave the device waiting for the next command. The division among driver compilation, queue idle time and device execution inside these intervals remains unresolved. [Native call trace](../../logs/pre_editor/phase-36/receiver-specialization-02/leases-first-spot-hard-02/receiver-events.csv) · [Pass timestamps](../../logs/pre_editor/phase-36/receiver-specialization-02/leases-first-spot-hard-02/passes-1.csv)

Phase 35 itself recorded ordinary first-pass GPU intervals of 3.11, 3.13 and 441.49 ms across three processes. Its two observed opaque links took 317.7 and 300.5 ms before rendering. This history and the new native trace support reporting first presentation, CPU submission and paired GPU timestamps independently. [Published Phase 35 first-draw review](PHASE_35_FIRST_DRAW_REVIEW.md)

| Initially active light | First change through end of CPU submission | Return to original filter | Shader stage compilations / links / shadow draws on either edit |
| --- | ---: | ---: | --- |
| Spot, Hard → Contact hardening | 1.159 ms | 0.935 ms | 0 / 0 / 0 |
| Point, Contact hardening → Profile | 1.119 ms | 0.968 ms | 0 / 0 / 0 |

Both observers undid the edits, closed normally and preserved the source scene hashes. The ordinary Editor reproduced all 865,480 reference-region pixels in both local Contact fixtures. The first diagnostic launch stopped while opening its timing output directory, before scene submission. Its failed record is retained. [Spot edits](../../logs/pre_editor/phase-36/receiver-specialization-02/leases-first-spot-hard-02/spot-lease.csv) · [Point edits](../../logs/pre_editor/phase-36/receiver-specialization-02/leases-first-point-soft/spot-lease.csv) · [Image comparisons](../../logs/pre_editor/phase-36/receiver-specialization-02/local-contact-images.json) · [Initial observer exit](../../logs/pre_editor/phase-36/receiver-specialization-02/leases-first-spot-hard/session.json)

## Ordinary delivery and phase disposition

| Installed Release file | SHA-256 |
| --- | --- |
| `C:/dev/GEngine-pre-editor/bin/Release/GEngineEditor/GEngineEditor.exe` | `94ca05f202441e99693f9e7c114300cde2ef68c647a563c22b7a8c28f880d9d2` |
| `C:/dev/GEngine-pre-editor/bin/Release/assets/Shaders/pbr_cascade_shadow.frag` | `62af215cf89d5e011c3e2081e0b009018ab0af8f8a1be1d40f6f647e3376d46c` |

The Release x64 solution targets GEngineEditor and RigidBodySimulation built in 6 min 55.54 s with zero warnings and errors. Final shader staging completed in 4.53 s with zero warnings and errors. The ordinary Release RBS loaded the Jolt distance-chain scene and closed through its native window with exit code 0. [Release compilation](../../logs/pre_editor/phase-36/receiver-specialization-02/release-paired.log) · [Final staging](../../logs/pre_editor/phase-36/receiver-specialization-02/release-integrated.log) · [RBS compatibility](../../logs/pre_editor/phase-36/receiver-specialization-02/rbs-compatibility/smoke.json)

The same Debug x64 targets built in 5 min 54.73 s with zero errors and zero actionable first-party warnings. MSBuild reported 928 external C4996 warnings. All originated in MSVC iterator headers while compiling the bundled spdlog/fmt code that uses deprecated checked iterators (STL4043). The Debug and Release staged fragment shader hashes matched the measured source. [Debug compilation and warning summary](../../logs/pre_editor/phase-36/receiver-specialization-02/debug-integrated.log) · [Candidate identities](../../logs/pre_editor/phase-36/receiver-specialization-02/candidate-inputs.json)

**Phase 36 stays open.** The Render Resolution controls are specified in the Editor UX contract. Their implementation remains gated on restoring existing PCF performance. The candidate uses the existing viewport dimensions and accepted quality options. The historical Phase 35 strict single-view and whole-frame findings and OD-11 remain **INCONCLUSIVE**. Formal performance qualification remains **SUSPENDED**. [Render Resolution specification](EDITOR_UX_DESIGN_CONTRACT.md#render-resolution)
