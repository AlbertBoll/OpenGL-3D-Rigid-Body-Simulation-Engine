# Bistro Night · Stage 2A

**19 December 2026 · Compact visibility and materials delivered as an opt-in.** At 4× the two passes together took **5.73 ms stationary and 5.76 ms moving**. Both beat the approximate 9 ms design budget. **30 FPS remains unmet in both groups.** Existing lighting and reflections still cost more than 200 ms combined.

[Compare native captures](STAGE_2A_COMPARE.html) · [Release measurements and checks](stage2a/README.md) · [Owner policy](OBJECTIVES.md) · [Decisions](ARCHITECTURE_DECISIONS.md)

## Matched Release results

RTX 3070 Laptop, driver 610.88, OpenGL 4.6, native 1920 × 1080, Full textures and geometry, 16× AF, existing shadows, six-pass data and +8 EV Filmic. Each pair below reads **stationary / moving**. These are means over the same 12 hold and 24 navigation intervals in six focused windows. Frame intervals include Editor UI and presentation. The [full route](ARCHITECTURE_FEASIBILITY_REPORT.md#measured-full-workloads) remains a separate qualification.

| Cost per frame | [4× replay](../../../logs/pre_editor/realtime-lighting/field1/ledger.json) | [4× compact](../../../logs/pre_editor/realtime-lighting/va4x3/results.json) |
| --- | ---: | ---: |
| Visibility GPU ms | 10.25 / 8.74 | 1.03 / 0.96 |
| Material GPU ms | 27.76 / 24.21 | 4.70 / 4.81 |
| **Combined GPU ms** | **38.02 / 32.95** | **5.73 / 5.76** |
| Opaque and masked GPU ms including setup and prepass, excluding transport | 38.49 / 33.41 | 6.27 / 6.20 |
| Opaque and masked draw submissions | 2,963.5 / 3,385.4 | 721.5 / 814.9 |
| Lighting GPU ms | 148.55 / 146.63 | 135.56 / 129.91 |
| Reflection GPU ms | 75.30 / 111.14 | 82.14 / 129.95 |
| **Whole Editor frame ms** | **262.79 / 294.82** | **224.31 / 267.40** |

Combined cost fell **84.9% / 82.5%**. The terrace fell from 48.85 to 5.50 ms and the window turn from 49.91 to 5.12 ms. All six windows improved here. Complete frames improved in five. On the street, reflection cost grew from 138.32 to 196.83 ms and the frame rose from 351.14 to 361.34 ms. Retain that adverse case for transport work.

The [replay control](../../../logs/pre_editor/realtime-lighting/vaCounts/results.json) reported 27.16M / 23.79M material fragment invocations including raster overhead. Compact issued 4.64M / 4.73M actual material evaluations, including rejected center tests, for 8.29M / 8.17M covered samples. That is **44.1% / 42.1% fewer evaluations than one per covered sample**. GL fragment statistics and explicit compute job counts measure different work.

## Selected architecture

One architecture was sufficient. [Frame submission](../../../GEngine/src/Renderer/FrameSubmission.cpp) selects the new path with `GENGINE_COMPACT_VISIBILITY=1` in a build containing the new shader assets. The ordinary installation, default 4× setting and six-pass implementation remain intact.

- Rasterize each opaque and masked group once after the existing optional depth prepass. Preserve depth ties, sample interpolation, cutout tests and original coordinates. A 32-bit sample stores triangle plus facing. Disjoint ranges identify each mapped instance. Zero denotes background.
- [Reconstruct](../../../GEngine/include/GEngine/Assets/Shaders/compact_material.comp) perspective-correct attributes on 8×8 tiles from the original mesh. Use analytic gradients, the published texture samplers and tangent frame. Share a center evaluation only on a single-owner opaque, non-emitting interior with roughness ≥0.48. Refine sharp, masked, emitting and mixed samples separately. Keep individual position, view, horizon and transport evaluations. This follows the [visibility buffer](https://jcgt.org/published/0002/02/04/paper.pdf) and [decoupled sampling](https://research.nvidia.com/publication/decoupled-sampling-graphics-pipelines) approach.
- [Drain bounded scratch storage](../../../GEngine/src/Renderer/CompactVisibility.inl) in 128-column regions, with 15 material and 30 transport dispatches. Geometry is never resubmitted for these regions. The independent consumers receive FP32 position, side, normals, view, roughness, F0, diffuse and emission. The seventh plane carries secondary light.

**Memory.** Scratch fell from 253.13 to 91.21 MiB, saving **161.91 MiB**. Managed peak fell from 6,336.58 to 6,172.98 MiB. Board peak fell from 6,925 to 6,768 MiB in the matched runs. Final 4× admission found 255.60 MiB above the 1,024 MiB reserve. The [lifetime log](../../../logs/pre_editor/realtime-lighting/vaConfirm/console.log) records admission and retirement of 95,642,512 bytes and 2,146 handles. All completed comparisons reported zero budget refusals and zero managed bytes at exit. Board sampling at 100 ms cannot exclude shorter peaks.

## Matched anti-aliasing

All variants used the same compact architecture. The two lower rates also reduce the number of current-frame transport strata. Their frame gains include that change. The experimental [SMAA High](https://github.com/iryoku/smaa) passes run on the resolved display before UI. The native hybrid reduces smoothing across narrow ridges to protect small highlights. It avoids unvalidated motion and disocclusion history. No temporal reuse, upscaling, frame generation or SDK integration was used.

| Configuration | Material jobs M | Visibility + material ms | Whole frame ms | Board peak MiB | Edge error | Detail | Motion error |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Six-pass 4× reference | see control | 38.02 / 32.95 | 262.79 / 294.82 | 6,925 | 0 | 100% | 2.982 |
| **Compact 4×** | 4.64 / 4.73 | 5.73 / 5.76 | 224.31 / 267.40 | 6,768 | 0.62 | 99.7% | 2.992 |
| [2× + SMAA](../../../logs/pre_editor/realtime-lighting/va2x3/results.json) | 2.94 / 2.96 | 3.27 / 3.14 | 142.61 / 180.91 | 6,685 | 10.18 | 78.8% | 3.191 |
| [Native SMAA](../../../logs/pre_editor/realtime-lighting/va1x3/results.json) | 2.07 / 2.04 | 1.99 / 1.91 | 101.69 / 137.67 | 6,610 | 9.21 | 86.0% | 3.194 |
| [Native hybrid](../../../logs/pre_editor/realtime-lighting/vaHybrid3/results.json) | 2.07 / 2.04 | 2.00 / 1.95 | 101.55 / 137.78 | 6,612 | 9.37 | 90.6% | 3.245 |

[Ten matched views](../../../logs/pre_editor/realtime-lighting/vaQuality3/quality.json) measure edge RGB error in display codes and high-frequency luminance amplitude against the reference. Motion error compares signed RGB changes to Cycles on four short camera steps. This gives a local stability check. Long navigation, cuts and disocclusion remain unqualified.

**Keep 4×.** Its proposed Night compromise is sharing texture work on coherent rough interiors. RGB error averaged 0.257 codes against the reference. Relative HDR L1 averaged 0.084%. RGB error to Cycles was 3.792 versus the reference’s 3.764. Isolated differences remain, including a 163-code maximum on close metal. No lower-rate AA change is recommended. Final Owner visual review remains required.

## Preservation and next requirements

Sponza, Bistro Day and Sun Temple matched paired HDR and display captures, draw counts, mesh bytes and texture bytes in the retained checks. Mean frame times were 10.78 → 10.65, 14.85 → 14.73 and 5.25 → 5.18 ms, respectively. [Check details](stage2a/README.md#protected-scenes) include a cold Sponza mismatch and Sun Temple timing variability, including an increase in P95. These are focused holds.

**Stage 2B requires separate authorization.** Target roughly 8.5 ms for current-frame lighting including preparation. Consume the existing side and surface records. Separate spatial visibility and colored incident radiance from the material response. Evaluate bounded light groups, LTC or other finite-area approximations against the original leaves. Measure contact boundaries, signs, dark recesses, leakage, motion, overflow, allocations and full-frame cost. Use the original six-pass data. Even eliminating lighting alone would leave reflection cost above the complete frame budget. The [Stage 2C policy](ARCHITECTURE_DECISIONS.md#owner-revision-for-stage-2a-and-successors) permits a ray-free solution. Neither stage has started.

The published checkpoint remains `d4a473bc5f2f5a5860588bf5fe36487434e02a81`. Phase 43 remains **REJECTED & UNPUBLISHED**.
