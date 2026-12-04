# Phase 38 · Material texture compression experiment

Keep the lossless material path and the four RGBE environments as delivered. The strongest case for a separate, visually reviewed opt-in is BC7 base color. BC5 and BC4 merit role-specific review. Neither format preserves arbitrary channels or sampler border values by itself.

| Native 1K material sample, 11 mips | Reference → compressed bytes | GPU upload interval | Steady sampling, median | Base-level error, P95 / maximum |
|---|---:|---:|---:|---:|
| Marble 012 tangent-space normal, RGBA8 → BC5 | 5,592,404 → 1,398,128 | 1.368 → 0.222 ms | 0.040 → 0.038 ms | 0.45° / 1.28° |
| Marble 012 roughness, R8 → BC4 | 1,398,101 → 699,064 | 0.216 → 0.111 ms | 0.030 → 0.038 ms | 1 / 4 levels out of 255 |

DirectXTex retained all eleven mip levels. The RTX driver reported the compressed size of every level. On the base level, the normal comparison reconstructs positive Z and measures the angular error across 1,048,576 texels. The scalar comparison uses a verified grayscale source. The R8 reference isolates the scalar format. A packed roughness/metalness asset needs both of its authored channels. [Sample identities and image errors](../../logs/pre_editor/phase-38/compression-01/samples.json) · [Normal comparison](../../logs/pre_editor/phase-38/compression-01/Normal.png) · [Roughness comparison](../../logs/pre_editor/phase-38/compression-01/Roughness.png)

The opt-in RBS check measured queued upload intervals and then nine warm sampling dispatches per format on the same context. Each dispatch sampled 32 fractional mip coordinates per output texel over 256 × 256 texels. The normal payload read took 11.15 → 7.77 ms and the scalar payload read took 7.29 → 5.89 ms in this run. They are warm filesystem observations. The short scalar sampling run slightly favored R8. These samples do not estimate an entire Lighting Stress frame. [Driver measurements](../../logs/pre_editor/phase-38/compression-01/driver.tsv)

The earlier real Sponza experiment remains the evidence for BC7 in a complete scene. Three 4096² stone-wall textures saved 149.33 MiB of driver-verified texture payload. Board usage fell from 7,391 to 7,242 MiB. In the 720,900-pixel saved-camera comparison, 291 pixels changed by more than eight 8-bit levels and the largest change was 28. Scene-opening times varied across the original controls, so a general loading-time gain remains unestablished. Normal-map angular error in that experiment exceeded the 1K marble example above. [Original BC7 report](active/PRE_PHASE_37_FINAL_TARGETED_PERFORMANCE_CONVERGENCE_REVIEW.md) · [Original device and image evidence](../../logs/pre_editor/post-phase-36/targeted-convergence/cooked-native.json)

The encoder inputs, original project descriptors and material bindings are unchanged. Any production adoption still requires review of the particular normal reconstruction, scalar meaning, visual result and fallback to the original.
