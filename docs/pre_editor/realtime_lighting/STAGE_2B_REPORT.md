# Bistro Night · Stage 2B

**19 December 2026 · Delivered locally as an opt-in.** Complete lighting fell to **18.33 ms stationary and 18.27 ms moving** in the compact 4× Editor. That saves 86.4% and 85.9% against the matched Stage 2A run. **The 8.5 ms lighting target is still open.** Complete frames averaged **107.96 and 163.33 ms**. The separate 30 FPS requirements remain unmet.

[Compare the captures](STAGE_2B_COMPARE.html) · [Implementation and checks](stage2b/README.md) · [Stage 2A](STAGE_2A_REPORT.md) · [Owner reference](../BISTRO_NIGHT_OWNER_VISUAL_ACCEPTANCE.md) · [Decisions](ARCHITECTURE_DECISIONS.md)

## Measurement

The [matched control](../../../logs/pre_editor/realtime-lighting/lbReference/results.json) uses the [local Stage 2A entry bytes](../../../logs/pre_editor/realtime-lighting/lbEntry/files.json). The [candidate](../../../logs/pre_editor/realtime-lighting/lbFinal4x/results.json) uses the same isolated development Release Editor host, dependencies, six-pass field, camera route and timing method. Both omit the earlier workload counters. RTX 3070 Laptop, driver 610.88, OpenGL 4.6, native 1920 × 1080, 4× MSAA, 16× AF, Full textures and geometry, High shadows, High Fidelity lighting and +8 EV Filmic. No changes to installed settings.

Each pair below reads **stationary / moving**, in milliseconds. Six complete intervals per window give 12 hold and 24 navigation samples. GL timestamps bracket the actual GPU work in all 15 stripes. Frame intervals include the Editor, UI and presentation. The 13 matched readbacks follow timing. These are focused measurements. The [full workloads](ARCHITECTURE_FEASIBILITY_REPORT.md#measured-full-workloads) remain separate.

| Metric | Stage 2A report | Matched 2A control | Stage 2B | [Fresh-process repeat](../../../logs/pre_editor/realtime-lighting/lbReverse/results.json) |
| --- | ---: | ---: | ---: | ---: |
| Visibility + material GPU | 5.73 / 5.76 | 5.80 / 5.72 | **5.76 / 5.60** | 5.75 / 5.71 |
| Lighting GPU | 135.56 / 129.91 | 134.71 / 129.49 | **18.33 / 18.27** | 18.31 / 18.40 |
| Lighting P95 | — | 176.50 / 166.58 | 24.10 / 23.03 | 23.98 / 23.07 |
| Original reflection GPU | 82.14 / 129.95 | 82.05 / 132.16 | 82.70 / 137.20 | 86.55 / 135.09 |
| Complete Editor mean | 224.31 / 267.40 | 223.29 / 271.00 | **107.96 / 163.33** | 111.27 / 165.77 |
| Complete Editor P95 | — | 296.86 / 389.65 | 145.53 / 277.55 | 164.82 / 252.18 |

The matched lighting speedup is **7.35× / 7.09×**. The complete frame rates implied by the measured means are **9.26 / 6.12 FPS**. Reflection alone exceeds the whole 33.33 ms allowance. Its cost varies even with the same evaluator. No timing credit is taken for future reflection work or a change of AA.

| Lighting cost included in the total | Stationary | Moving |
| --- | ---: | ---: |
| Clear stripe locks, classify, reconstruct contact stencils, reserve slots and enqueue | 5.469 | 5.406 |
| Recover physical sites, decode visible lights and fill missing records | 3.232 | 3.039 |
| Interpolate, evaluate the current directional response, reconstruct bounce and combine | 6.793 | 6.340 |
| Per-sample finite-light refinement and final synchronization | 2.841 | 3.481 |

Dispatch setup, barriers and queue handling are charged between consecutive markers. In a separate café lead-in frame, clearing the **entire** cache and filling from empty took **26.47 ms total lighting** including 6.39 ms of filling. The repeat took 26.39 ms. The regular café window took 23.93 ms. One-time allocation, scene loading and shader compilation precede those clocks. The [first launch](../../../logs/pre_editor/realtime-lighting/lbFinal4x/console.log) logged 8.76 s of on-demand linking across four source programs. A warm route does not describe cold startup.

| Window | Lighting 2A → 2B | Editor 2A → 2B | Original reflection in 2B |
| --- | ---: | ---: | ---: |
| Café hold | 175.98 → 23.93 | 295.11 → 143.45 | 112.24 |
| Descent | 165.91 → 22.17 | 309.50 → 153.67 | 124.62 |
| Street | 149.82 → 22.36 | 359.68 → 244.72 | 206.18 |
| Terrace hold | 93.43 → 12.74 | 151.47 → 72.47 | 53.16 |
| Window turn | 75.29 → 10.19 | 135.08 → 73.11 | 61.41 |
| Scooter | 126.96 → 18.35 | 279.72 → 181.84 | 156.59 |

All six windows improved. None reached 8.5 ms. Even the measured classification and reconstruction portions alone add up to 12.26 / 11.75 ms. Perfect reuse of the fill work by itself would be insufficient. The gap is **9.83 / 9.77 ms**. These are arithmetic comparisons.

## Three approaches

The [Stage 1 study](ARCHITECTURE_FEASIBILITY_REPORT.md) found that a single response shared across materials can lose bright details. In the new [sparse analysis](../../../logs/pre_editor/realtime-lighting/lbStats/stats.json), the largest-weight café site averaged 45.58 visible lights. The four strongest contributed only 66.38% of the summed per-light maximum RGB response there, compared with 91.88% on the terrace. The café sample had 1.75 million positive stencil references to 163,970 unique sites. That favored reusing illumination at a site while keeping the final response dependent on the surface and camera.

1. **Dominant lights with a directional remainder.** A [Lightcuts-inspired](https://research.cs.cornell.edu/lightcuts/) two-level cut retained four or eight leaves by apparent solid angle and collapsed the rest to an RGB moment. The [screening test](../../../logs/pre_editor/realtime-lighting/lbMoments/study.json) used exact receiving positions and tap weights, with no storage loss. On close metal the eight-leaf case still changed 1,582 of 130,560 sampled pixels by more than 32 display codes and peaked at 253. Ranking by incident energy cannot bound a grazing GGX highlight. The test computed the cut on demand to isolate quality. It supplies no full-frame timing or proof of a Lightcuts error bound.
2. **Parallel evaluation of visible apertures.** Four cooperating lanes traverse the original streams. The [finite-light study](../../../logs/pre_editor/realtime-lighting/lbFinite/study.json) tested an equal-area disk in half-vector slope space. On the metal lattice its maximum error fell from 191 to 3 codes when the original 16-edge integral handled risky cases. The [integrated version](../../../logs/pre_editor/realtime-lighting/lbPacket4/results.json) also shares eligible samples at their centroid, so its [image differences](../../../logs/pre_editor/realtime-lighting/lbPacket4/quality.json) are larger in isolated pixels. It achieved excellent average agreement, 0.024 codes from Stage 2A, but still cost **53.31 / 52.11 ms**. It repeatedly decodes and shades long light lists.
3. **Bounded, view-independent incident lighting.** Keep exact site identity and preintegrate only requested sites. Cache direction and RGB energy, evaluate the material and view response now, and use parallel original apertures on difficult samples. This is the retained [implementation](../../../GEngine/include/GEngine/Assets/Shaders/compact_lighting.comp). The tests below change the representation precision, queue handling and guards inside this same architecture.

| Cache study | Lighting ms | RGB MAE vs 2A | Mean pixels over 32 codes per view |
| --- | ---: | ---: | ---: |
| [World octants](../../../logs/pre_editor/realtime-lighting/lbCache4x1/results.json) | 23.05 / 22.67 | 1.177 | 1,290 |
| [Four projected sectors](../../../logs/pre_editor/realtime-lighting/lbCache4x2/results.json) | 13.48 / 14.13 | 1.300 | 6,219 |
| [Two largest caps and RGB residual](../../../logs/pre_editor/realtime-lighting/lbCache4x3/results.json) | 12.64 / 13.37 | 1.456 | 8,614 |
| [Eight surface-relative sectors with serial refinement](../../../logs/pre_editor/realtime-lighting/lbCache4x4/results.json) | 24.76 / 24.13 | 0.730 | 241 |
| [Parallel refinement](../../../logs/pre_editor/realtime-lighting/lbCache4x5/results.json) | 19.92 / 19.46 | 0.730 | 241 |
| [Temporary 8 MiB cross-stripe queue](../../../logs/pre_editor/realtime-lighting/lbBatch4x/results.json) | 19.15 / 19.38 | 0.730 | 241 |
| [Retained contact handling and per-lane mirror split](../../../logs/pre_editor/realtime-lighting/lbFinal4x/results.json) | **18.33 / 18.27** | **0.737** | **248** |

The cheaper 32-byte records darkened grazing materials and the scooter. The quickest lost 1.31 codes on average and peaked at 230 absolute error. The [directional replay](../../../logs/pre_editor/realtime-lighting/lbBasis/study.json) separated grouping error from spatial reuse. We kept eight sectors, reserved the full integrator for large apertures and sharp responses, and stored both stencils at contact edges. The temporary queue added storage and barely improved motion cost. The [contact trial](../../../logs/pre_editor/realtime-lighting/lbSeams4x/results.json) measured 18.12 / 18.14 ms before the final per-lane mirror guard and tighter dispatch bounds. The final [selection](../../../logs/pre_editor/realtime-lighting/lbFinal/identity.json) keeps all work within a stripe.

## What changes at a pixel

The [renderer](../../../GEngine/src/Renderer/CompactVisibility.inl) consumes the original 4× ownership and seven material planes. The existing six-pass GELM/GEHF files stay untouched. The visible-aperture stream, local contact tiles, tint and indirect terms come from GEHF. No new bake or on-disk field is created.

- **Claim.** Work only on covered, mapped samples. Share a footprint only on the same oriented receiver, with roughness difference ≤0.025, normal dot ≥0.9994 and squared F0 distance ≤0.0009. The sharing classes are roughness ≥0.48 and near-mirror roughness <0.004. Use the group's current centroid. Store the winning slots and half-precision base weights. Keep the second contact stencil and its blend at full precision where required.
- **Fill.** A key identifies a physical field site within one immutable generation. Recover the triangle centroid or the original column/contact location. For every visible source, compute the measured solid angle, tint and corrected direction there. Accumulate RGB energy and the energy-weighted first directional moment in six azimuthal sectors and two high sectors relative to the face. Each sector takes two words, one for shared-exponent RGB and one for signed normalized direction, concentration and a spare flag byte. No material, view or previous frame color enters this cache.
- **Reconstruct.** Interpolate incident quantities before evaluating the current normal, Fresnel term and GGX response. Broaden the lobe according to the loss of direction length. Retain separate diffuse and direct specular terms. The original multiply-scattered radiance and its slope still supply diffuse bounce and the broad specular term. Sample-specific emission and diffuse color survive. The original reflection evaluator supplies secondary RGB and weight. That weight replaces the corresponding broad response and the original per-lane mirror split removes its direct emitter share. Nothing adds a second copy of that energy.
- **Refine.** Evaluate the original light integral at the actual sample for intermediate or narrow roughness, unsuitable mirror geometry, a visible cap above 0.055 × 2π sr, or unmet cache/queue needs. Four subgroup lanes cover the four taps, with a second pass through any contact blend. The reduction order changes. These choices control error empirically. They provide no formal per-pixel bound.

### Where an error bound helps

One can bound the directional part of diffuse projection before packing. Within a sector let `eᵢ,c` be the nonnegative incident energy in channel c, `E_c` its sum, `wᵢ` the sum over channels of source i, `S = Σ wᵢ` and `μ = Σ wᵢ vᵢ / S` for nonempty sectors. The corrected direction vectors have length at most one. For a unit normal the clamped cosine changes by at most the distance between vectors. Cauchy–Schwarz therefore bounds the channel error in replacing all those cosines by the cosine of μ by

`Σ eᵢ,c ‖vᵢ − μ‖ ≤ √(E_c Σ wᵢ ‖vᵢ − μ‖²) ≤ √(E_c S (1 − ‖μ‖²))`.

This explains why a tight directional cluster is safer than one with opposing directions. The bound excludes packing, parallax, disk clipping, Fresnel, nonlinear GGX and changes in sample position. It can be nearly as large as the incident energy for wide clusters. It cannot justify discarding the specular remainder. The implementation uses concentration for lobe broadening, with separate precision guards and measured local errors.

### Research behind the choices

The [Real-Time Rendering, fourth edition chapter map](https://www.realtimerendering.com/Real-Time_Rendering_4th-TOC_Preface_Intro_Bib_Index.pdf#page=11) and Stage 1 informed the split between pipeline overhead, acceleration and shading. [PBRT 4e light sampling](https://www.pbr-book.org/4ed/Light_Sources/Light_Sampling), [area lights](https://www.pbr-book.org/4ed/Light_Sources/Area_Lights) and [microfacet theory](https://www.pbr-book.org/4ed/Reflection_Models/Roughness_Using_Microfacet_Theory) motivate retaining directional, finite-extent and visibility information. A deterministic directional response avoids a new stochastic noise source during navigation.

[Polygonal LTC](https://eheitzresearch.wordpress.com/415-2/) and [line and disk LTC](https://eheitzresearch.wordpress.com/757-2/) efficiently integrate a fitted distribution. The visible shapes here already carry a measured cap fraction, partial-visibility direction and RGB correction. An LTC fit alone cannot recover them or eliminate the many per-tap lookups. We tested a projected slope disk with guarded original integration, then removed most repeated integrations through spatial reuse. No LTC implementation or fitted table is claimed.

[Precomputed radiance transfer](https://www.microsoft.com/en-us/research/publication/precomputed-radiance-transfer-real-time-rendering-dynamic-low-frequency-lighting-environments/) motivates separating fixed transfer from current response. [Irradiance environment maps](https://graphics.stanford.edu/papers/envmap/) explain why diffuse illumination admits substantial compression. The observed metal errors rule out extending a single low-frequency response to sharp specular. [Khronos subgroup semantics](https://github.com/KhronosGroup/GLSL/blob/main/extensions/khr/GL_KHR_shader_subgroup.txt), [OpenGL 4.6 synchronization](https://registry.khronos.org/OpenGL/specs/gl/glspec46.core.pdf) and the [NVIDIA Ampere tuning guide](https://docs.nvidia.com/cuda/ampere-tuning-guide/index.html) informed work distribution, barriers and memory access. No hardware occupancy or cache-hit percentage is inferred from those documents.

## Memory and stability

The original field occupies 2,073,651,532 GPU bytes in three stores. The opt-in adds a **fixed 137,232,416 bytes (130.88 MiB)** at 1080p. Of this, 96 MiB holds 1,572,864 incident records, 18 MiB covers tags and request/contact lists, and 16.875 MiB plus a 32-byte header covers stripe work. This holds at most 5.72% of 27,514,010 sites. Allocating just 64 bytes at every site would require about 1,679 MiB. That allocation was never made.

| Observed memory | Matched 2A | Final 2B | Repeat |
| --- | ---: | ---: | ---: |
| Managed peak MiB | 6,172.98 | 6,303.86 | 6,303.86 |
| Board peak MiB | 6,765 | 6,892 | 6,896 |
| Minimum sampled free MiB | 1,253 | 1,126 | 1,122 |
| Refusals / managed bytes at exit | 0 / 0 | 0 / 0 | 0 / 0 |

The renderer checks forecast capacity, the 1,024 MiB reserve and the additional 64 MiB transient margin. Board telemetry samples at approximately 100 ms. Instantaneous spikes between samples remain possible. A field, viewport, draw or material change retires the cache behind the existing last-use fence.

[Untimed capture counters](../../../logs/pre_editor/realtime-lighting/lbFinal4x/traffic.json) show 1,349,549 new café site fills out of 1,623,626 stripe-local unique requests following a camera cut. The later window pan needed around 15,000–16,500 fills per view. Close metal sent 2,403,964 samples to the original integral. Neither capture order reported an unplaced request. The [reverse run](../../../logs/pre_editor/realtime-lighting/lbReverse/confirmation.json) reached 167,352 fills in one stripe against 196,608 available. Requests count the same site again if another stripe uses it. These are application cache counters outside the timed windows.

After reversing all 13 capture poses in a fresh process, **all 26 HDR and display buffers matched exactly** despite different fill and reuse counts. This checks cache-history sensitivity across large jumps. It cannot certify every possible camera path.

[With Stage 2B switched off](../../../logs/pre_editor/realtime-lighting/lbOff/confirmation.json), all ten HDR and display files for the café, street, terrace, metal and window matched Stage 2A exactly. In a [separate pressure test](../../../logs/pre_editor/realtime-lighting/lbPressure/confirmation.json), a private shader admitted only one new fill per stripe. Every view triggered the fallback, including all 8,294,400 lanes at the window. Across the five views, 51 pixels differed by one display code. The 1,784 changed HDR pixels differed by at most 0.00001526, consistent with the different summation order. This fallback retained the current lighting and all lanes, with no byte-equivalence claim. The diagnostic limit is absent from the delivered shader.

## Visual evidence

The [comparison](STAGE_2B_COMPARE.html) switches between the immutable Owner reference, matched compact 4×, retained lighting and the 12 available [Cycles images](../../../logs/pre_editor/bistro-night/referenceFull/). The reverse street view has no Cycles counterpart. The [measurements](../../../logs/pre_editor/realtime-lighting/lbFinal4x/quality.json) use equally weighted views. Error is mean absolute 8-bit RGB channel change. Tail counts use the worst channel in each 1920 × 1080 pixel.

| Comparison | RGB MAE | Signed mean | Mean pixels over 32 | Worst channel error |
| --- | ---: | ---: | ---: | ---: |
| Stage 2A versus Owner | 0.289 | +0.039 | 961 | 163 |
| **Stage 2B versus 2A** | **0.737** | **−0.374** | **248** | **135** |
| Stage 2B versus Owner | 0.890 | −0.335 | 1,241 | 173 |

Mean relative HDR L1 was 0.202% against compact 4× and 0.256% against the Owner image. The latter had −0.111% signed energy bias. The edge detail measure retained 98.98% of Owner amplitude. Mean absolute errors at dark and bright Owner pixels were 0.269 and 0.370 codes. The same 12 Cycles views gave 3.783 / 3.822 / 4.228 codes for Owner / Stage 2A / Stage 2B.

| Local region vs Stage 2A | RGB MAE | Signed mean | Peak | Pixels over 32 |
| --- | ---: | ---: | ---: | ---: |
| Café bulbs | 1.01 | −0.44 | 92 | 150 |
| Café sign | 1.91 | −1.01 | 30 | 0 |
| Street recess | 0.27 | −0.06 | 74 | 6 |
| Paving | 3.22 | −3.10 | 19 | 0 |
| Terrace chair contact | 0.78 | −0.24 | 28 | 0 |
| Terrace wood | 5.38 | +1.19 | 28 | 0 |
| Grazing chrome | 0.49 | −0.41 | 58 | 138 |
| Scooter stand | 4.67 | −3.60 | 22 | 0 |
| Pharmacy spill | 0.46 | −0.18 | 38 | 6 |
| Window glass | 0.10 | −0.02 | 21 | 0 |

[Connected changes](../../../logs/pre_editor/realtime-lighting/lbFinal4x/local.json) isolate the lighting delta. Only one pixel in 13 views that was dark in Stage 2A (all channels ≤32) rose by more than 32 codes in any channel. This is one test for bright leakage, with no guarantee outside the sampled views. The largest eight-connected change above 32 codes covered 442 pixels on the café's right awning. The green highlight there is weaker. The largest component over 64 codes covered 18 pixels. In the five pan views no component above 32 codes exceeded two pixels.

**Compromises.** The wood sheen changes and the scooter stand and paving are darker. The cache approximates parallax within a field cell and angular variation inside a sector. Sharing a centroid can shift contact or tint transitions within a pixel. Quantized directions, half-precision weights, blended Fresnel response and softened peaks can dim or brighten a highlight. The largest changes at fixtures and grazing trim remain visible under magnification. Full texture resolution, all geometry, the raster coverage and native output are preserved.

The ordered pan across the window compares four changes in signed RGB against the matching Cycles changes. Mean error rose from 2.982 for the Owner and 2.992 for Stage 2A to **3.126**. The change error against Stage 2A itself was 0.437. No random samples, time-dependent jitter or historical shading drive the new path. Local glints can still shift during navigation. These checks support repeatability on this route and leave final appearance and motion acceptance to the Owner. Stage 2A already measured cheaper AA with a detail and stability cost. The fixed 4× control isolates the lighting change. A different AA mode would confound that comparison, so no further AA trials or default selection were needed.

## Other scenes and preservation

[Seven paired Release comparisons](../../../logs/pre_editor/realtime-lighting/lbFinal4x/legacy.json) used the original projects, settings, cameras, 200 settling frames and 1,000 measured frames per build per pair. Both switches were present. No legacy scene admitted compact visibility or lighting. Each pair matched draws, settings, mesh and texture bytes. The table gives mean complete frame ms, always in **Stage 2A → Stage 2B** order.

| Scene | Control ran first | Candidate ran first | Extra warm pair | Mean opaque + masked GPU ms across pairs |
| --- | ---: | ---: | ---: | ---: |
| Sponza | 10.49 → 10.56 | 10.86 → 10.62 | 10.51 → 10.59 | 9.53 → 9.51 |
| Bistro Day | 14.59 → 15.07 | 14.57 → 14.52 | — | 14.15 → 14.36 |
| Sun Temple | 5.64 → 5.80 | 5.22 → 5.22 | — | 1.93 → 1.91 |

All holds averaged above 60 FPS. The slower first Day run did not repeat in reverse order. Averaged across pairs, complete intervals changed by −0.03 / +0.21 / +0.08 ms respectively. Small regressions cannot be excluded. The [guide](stage2b/README.md) retains P95, memory and individual variations.

**Sponza exact equality failed in all three pairs.** In chronological order, 11, 3 and 3 display pixels differed by at most one code. HDR differences affected 248, 48 or 35 pixels, with a peak of 0.0004883. The warm final matched the first control byte for byte. The reversed final matched the warm control. The [earlier Stage 2A study](stage2a/README.md#protected-scenes) also recorded this variation. The cause is unresolved. Both Day and Temple matched HDR and display exactly in both orders.

The historical Owner checker correctly reports differences in two working-source files, [FrameSubmission.cpp](../../../GEngine/src/Renderer/FrameSubmission.cpp) and [runtime_assets.json](../../../tools/runtime_assets.json). Both already had local Stage 2A edits on entry. The 317 installed files, four product inputs, 3,027 shared files, 1,776 evidence files, Owner record and remaining historical sources matched. The three Stage 2A shaders stayed byte-identical. The preserved installation and frozen reference implementation were never replaced. No external SSD writes, full-field conversion, cleanup or lighting bake occurred. C: opened with 37.01 GiB free and retained over 25 GiB at the final checks.

## Disposition

**Stop at Stage 2B.** Keep the new renderer opt-in. A build incorporating this source needs both `GENGINE_COMPACT_VISIBILITY=1` and `GENGINE_COMPACT_LIGHTING=1` with the eligible 4× setup. The ordinary default and historical six-pass acceptance stand. The 8.5 ms lighting target, full stationary and navigation qualification and final Owner visual review remain open. No Stage 2C work, PRE_EDITOR operation, approval or publication. Phase 43 remains REJECTED & UNPUBLISHED.
