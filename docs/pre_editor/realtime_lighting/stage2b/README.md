# Stage 2B verification guide

[Stage report](../STAGE_2B_REPORT.md) · [Native comparison](../STAGE_2B_COMPARE.html) · [Evidence directory](../../../../logs/pre_editor/realtime-lighting/) · [Preceding build](../stage2a/README.md)

## Selecting the local path

The ordinary installed Editor stays at its original version. A new build uses [the asset manifest](../../../../tools/runtime_assets.json), including [compact_lighting.comp](../../../../GEngine/include/GEngine/Assets/Shaders/compact_lighting.comp). Enable both process-local switches before startup.

```powershell
$env:GENGINE_COMPACT_VISIBILITY = '1'
$env:GENGINE_COMPACT_LIGHTING = '1'
```

Leaving the second switch unset gives the compact Stage 2A evaluator when eligible. Leaving both unset retains the ordinary default. No persistent user settings or UI were added. The successful log contains `Compact lighting active (VDC3)`, the allocation sizes and eventual `Compact visibility retired`. For the recorded Release run the compact total was 232,874,928 bytes, including 95,642,512 for Stage 2A. The scene contained 1,591 resident draws, 2,832,120 triangles and 2,146 resident handles.

[Frame submission](../../../../GEngine/src/Renderer/FrameSubmission.cpp) saves and restores the additional SSBO binding only for the compact pass. [CompactVisibility.inl](../../../../GEngine/src/Renderer/CompactVisibility.inl) adds admission, shader preparation, storage, dispatch, barriers and retirement. The existing field reader and reflection kernel come from the unchanged [reference shader](../../../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag). As in Stage 2A, the compute source adapter specializes storage addressing in memory. Recheck those substitutions if the reference shader changes.

The fast path requires the Stage 2A static reflected-field, geometry, texture and bindless contracts, 4× coverage, VDC3 colored apertures, a 32-wide compute subgroup with ballot and shuffle, height ≤2,048 and a large enough SSBO block. The packed index uses 21 bits per cache slot and two spare 11-bit parts for the 128-column stripe location and coverage mask. Test eligibility by resource capabilities. No scene-name test selects the renderer. A missing lighting capability keeps ordinary compact evaluation. If the compact path itself cannot be admitted, existing rendering handles the scene. A driver or compilation error remains an error.

## Capacity and lifetime

- Each stripe starts with cleared claims and counts. A bounded eight-slot probe uses atomic compare-and-swap to lock a physical site for this stripe. A hit requires the same completed ID. A winner schedules at most one refill per slot. Keys and incident records are immutable between fill and reconstruction. Shader storage barriers order the passes. A buffer-update barrier orders the next clear. Image barriers protect material, secondary and final color accesses.
- At most 196,608 new sites and 98,304 dual-stencil entries are stored per stripe. A full refill list diverts the entire affected shading queue to per-lane integration. Failed probes and excess contact entries take the same complete path for their groups. No missing slot becomes black light. A shader cannot read an unfilled indirect address after a failed reservation.
- A coverage sample belongs to at most one group and one refinement. Three 8-byte records per group grow forward and one 8-byte entry per refinement grows backward. Even a stripe of all distinct and then all refined samples fits. The maximum at native height is 552,960 samples per stripe. The retained implementation carries no unsolved work between stripes.
- [Traffic](traffic.py) counts unique claims, new fills, misses and refinements only at capture readback. The counters themselves are present during timing. Results include both GPU work and all storage. There is no full-field conversion or extra bake. Rebuild and fence retirement follow the enclosing immutable field, mesh, material, sample-count and viewport lifetime.

## Evidence

All paths below are relative to the local [evidence directory](../../../../logs/pre_editor/realtime-lighting/). Outputs are separate from the installed project and Editor. The private observers are diagnostic binaries. They are not deployment packages.

- [runner.py](runner.py) preserved the uncommitted [entry identities](../../../../logs/pre_editor/realtime-lighting/lbEntry/files.json). It reused the exact Stage 2A development Release observer, precompiled header, runtime assets and link inputs, recompiled the changed submission unit and linked isolated copies. `lbControl` binds the pre-change unit. [lbFinal](../../../../logs/pre_editor/realtime-lighting/lbFinal/identity.json) records the delivered source and observer identities. Generated capture counters and clocks exist only in private copies. The first lead-in full-cache clear is an extra diagnostic operation outside all six timing windows.
- [release.py](release.py) compiled the actual production `FrameSubmission.cpp` with the existing Release PCH and compiler flags, without observer code or the observer include directory. The [object and response file](../../../../logs/pre_editor/realtime-lighting/lbProductionTU/production.json) are isolated. This is a translation-unit check. The timing and image evidence comes from the linked Release probes.
- [distribution.py](distribution.py), [screen.py](screen.py), [packet.py](packet.py), [basis.py](basis.py) and [risk.py](risk.py) reuse the verified Stage 1 `field3` surface lattice on eight views with the actual field and recorded secondary term. The 8×8 blocks cover 130,560 positions per view with four lanes. [Cut](../../../../logs/pre_editor/realtime-lighting/lbMoments/study.json), [finite cap](../../../../logs/pre_editor/realtime-lighting/lbFinite/study.json), [parallel integration](../../../../logs/pre_editor/realtime-lighting/lbPacket/study.json) and [binning](../../../../logs/pre_editor/realtime-lighting/lbBasis/study.json) are shader studies. Only integrated Editor runs support the pass and frame claims. [compile.py](compile.py) also checked all four expanded programs in a hidden OpenGL context.
- [compare.py](compare.py) checks camera and settings correspondence, hashes, finite nonnegative HDR and displayed RGB, and writes [per-view and local errors](../../../../logs/pre_editor/realtime-lighting/lbFinal4x/quality.json). RGB errors are mean absolute differences in 8-bit display channels. Pixel tails threshold the maximum absolute channel. Relative HDR L1 is the mean absolute linear RGB error divided by the mean reference value per view. Summary values weight views equally. The worst code is the maximum across all views.
- Edge detail uses the magnitude of the luminance residual after Gaussian filtering at σ 1.35, on reference residuals above 20. Dark pixels have maximum reference channel ≤32 and hot pixels exceed 220. [local.py](local.py) uses eight-connected components of changes from the Stage 2A control. The five matched pan poses give four signed RGB changes compared with the corresponding reference changes. These tests do not cover every possible disocclusion.
- [confirm.py](confirm.py) tests reuse with reversed capture order, disables Stage 2B in the same build and checks capacity fallback by changing only the accepted miss count to one in a private shader copy. The [final results](../../../../logs/pre_editor/realtime-lighting/lbFinal4x/results.json) retain all per-frame observations, including warm-up, separate from the selected means.

## Legacy checks

[legacy_evidence.py](legacy_evidence.py) retains the [individual paired results](../../../../logs/pre_editor/realtime-lighting/lbFinal4x/legacy.json), including failed equality checks. [Stage 2A legacy.py](../stage2a/legacy.py) supplies the unchanged camera, settings, frame-clock and readback checks. Each hold has 200 settling frames and 1,000 measured intervals. C means the archived local Stage 2A control, F means the final candidate. Columns are always control → candidate. The two independent runs in each row took place in the order shown.

| Scene and order | Mean ms | P95 ms | Opaque + masked GPU ms | Managed peak MiB | Board peak MiB | Unequal display / HDR pixels |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Sponza C then F | 10.49 → 10.56 | 11.42 → 11.49 | 9.411 → 9.473 | 5,252 → 5,252 | 5,884 → 5,880 | 11 / 248 |
| Sponza warm C then F | 10.51 → 10.59 | 11.47 → 11.49 | 9.436 → 9.509 | 5,176 → 5,176 | 5,806 → 5,804 | 3 / 48 |
| Sponza F then C | 10.86 → 10.62 | 11.75 → 11.58 | 9.744 → 9.537 | 5,176 → 5,176 | 5,799 → 5,801 | 3 / 35 |
| Bistro Day C then F | 14.59 → 15.07 | 15.54 → 16.08 | 14.155 → 14.628 | 5,042 → 5,040 | 5,694 → 5,690 | 0 / 0 |
| Bistro Day F then C | 14.57 → 14.52 | 15.14 → 15.52 | 14.140 → 14.084 | 5,040 → 5,040 | 5,693 → 5,693 | 0 / 0 |
| Sun Temple C then F | 5.64 → 5.80 | 6.97 → 7.09 | 1.947 → 1.912 | 2,773 → 2,773 | 3,396 → 3,396 | 0 / 0 |
| Sun Temple F then C | 5.22 → 5.22 | 6.04 → 6.23 | 1.912 → 1.911 | 2,773 → 2,773 | 3,398 → 3,396 | 0 / 0 |

Draws matched at 118, 754 and 303 per scene respectively. No compact activation, allocation refusal or managed bytes at exit. Sponza's first and warm pairs failed the strict comparison. A reverse hold also differed. The same capture hashes recur across the two builds in different runs. Its three runs per build include two in the original order and one reversed. The measured changes in means and tails do not demonstrate exact legacy performance equivalence. Preserve the variation for future comparisons.

## Recheck the saved outputs

Run from the worktree root with the local Python environment and assertions enabled. These commands read the existing records without launching an Editor. The two image reductions expect the retained JSON records and original capture files to be present.

```powershell
$study = 'docs/pre_editor/realtime_lighting/stage2b'
& C:/Python/venv/Scripts/python.exe -B -E -s "$study/verify.py" --protected
& C:/Python/venv/Scripts/python.exe -B -E -s "$study/release.py" check lbProductionTU
& C:/Python/venv/Scripts/python.exe -B -E -s "$study/compare.py" lbFinal4x
& C:/Python/venv/Scripts/python.exe -B -E -s "$study/local.py" lbFinal4x
```

[verify.py](verify.py) verifies the source and deployed probe assets, recomputes integrated ledgers, traffic and legacy metrics, checks the three confirmation records and verifies local image availability. Its protected-input check runs the historical reader and requires exactly the two known working-source differences. The historical reader itself exits nonzero because those bytes changed. That outcome is preserved. The guard also verifies the original installation, review record and protected project products.

To reproduce fresh measurements on the same hardware, use unique empty destinations through `runner.py build <build>`, then `runner.py run <build> <run>` followed by `compare.py <run> --png` and `traffic.py <run>`. Do not repeat the entry snapshot. The archived control and the ordinary installed Editor are independent of the new process-local switches. The inherited primary launch reserves 7 GiB beyond the 20 GiB disk floor. Five-pose checks and additional legacy holds with existing populated profiles reserve 5 GiB extra. Room and board checks apply throughout. All persistent lighting storage is counted at admission.

The early development captures and failed setup attempts remain separate. Only completed runs with matching cameras, settings, ordered timestamps, image lengths and clean shutdown contribute to the tables. The first aperture-frequency diagnostic initialized its minimum angle ratio too low. Use the [corrected counts](../../../../logs/pre_editor/realtime-lighting/lbRiskFinal/risk.json). Its columns are blended contacts, lane counts above cap fractions 0.025, 0.05, 0.125 and 0.25, second cap above 0.025, and first-threshold cases near the horizon. These are sparse per-lane diagnostics at actual receivers and cannot replace the production traffic counters.
