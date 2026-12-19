# Admission, replacement and measured cost

[Owner review](../STATIC_LIGHTING_VISIBILITY_OWNER_REVIEW.md) · [Numerical comparisons](COMPARISONS.md) · [Method](SAMPLING.md) · [Reproduction](README.md)

**A requested lighting size is no evidence of a safe allocation.** The experimental reader has no 32, 64, 128 or 256 MiB lighting ceiling. The original [GELM policy](../../../GEngine/src/Renderer/StaticLightingPolicy.h) remains in the approved product for recovery. Its existing input reader and accepted settings still load each control. The trial has its own file and admission path. Both paths share the same live lighting count and [managed device accounting](../../../GEngine/src/Core/GpuMemoryBudget.cpp). The old threshold still triggers protection for growth of unrelated resources. The trial applies the reserve even for small payloads.

## What fitted in the actual Sponza viewport

The first [Fountain attempt](../../../logs/pre_editor/static-lighting-visibility/sPrimary/trials.txt) had 1,306,632,192 bytes of current device availability. After a 1,073,741,824-byte reserve it could safely transfer one contiguous payload of at most **116,445,184 bytes** including room for one transient copy of that payload. The 109,865,476-byte panel field fitted. The 137,645,676-byte union was refused before allocation. The [second camera](../../../logs/pre_editor/static-lighting-visibility/sAisle/trials.txt) also refused the union. Neither refusal produced a union frame.

The indexed version at four bins per metre needed [119,794,960 bytes](../../../logs/pre_editor/static-lighting-visibility/sGrid/record.json). Two bins per metre still needed [116,580,536 bytes](../../../logs/pre_editor/static-lighting-visibility/sGrid2/record.json). Both exceed that first observation. This is arithmetic using the measured pressure. I did not infer a successful allocation from the smaller index.

### A transaction over two independent stores

1. Validate the generation, map, input hashes, stream, ranges, header, block limits, available bindings, forecast and pressure. A missing pressure reading refuses the trial. Use the lower of current device availability and dedicated bytes less managed allocations.
2. Keep every resident reader charged. Require space for the complete incoming data plus the larger transfer and the one-eighth device reserve. Upload coefficients and geometry separately, larger first. For **each** store recheck its own bytes and an equal transient copy above the reserve. Reserve before allocating, read back every byte and wait for the transfer to complete before starting another.
3. Recheck pressure and combined reservations. Bind the pair as one provisional generation only after both have succeeded. Capture the actual result. Accept it or restore the old generation. A failed first or second operation leaves the previous generation available. Drain GPU reads before deleting the retired storage and releasing its charge.

[Pair loader](split_store.inl) · [Layout validation](grid_guard.inl) · [Release linkage](split_interface.py) · [Reader](split_shader.py) · [Observed transfers](../../../logs/pre_editor/static-lighting-visibility/sFull2/parts.txt) · [Transactions](../../../logs/pre_editor/static-lighting-visibility/sFull2/trials.txt) · [Audit](../../../logs/pre_editor/static-lighting-visibility/sOpenAudit/results.json)

With 1,304,862,720 bytes available, the preflight had **15,830,548 bytes** left after allowing for 77,644,672 coefficient bytes, 60,001,004 geometry bytes, the larger transient copy and the reserve. The measured post-transfer availability was 1,167,171,584 bytes. Live lighting grew from 65,915,596 to 203,561,272 bytes. The original maps, authored materials and Editor targets stayed resident. A second copy of this entire trial could not fit with that first trial still live at this observed pressure. A production replacement must refuse or defer under those conditions.

An interruption after the first store restored the incumbent's managed and lighting counts. The rollback resolve matched the original single-store control byte-for-byte. Comparing to the split program's own initial frame, 166 pixels differed with a maximum channel delta of .0004883 and linear Y MAE below 9 × 10⁻¹⁰. Final release also restored the original byte counts. The successful wide upload included file checks, CPU copies, GL allocation, readback and waits and took 333 ms. Recovery took 15.2 ms. This synchronous experiment would interrupt interactive editing.

## Runtime interpretation

The [timing instrument](timed.py) records a fixed camera in the private Release x64 Editor on the Ryzen 9 5900HX and RTX 3070 Laptop 8 GiB. It discards 120 intervals and uses the next 2,000 consecutive starts within each closed QPC window. FPS is the reciprocal of the mean interval. P95 and P99 use nearest ranks in milliseconds. Opaque is the mean available GPU timestamp interval for the opaque pass. Timings exclude scene opening, capture, replacement and warm-up. Board-wide memory snapshots include desktop and driver use. Managed GPU bytes, lighting payloads and peak process working sets measure different quantities.

| Sponza Fountain | FPS | P95 | P99 | Opaque ms | Board MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Original fragment and projection](../../../logs/pre_editor/static-lighting-visibility/sBase2Timing/summary.json) | 171.31 | 6.4978 | 6.7920 | 4.7883 | 6,769 |
| [Wide, per sample](../../../logs/pre_editor/static-lighting-visibility/sWideTimeTiming/summary.json) | 65.87 | 16.7863 | 17.4908 | 13.9868 | 6,907 |
| [Indexed program with field off, before](../../../logs/pre_editor/static-lighting-visibility/sTimeTiming/summary.json) | 86.76 | 12.5157 | 13.2996 | 10.3936 | 6,774 |
| Indexed, per sample | 69.05 | 15.7281 | 16.5707 | 13.3387 | 6,889 |
| Indexed program with field off, after | 79.11 | 13.8629 | 14.3649 | 11.4129 | 6,813 |

Each row has 2,000 opaque timestamps. Even disabling the field leaves the sample-frequency shader compiled. The cost of changing the program is larger than the incremental lookup cost in these observations. The index reduces storage by 13.0%. The [query replay](../../../logs/pre_editor/static-lighting-visibility/sIndexCheck/result.json) found no changed address or weight. On average the 4 × 4 mask reduces 33.10 coarse candidates to 8.70 with 5.41 actual triangle tests. The indexed and wide timing captures [both reproduce the same full HDR bytes](../../../logs/pre_editor/static-lighting-visibility/sSecondAudit/results.json) as the individual-sample diagnostic. This is useful evidence for the layout. Changes in temperature, frequency and driver scheduling limit speed attribution. Device snapshots span 76–87 °C and 1,215–1,440 MHz. This is a large regression relative to the original program regardless of those small differences.

The original timing run has a valid closed clock, pass file and exit code but lacks exit accounting. The [SDL lifetime check](../../../logs/pre_editor/static-lighting-visibility/clockLog/lifetime.json) reproduces one environment lookup overwriting the preceding path. The [private timing object](memory_trace.py) copies the path before the next lookup for subsequent measurements. No allocation behavior changed. Do not infer zero live bytes from the missing file.

## Decision boundary

These development measurements do not establish whole-frame presentation, stress qualification, production hot swap, cancellation under all loads or recovery on an unknown device. Retain the [measurement decision](../../../logs/pre_editor/phase-43/calibration-03/measurement-disposition.md) and [roadmap](../proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md). The four fixed Sponza Day and Night and Bistro Interior and Exterior workloads retain 32 contributing lights, six independent shadow owners, motion, dirty shadows and strict non-regression. Retain ≥60 FPS, P95 ≤16.67 ms, P99 ≤20 ms, physical 1920 × 1080, 4× MSAA, 16× AF and High shadows. The separate Recovery comparison retains ≥95% of baseline FPS and at most the greater of 5% or .2 ms P95 growth and of 5% or .5 ms P99 growth. All earlier misses and scoped exceptions stand. No timing or visual exception is requested.

## Optional High Fidelity target

The Owner permits a separate target of **at least 30 FPS** for High Fidelity if the additional work produces a substantial, Owner-accepted visual improvement. The proposed presentation limits are P95 ≤33.33 ms and P99 ≤40 ms. Standard remains the default and retains the requirements above. A high-cost variant can clear the development timing comparison without qualifying either the image or the product. The original single-sample-frequency program remains separately compiled for Standard. Disabling a branch inside a sample-frequency program would have sacrificed much of its performance.

### Bistro Frontage

| Release observation | FPS | P95 | P99 | Opaque ms | Board MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Original program](../../../logs/pre_editor/static-lighting-visibility/bBaseTimeTiming/summary.json) | 101.53 | 11.4573 | 13.2232 | 4.8586 | 5,317 |
| [Indexed opaque](../../../logs/pre_editor/static-lighting-visibility/bTimeTiming/summary.json) | 55.50 | 20.0136 | 20.6974 | 15.9351 | 5,581 |
| [Wide plus masked diffuse](../../../logs/pre_editor/static-lighting-visibility/bMaskTimeTiming/summary.json) | 42.99 | 24.8334 | 25.6826 | 18.1542 | 5,652 |
| [Wide plus masked sample and rough response](../../../logs/pre_editor/static-lighting-visibility/bCoverageTimeTiming/summary.json) | 38.65 | 27.4221 | 28.2118 | 16.5291 | 5,647 |

Snapshots here use the reading immediately before each interval. All 2,000 opaque timestamps arrived in each row. Opaque time alone omits the masked pass. The last trial spent [771.5 ms](../../../logs/pre_editor/static-lighting-visibility/bCoverageTime/trials.txt) checking and installing a 343,119,480-byte stream beside 32,962,160 bytes of existing lighting. It recorded 5,200,169,336 peak managed bytes, 2,486,018,048 bytes of device availability after admission, 46.6 ms for explicit release and zero live bytes on exit. This already leaves room in the optional development target for the demonstrated reduction in leaf and contact errors. The result is specific to that frame and equipment.

The [indexed Editor package](../../../logs/pre_editor/static-lighting-visibility/bHQ/companion.json) retains the 123,881,936-byte masked store and reuses the smaller opaque index. The three payloads total **315,497,492 bytes**. The largest-first schedule needs a transient peak of **380,113,112** additional bytes above the simultaneous residents and the protected reserve. This exceeds every former lighting tier even without the incumbent. [The CPU checks](../../../logs/pre_editor/static-lighting-visibility/qCheckB/control.log) cover truncation, bad ranges, nonfinite data and a held generation. They do not measure GPU residency.

## Paired World Settings runs

At the fountain I changed only the Lighting Quality row and timed the same camera on both sides. Standard ran first. The [2,000 consecutive intervals per selection](../../../logs/pre_editor/static-lighting-visibility/qS2Timing/summary.json) exclude opening, the switch itself and first-use shader work. The [clock audit](resource_report.py) recounts the frame boundaries from the raw QPC ticks.

| Sponza | FPS | P95 ms | P99 ms | Worst ms | Mean opaque ms | Board MiB at start |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Standard | 155.40 | 9.0019 | 9.8974 | 11.8900 | 4.4368 | [6,849](../../../logs/pre_editor/static-lighting-visibility/qVisits/qS2/device-Standarda.txt) |
| High Fidelity | 46.43 | 23.0976 | 23.7489 | 24.8435 | 20.4247 | [6,959](../../../logs/pre_editor/static-lighting-visibility/qVisits/qS2/device-Higha.txt) |

Neither interval has a frame above its proposed P95 time. This is a short interval on one hot laptop GPU, 84–86°C, with graphics clocks changing. Neither CPU frame starts nor GPU timestamps measure final delivery to the display. The original presentation and relative qualification requirements for Standard still apply. High Fidelity meets its proposed timing window here. Accepting its visual tradeoff remains an Owner decision.

The [application counters](../../../logs/pre_editor/static-lighting-visibility/qVisits/qS2/gpu-memory.csv) report 6,512,319,504 peak managed bytes, 5,368,709,040 of textures, 335,544,320 for shadows, no allocation refusal and zero live bytes at exit. The new stores add 129,372,108 bytes or 123.38 MiB. Total live lighting reaches 195,287,704 bytes. The [two verified loads](../../../logs/pre_editor/static-lighting-visibility/qVisits/qS2/GEngine.log) required room for 131,469,260 bytes above the full 1,073,741,824-byte reserve. Available memory ended at 1,212,719,104 and 1,207,279,616. The difference between board snapshots is not an allocation ledger. The first use took several seconds while the driver realized both opaque variants. Treat that as a switching cost, separate from steady-state rendering.

### Revised support on the same GPU

With the final Sponza package the [paired intervals](../../../logs/pre_editor/static-lighting-visibility/qS3Timing/summary.json) each have 2,000 samples and 137 opaque draws per frame. Graphics clocks and temperature changed between the two intervals. These figures are indicative steady costs, with no inference from sub-millisecond differences between visits.

| Sponza | FPS | P95 ms | P99 ms | Worst ms | Mean opaque ms | Board MiB at start |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Standard | 158.44 | 8.7599 | 9.2110 | 10.1839 | 4.4573 | [6,835](../../../logs/pre_editor/static-lighting-visibility/qVisits/qS3/device-Standarda.txt) |
| High Fidelity | 45.47 | 23.8379 | 24.5866 | 25.2639 | 20.8678 | [6,977](../../../logs/pre_editor/static-lighting-visibility/qVisits/qS3/device-Higha.txt) |

[Three stores](../../../logs/pre_editor/static-lighting-visibility/qVisits/qS3/GEngine.log) cost 147,416,256 bytes. At transfer the companion needs 149,513,408 bytes above the full reserve. Total lighting reaches 213,331,852 bytes. Before and after readings on the first load were 1,246,011,392 and 1,209,180,160 bytes. At the second load the initial margin above the admission test was just 17,840,960 bytes. Additional applications or another view can change that result. [Managed peak](../../../logs/pre_editor/static-lighting-visibility/qAuditS3/audit.json) reached 6,530,363,652 bytes with no refusal or live residue at exit.
