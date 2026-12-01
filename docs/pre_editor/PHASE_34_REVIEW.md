# Phase 34 · Scalable direct lighting

**Implemented in the ordinary Release Editor. The performance repeatability gate is open.** Phase 33 was published before development began. All nine GPU correctness cases passed. Adding 253 distributed lights cost 1.244 ms at opaque GPU P95 on the 1080p reference. The distributed median varied by 0.236 ms across fresh processes, above the accepted 0.100 ms repeatability band. Owner visual acceptance is pending. [Numerical results and evidence identities](evidence/phase-34-direct-pbr.json)

## Editor for review

| Product | SHA-256 |
| --- | --- |
| `bin/Release/GEngineEditor/GEngineEditor.exe` | `2c9336e5b31ccd8bbc319b2386d26523387129930c266b4841fab92366fe2ac7` |
| Installed `bin/Release/assets/Shaders/pbr_cascade_shadow.frag` | `e9094a89b35d3b9e271056e367f843b6401ae7d7e2a7176cc423396fa3ff80f6` |
| Published Phase 33 comparison Editor | `31a11c57817b84f38afe773ebe369d2815df407c5bcdc29d301882b3ee1f34a5` |

1. Open the public Work Lamp review copy in GEngineEditor. Select **WorkLamp** in the Hierarchy and use **Frame Selection**. Orbit the grille and lens, move the secondary blue Point light, toggle it and use Undo. Inspect the metal highlight, cutouts and emissive lens. The review copy uses a solid background because the optional CourtyardDay cubemap was absent from the ordinary installation. The lamp model, materials and textures retain their source bytes. [Review project](<../../runtime/tmp/phase34/direct-pbr-01/fixtures/work-lamp/Studio Workshop.geproject>)
2. Open **World Settings → Rendering**. Expand **Runtime information** and watch **Lights in view** while disabling a light in Properties and undoing the change. Hover the quality controls to inspect their explanations. [Ordinary Editor interaction](../../logs/pre_editor/phase-34/direct-pbr-01/ordinary-interaction.json)
3. Orbit the stonework in Medieval Village and the floor and machinery in Industrial Warehouse at their existing quality settings. Look for stable texture detail, shadows and highlights. The Warehouse camera path is the priority for perceptual performance review. [Village project](../../bin/Release/FinalPerf-x64/Collections/StarterAssetLibrary/Assets/Scenes/Examples/MedievalVillage/MedievalVillage.geproject) · [Warehouse project](../../bin/Release/FinalPerf-x64/Collections/StarterAssetLibrary/Assets/Scenes/Examples/IndustrialWarehouse/IndustrialWarehouse.geproject)

## Implementation

| Source | Behavior |
| --- | --- |
| [PBR fragment shader](../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag) | Reads material channels and the mapped surface normal once, then evaluates Directional, Point and Spot with the same GGX distribution, Smith visibility and Schlick Fresnel. A roughness floor of 0.045, a stable glossy denominator and guarded normalizations keep degenerate cases finite. Emissive and ambient/AO remain independent of direct light and shadows. |
| [GPU layout and shader adapter](../../GEngine/src/Renderer/SubmissionGpuLayout.h) | Supplies a flat receiver-layer mask from the serial draw or its instance. Preserves the 96-byte instance stride, 64-byte light record, SSBO bindings 2 and 3 and 2,096-byte frame block. Color and shadow instance lists have separate meanings for the same existing lane. |
| [Frame submission](../../GEngine/src/Renderer/FrameSubmission.cpp) | Encodes the first Spot index and the uniform-path flag in unused frame lanes. A view with at most one unrestricted light of each kind uses the existing exact uniforms. Other views visit relevant Directionals, then the short local list or set bits in the fragment's 16 × 16 tile. The receiver's layer mask applies to individual records. The first light of each kind retains its existing shadow resource and settings. |
| [World Settings](../../GEngineEditor/src/ProjectEditorHost.cpp) · [Editor UX contract](EDITOR_UX_DESIGN_CONTRACT.md) | Keeps quality and texture controls together, moves explanations to hover, and places active light counts and shadow ownership in the existing collapsed runtime section. Reports actual submitted view statistics. |

The immutable view owns its light records and assignments. Existing renderer-owned buffers update on revision changes and retire through the existing resource path. The 256-record case uses 16,384 light bytes. An eight-word mask per tile at 1080p uses 261,120 bytes plus the 32-byte header. The existing typed capacity error on the 257th relevant light and the previous usable viewport remain intact. The existing Point distance factor is `80/d`. The authored distance window, Spot range and cone settings, filtering and corrected Directional bias are preserved. The output remains the established LDR transfer. [Source-preservation evidence](../../logs/pre_editor/phase-34/direct-pbr-01/preserved-paths.json) · [Accepted Phase 33 baseline](PHASE_33_PUBLICATION_REVIEW_01.md)

## Correctness and integration

- **3,192 sampled GPU fragments, zero outside tolerance.** A private diagnostic build of GEngineEditor read the actual packed buffers, tile bits and pre-display linear contributions. An independent double-precision sum visited every admitted light and used the sampled visibility of the existing shadow owners. The tolerance was the larger of 0.001 absolute and 1% relative. The worst difference consumed 0.0082% of that allowance. Timings used the ordinary executable and shader. [Readback identities](../../logs/pre_editor/phase-34/direct-pbr-01/final-probe-identity.json) · [Per-case results](evidence/phase-34-direct-pbr.json)
- Empty, isolated Directional, Point and Spot, unrestricted three-light, masked and blended receivers, mirrored normal-mapped surfaces, mixed receiver layers and two 256-light distributions were exercised. One receiver received all 256 lights. Fifteen separately masked instances submitted in one opaque draw. Actual Point and Spot samples fell on both sides of their authored range. A constant-white, normal-incidence CPU reference returned finite reflected energy between 0.30685 and 0.99999 across the sampled metal and roughness endpoints. [Boundary and energy checks](../../logs/pre_editor/phase-34/direct-pbr-01/energy-boundaries.json)
- In the ordinary Editor, disabling the selected Directional changed the active view from one Directional and two locals to zero and two. Undo restored one and two. The independent ordinary Jolt Box Stack smoke submitted 301 opaque frames and exited successfully. Final affected Debug x64 and Release x64 builds from the root solution each reported **0 warnings and 0 errors**. The earlier full Debug dependency build recorded **1,160 external C4996 warnings** from bundled spdlog/fmt and zero first-party warnings. The initial incompatible ImGui flag was corrected before delivery. [Build evidence](../../logs/pre_editor/phase-34/direct-pbr-01/build-evidence.json) · [Jolt smoke](../../logs/pre_editor/phase-34/direct-pbr-01/rbs-final-smoke/result.json)

## Measured cost

The RTX 3070 Laptop GPU ran on AC with driver 610.88 and 8 GiB of VRAM. Both active desktops ran at 60 Hz, at 2560 × 1440 and 3840 × 2160. The uncapped Editor used a 2560 × 1360 client. The ordinary docked target was 1451 × 674. The capacity run used a verified 1920 × 1080 target, 4× MSAA and High 4096 shadows. Village and Warehouse used their existing 16× MSAA and default 16× anisotropy. Across the six capacity runs, median GPU clocks ranged from 1500 to 1770 MHz and median board power from 76.8 to 85.6 W. [Run conditions and raw summaries](../../logs/pre_editor/phase-34/direct-pbr-01/performance.json)

| Camera motion, docked viewport | Opaque GPU P95, Phase 33 → 34 | Observed frame P95, ms | FPS, Phase 33 → 34 |
| --- | ---: | ---: | ---: |
| Three-light compatibility | 0.405 → 0.417 ms | 6.094 → 6.058 | 268.45 → 282.68 |
| Medieval Village, 49 opaque draws | 1.230 → 1.221 ms | 8.074 → 8.066 | 202.23 → 202.11 |
| Industrial Warehouse, 37 opaque draws | 1.706 → 1.833 ms | 8.081 → 8.140 | 204.58 → 186.32 |
| Warehouse repeat | 1.842 → 1.991 ms | 8.092 → 8.150 | 202.11 → 192.38 |
| Maximum overlap, one receiver reached by all 256 | 0.131 → 7.392 ms | 6.062 → 10.030 | 247.40 → 126.45 |

Phase 33 shaded at most three lights in the maximum-overlap test. Phase 34 shaded all contributors. In the distributed test the docked tile list contained 2 / 79 / 110 locals at P50 / P95 / maximum. Up to 13 lights contributed at a sampled receiver there. Readbacks and shipping measurements were separate. In a fixed 745,705-pixel region, zero pixels in the three-light reference or Village and 1,215 in Warehouse (0.163%) changed by more than two 8-bit channel codes. The dense scene intentionally gained the additional lighting. [Image comparison](../../logs/pre_editor/phase-34/direct-pbr-01/matched-pixels.json)

| 1080p stationary, three fresh paired processes | Paired opaque GPU P95 increase | Paired opaque GPU P99 increase |
| --- | ---: | ---: |
| Pair 1 | 1.244 ms | 1.360 ms |
| Pair 2 | 1.194 ms | 1.347 ms |
| Pair 3 | 1.272 ms | 1.451 ms |

Each run retained its first 2,000 attempted frames after 120 warm frames. All 12,000 had complete applicable GPU queries. All three P95 differences met the 2.0 ms incremental budget. Distributed P95 spread was 0.084 ms. Its P50 spread was 0.236 ms against the 0.100 ms band. No replacement run was substituted. Phase 33's unchanged extraction and upload implementation had measured 0.186 ms P95 through CPU command issue at 256 lights, zero settled upload bytes and 64 bytes for one changed record. That is historical provider evidence. The measured Phase 34 GPU increment includes all new shading work. [Exact ranks and complete sample counts](../../logs/pre_editor/phase-34/direct-pbr-01/tail-results.json) · [Phase 33 provider results](active/PHASE_33B_SHARED_MATERIAL_LIGHT_REVIEW.md)

## Open findings

| Finding | Outcome and next decision |
| --- | --- |
| Distributed-light repeatability | **INCONCLUSIVE.** The absolute GPU P95 limit passed. The median spread prevents full matched-performance acceptance under OD-11. The original readings, hardware conditions and complete per-run tails are retained. A separately admitted fixed-condition batch or an explicit disposition of this named gate is needed for formal READY. |
| Warehouse motion | **INCONCLUSIVE.** Both exported pairs showed slower throughput. With the same Phase 34 executable, the Phase 34 and prior shader produced opaque GPU P95 of 1.643 and 1.748 ms respectively, reversing the GPU difference. Removing indexed shading in a private diagnostic measured 1.562 ms and did not restore the exported throughput. With pass export off, the ordinary rolling display measured 187.5 FPS for Phase 33 and 193.5 for Phase 34 during motion. Export on measured 192.5 for Phase 34. The on/off whole-process CPU estimate differed by about 0.19 ms per moving frame. Causal attribution to shader execution or CPU work remains open. The comparison retains 47 directional draws on both sides. Revisit if the ordinary Editor reproduces a visible hitch or a stable-clock comparison can distinguish the causes. [Shader isolation](../../logs/pre_editor/phase-34/direct-pbr-01/warehouse-attribution.json) · [Overlay calibration](../../logs/pre_editor/phase-34/direct-pbr-01/warehouse-overlay.json) |
| Scope of the evidence | Frame export records software flush arrivals. Some arrivals cover multiple frames, so the complete per-frame wall and physical scanout tails remain unmeasured. Device memory samples cover the whole adapter. Automated point samples establish linear-light agreement and use the GPU-sampled normal and shadow visibility. The Owner still assesses lamp highlights, normal-map motion, shadow appearance and panel usability. |

Formal performance qualification remains suspended. The Phase 33 cross-host, standalone tail and prior moving-Arena dispositions continue as recorded. Phase 34 remains unsealed, with the component interaction checked and final Owner acceptance pending.
