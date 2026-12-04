# Phase 38 · HDR environments and GPU memory

**An ordinary Release candidate is available for inspection. Phase acceptance is on hold.** The four 4K environments are imported, the showcase opens from the Content Browser, and the final build restored all six sky faces exactly. Cold processing exceeded the 1 ms per-slice limit. The four-scene measurements also leave a whole-frame performance question on Bistro Exterior. Owner visual acceptance is pending.

| Delivery | Identity |
|---|---|
| [Ordinary Release x64 Editor](../../bin/Release/GEngineEditor/GEngineEditor.exe) | `51003b43ea666189aa1fb646779c812209e6f320fcc7a3c2563594ac617ba144` |
| [RenderingShowcase](C:/dev/GEngine-LocalProjects/RenderingShowcase/RenderingShowcase.geproject) | Content Browser → Scenes → **Environment Showcase**. The existing startup scene is Work Lamp. |
| [Published Phase 37 predecessor](../../logs/pre_editor/phase-38/entry-01/baseline.json) | `pre-editor/refactor` at `34ef9f71f39a7bb52e9a6d70fd66acafae23b5e3`. The comparison Editor has SHA-256 `0100fb0ab80c64f0b37f3553679fa41d9e80e3c7ac66abe0b86e5d5a9106bdaf`. |
| Ordinary affected builds | Release x64 Editor and RBS, 0 warnings and 0 errors. Debug x64 Editor and RBS, 58 reported third-party deprecation warnings and 0 errors. Bundled spdlog/fmt uses MSVC's deprecated checked iterator. Zero actionable first-party warnings. [Release](../../logs/pre_editor/phase-38/entry-01/cache-restore-Release.log) · [Debug](../../logs/pre_editor/phase-38/entry-01/cache-restore-Debug.log) |

## What to inspect

World Settings owns the selected environment, sky visibility, rotation and IBL enable/intensity. The embedded Environment Editor owns shared asset bake sizes. Its exposure and selected GGX mip affect only its preview. The saved showcase contains 27 entities, including chrome, gold, diffuse and emissive references, a 3 × 4 metallic/roughness grid, textured floor and a previously imported bench. Phase 39 owns indirect PBR material shading. The sample spheres currently show direct lighting. [Owner walkthrough](PHASE_38_OWNER_REVIEW.md)

| Actual final Editor images | What they show |
|---|---|
| [Scene and World Settings](../../logs/pre_editor/phase-38/ui-03/showcase-reopened.png) · [Rotation](../../logs/pre_editor/phase-38/ui-03/rotation-90.png) | The saved camera opens on Sunny Country Road. Rotation changes the visible horizon. |
| [Environment cards](../../logs/pre_editor/phase-38/ui-03/environment-cards.png) · [Cached scene card](../../logs/pre_editor/phase-38/ui-03/showcase-thumbnail.png) | Four distinct panorama cards and a 512 × 288 scene thumbnail drawn by GEngine. |
| [Panorama](../../logs/pre_editor/phase-38/ui-03/panorama.png) · [Cached cubemap](../../logs/pre_editor/phase-38/ui-03/cached-cubemap.png) · [Diffuse irradiance](../../logs/pre_editor/phase-38/ui-03/irradiance.png) | A single 4096 × 2048 source, six oriented faces and the normalized diffuse convolution. |
| [GGX mip 0](../../logs/pre_editor/phase-38/ui-03/ggx-base.png) · [Rougher mip](../../logs/pre_editor/phase-38/ui-03/ggx-mip.png) · [BRDF LUT](../../logs/pre_editor/phase-38/ui-03/brdf.png) | The same environment across roughness levels, and the context-shared integration table. |
| [Bake in progress](../../logs/pre_editor/phase-38/ui-03/baking.png) · [After Cancel](../../logs/pre_editor/phase-38/ui-03/cancelled.png) | The last published preview remains visible after cancellation. |

The reference folder contained four PNGs. A README was absent. The existing Editor UX contract and those four images governed the implementation. The captures above show the delivered SDL/ImGui window. The downloadable scene, cards and HDR sources live with RenderingShowcase outside the engine repository. [Reference folder](UI_REFERENCE/PHASE_38/) · [Project and preserved scene identities](../../logs/pre_editor/phase-38/handoff-01/delivery.json)

## Sources and published products

| Project asset | Persistent ID | Measured peak source channel |
|---|---|---:|
| [Studio Small 03](https://polyhaven.com/a/studio_small_03) | `ed8d7cb49b76d51d` | 3,584 |
| [Sunny Country Road](https://polyhaven.com/a/sunny_country_road) | `803ffc9d38123e4a` | 78,336 |
| [Venice Sunset](https://polyhaven.com/a/venice_sunset) | `c2b85571df03fa33` | 8,512 |
| [Night Bridge](https://polyhaven.com/a/night_bridge) | `38b2152e63ac5187` | 5,856 |

The existing project intake staged, verified and published each Radiance RGBE original. Each project copy matches the recorded SHA-256 and the official download digest. The four source files total 100,067,110 bytes. RenderingShowcase carries the CC0 provenance, source URLs and attribution. [Source manifest](../../logs/pre_editor/phase-38/sources-01/polyhaven-4k.json) · [Project licenses](<C:/dev/GEngine-LocalProjects/RenderingShowcase/Licenses/Phase 38 HDR environments.json>) · [Poly Haven license](https://polyhaven.com/license)

The worker decodes the full linear source under a 144 MiB per-request limit with at most two live decode leases. It checks orientation, dimensions, source digest and cancellation. The graphics owner converts the panorama into a Y-up sky cube, convolves diffuse irradiance as E/π, prefilters GGX across roughness mips and integrates a shared two-component BRDF lookup in RGBA16F. Sunny Country Road uses a power-of-two scale of 2 so the original radiance of 78,336 survives half-float cube storage. Scene and inspector changes can reuse the published generation. [Decoder](../../GEngine/src/Assets/AsyncTexture.cpp) · [Processing and cache](../../GEngine/src/Renderer/EnvironmentProcessing.cpp) · [Shaders](../../GEngine/include/GEngine/Assets/Shaders/environment_prefilter.frag)

The default product set uses a 256² sky with mips, 32² diffuse cube, 128² GGX cube with eight mips and 512 × 256 inspector panorama. Together they occupy 4,755,432 logical GPU bytes. Each graphics context shares a 131,072-byte LUT. During a 4K cold conversion the source staging texture needs a further 96 MiB. The 2K counterpart needs 24 MiB. GPU admission charges the active, pending and still-leased retiring stores. Driver allocation failure or cancellation discards the incomplete generation and leaves the active one usable. A changed source digest, bake sizes or algorithm version produces a different disk key. The derived cache is capped at 128 MiB and verifies a SHA-256 digest over metadata and payload. [GPU resource owner](../../GEngine/src/Core/GpuMemoryBudget.cpp) · [Scene publication](../../GEngine/src/Renderer/SceneRenderResources.cpp)

## Radiance, lifetime and processing cost

The maintained RBS consumer returned exit 0. Six constant faces preserved RGB (4, 2, 1), including HDR values above display white. Maximum relative constant-product error was 0.0488%. The six signed-axis references had maximum absolute error 0.000313. The shared BRDF LUT differed from four CPU reference points by at most 0.00143 after diagnostic readback quantization. GGX spatial RMS fell from 4.509 to 2.441 over eight levels. The last two levels measured 2.429 and 2.441, a small reversal. A stale source identity, truncated RGBE and unsupported 8K input were rejected. A forced admission refusal and cancellation both preserved the previous sky. Actual GPU bindings used distinct irradiance and specular textures and reused the same LUT across the four fixture generations. [Reference readbacks](../../logs/pre_editor/phase-38/fixtures-03/results.json) · [Native timings and identities](../../logs/pre_editor/phase-38/fixtures-03/processing.tsv) · [RBS session](../../logs/pre_editor/phase-38/rbs-03/smoke.json)

An earlier fresh-process reopen displayed only the +X face. The checksummed disk payload contained all six. Reimporting the same file rendered all six correctly. The corrected restore uploads each face to the same explicit GL cube target used by the project uploader and restores its previous binding. The final GPU readback matched every half-float sky texel for all six faces. Reopening the native Editor with that cache displayed the complete outdoor background. The thumbnail dependency stamp now includes the original HDR file and descriptor. [Earlier restore](../../logs/pre_editor/phase-38/ui-02/sky-quality-options.png) · [Final restore](../../logs/pre_editor/phase-38/ui-03/cached-cubemap.png) · [Native thumbnail identity](../../logs/pre_editor/phase-38/thumbnail.json)

The 2K reference decoded in 30.77 ms with 24.15 MiB peak preparation storage. The 4K outdoor file decoded in 132.82 ms with 121.34 MiB peak. RBS reached 363.61 MiB peak working set and 2,343.71 MiB peak committed memory during the fixture sequence. The default derived cache record is 3,969,048 bytes. Restoring the 4K reference took 62 advances. The reference measured 5.86 ms including its final synchronous diagnostic readback. The live Editor uses cooperative advances over successive frames. Reimport of the 4K asset took approximately 5.52 s from the native click to disappearance of the progress control in the 60 Hz review session. [Process memory](../../logs/pre_editor/phase-38/fixtures-03/process-memory.json) · [Native UI interaction times](../../logs/pre_editor/phase-38/ui-03/interactions.tsv)

| 4K outdoor reference, with processing programs already used | Advances | CPU sum / maximum, ms | GPU interval sum / maximum, ms |
|---|---:|---:|---:|
| Allocate | 1 | 1.07 / 1.07 | 14.95 / 14.95 |
| Upload source | 98 | 74.38 / 26.04 | 65.36 / 21.23 |
| Derive maps | 140 | 6.46 / 0.48 | 14.18 / 1.004 |
| Cache products | 65 | 2.45 / 0.66 | 1.96 / 0.28 |

After publication, the first 180 settled showcase frames sampled after a 60-frame warm-up each issued one sky draw. The sky pass measured 0.050 ms CPU and 0.015 ms GPU at P95. The board remained at 1,396 MiB across 44 samples over 22.23 s. During the separate 4K reimport it reached 1,535 MiB. The source, map-generation and steady sky timings therefore describe different operations. [Processing and steady-state measurements](../../logs/pre_editor/phase-38/handoff-01/processing-summary.json)

**The mandatory cold interactive slice limit failed.** The first reference bake summed to 30.13 ms of GPU timestamp intervals across 156 bake advances, within the 250 ms summed budget. Its bake-slice P95 was 0.110 ms CPU and 0.093 ms GPU. Its maxima were 11.10 ms CPU and 11.12 ms GPU against a limit of 1 ms each. The initial acquisition of the processing programs and target stores occupied 35.76 ms on the graphics owner. Driver realization, queue delays and submission are included in the enclosing intervals. Their individual shares remain unresolved. The 4K source upload also produced a long first-transfer interval. Closing this gate requires reducing the worst observed interruption, while preserving first-use behavior at startup and scene opening. [Original gate](proposals/MILESTONE_D_RENDERING_DESIGN_AND_ACCEPTANCE_01.md) · [Per-advance CPU/GPU measurements](../../logs/pre_editor/phase-38/fixtures-03/processing.tsv)

## Large-scene comparison

The ordinary Editors ran the four permanent Lighting Stress scenes at fixed 1920 × 1080, 4× MSAA, 16× AF and High shadows. Each scene contains 32 lights and six independent shadow owners, comprising one Directional, two Point and three Spot. These four existing fixtures are distinct from the preserved 2+2+2 Mixed Independent Shadows scene. Camera, light and caster motion ran together. Issuing-frame checks required visible opaque work and dirty shadow draws in at least 80% of each interval. Both displays reported 60 Hz, with uncapped rendering on AC. The comparator verified matching camera, settings, scene hash, entity count, client and displays. The stress scenes retain their authored backgrounds. The HDR showcase provides the separate environment processing workload. [Paired measurements including hardware and subsystem tails](../../logs/pre_editor/phase-38/comparison.json)

| Dynamic workload | Frames, 37 / 38 | FPS, 37 → 38 | Frame P95, ms | Frame P99, ms | Scene CPU P95, ms | Scene GPU P95, ms |
|---|---:|---:|---:|---:|---:|---:|
| Sponza Day | 768 / 782 | 52.98 → 53.75 | 19.88 → 19.61 | 20.36 → 20.06 | 6.05 → 6.31 | 18.62 → 18.34 |
| Sponza Night | 994 / 1,000 | 68.61 → 68.82 | 15.76 → 15.52 | 16.38 → 16.23 | 4.81 → 5.26 | 14.25 → 14.20 |
| Bistro Interior | 1,103 / 1,095 | 74.87 → 75.23 | 14.33 → 14.37 | 14.81 → 14.99 | 3.68 → 3.59 | 9.60 → 9.88 |
| Bistro Exterior | 782 / 749 | 52.95 → 50.97 | 20.50 → 29.38 | 22.05 → 41.90 | 6.57 → 11.90 | 19.16 → 18.32 |

The first Bistro Exterior pair shows a material whole-frame tail increase while measured GPU P95 fell. Opaque CPU P95 increased from 2.38 to 4.63 ms, Directional CPU from 2.43 to 3.98 ms and time outside the named scheduler passes from 8.97 to 16.10 ms. Present CPU P95 moved from 6.55 to 6.96 ms. Counting allocations occurs when physical storage changes. These timings alone do not establish an allocation-accounting cause.

A single reverse-order pair using the same two executables and identical Exterior inputs did not reproduce the slowdown. Phase 37 versus Phase 38 measured **56.04 → 57.36 FPS**, frame P95 **19.22 → 18.85 ms** and P99 **20.01 → 19.45 ms**. Scene CPU P95 was 6.67 → 5.95 ms and GPU P95 was 17.90 → 17.63 ms. Launch through the first settled observation took 39.32 → 35.49 s. The first adverse pair remains evidence. Strict Bistro Exterior whole-frame non-regression is **INCONCLUSIVE**. Sponza Day and Bistro Exterior remain below the sustained 60 FPS objective. [Reverse-order captures and telemetry](../../logs/pre_editor/phase-38/exterior-reverse.json)

| Dynamic scene | Peak board usage, MiB, 37 → 38 | Peak engine stores, MiB, 38 | Peak process working set, MiB, 37 → 38 | Launch to end of first settled observation, s, 37 → 38 |
|---|---:|---:|---:|---:|
| Sponza Day | 7,881 → 7,821 | 7,928 | 3,547 → 2,873 | 66.9 → 55.5 |
| Sponza Night | 7,867 → 7,907 | 7,928 | 1,775 → 2,946 | 63.5 → 61.3 |
| Bistro Interior | 5,756 → 5,633 | 4,704 | 570 → 565 | 22.5 → 37.7 |
| Bistro Exterior | 7,449 → 7,481 | 6,521 | 812 → 823 | 42.5 → 57.8 |

Each fresh profile included resource preparation and a timed settling observation. The launch column therefore cannot establish isolated load latencies. Bistro Interior took 15.2 s longer through that observation. Sponza Night also used 1,171 MiB more peak process working set in its pair, and its scene CPU P95 rose by 0.45 ms despite comparable whole-frame throughput. General loading, peak process memory and CPU non-regression remain unestablished. The four final saved-camera comparisons against Phase 37 were pixel-identical on both Bistro scenes. On Sponza Day 197 of 720,900 pixels differed by at most one 8-bit level. Five differed on Sponza Night, also by at most one. This is saved-camera preservation evidence. [Scene, build and frame identities](../../logs/pre_editor/phase-38/comparison.json)

The final dynamic runs had median GPU clocks from 1,335 to 1,470 MHz, 82–87 °C and 88.34–89.77 W. GPU utilization was 100% on both Sponza scenes and Bistro Exterior, and 93% on Bistro Interior. The matched scene settings do not remove hardware variation. Bistro Interior reached the frame targets in this pair with a higher scene-GPU P99, 9.78 → 10.17 ms. The earlier Phase 37 performance dispositions remain in force.

## GPU memory headroom and disposition

The unified ledger records logical storage for material texture mips, geometry arenas and dedicated buffers, object and indirect buffers, all three shadow pools, multisample and resolve targets, depth and picking, thumbnails, environment products and transfers. The move-only charge follows each physical owner. Leased aliases share its reservation. Driver-wide occupancy is sampled externally during the comparison. On this GPU the stable logical ceiling is the dedicated capacity, queried once on the owner thread. When the dedicated-capacity query is unavailable, the ledger records that fact and uses a bounded system-memory estimate. That fallback has no hardware measurement here. OpenGL controls physical residency after the last engine lease retires. Future attachments can use the same admission and retirement path. [Budget interface](../../GEngine/include/GEngine/Core/GpuMemoryBudget.h) · [Physical allocation owner](../../GEngine/src/Core/GpuMemoryBudget.cpp)

An initial implementation used startup free VRAM as a permanent logical ceiling and refused 1,085 stores on Sponza Day and 964 on Night. The final candidate admitted all four stress fixtures with **zero refusals and zero live engine charges at shutdown**. Under the Sponza peak, material textures accounted for 5,120 MiB and shadow stores for 2,560 MiB. Sponza Night reached 7,907 of 8,192 MiB board-wide, leaving 285 MiB observed headroom. Engine logical and board-wide peaks have different scopes and can occur at different times. A 1080p RGBA16F attachment alone needs 15.82 MiB single-sample or 63.28 MiB at four samples, before a resolve target, other intermediates and driver overhead. Admitting overlapping generations matters more here than the steady 4.54 MiB environment set. [Initial refusals and final peak breakdowns](../../logs/pre_editor/phase-38/comparison.json) · [Native Editor shutdown](../../logs/pre_editor/phase-38/ui-03/gpu-memory.csv)

Texture compression remains a separate experiment requiring Owner visual approval. The four HDR sources and ordinary material pipeline use the original lossless inputs. The earlier BC7 result saved 149.33 MiB across three 4K Sponza textures. New BC5 and BC4 samples saved 75% and 50% of their material payloads, respectively, with measured nonzero visual error. [Compression measurements and comparison images](PHASE_38_TEXTURE_COMPRESSION.md)

## Evidence and recovery

The component-authoring verifier accepted the final-source observations for all 16 frozen UI rows. Each measurement identifies its original executable. The original four large scenes, their four Lighting Stress copies and Mixed Independent Shadows match their earlier SHA-256 values. The Git index and two unrelated pre-existing source edits match their entry identities. The runtime manifest's three processing shaders match the installed Release bytes. [Component evidence](../../logs/pre_editor/phase-38/handoff-01/component-coverage.json) · [40 changed source, shader and test files](../../logs/pre_editor/phase-38/handoff-01/source-membership.json) · [Preservation record](../../logs/pre_editor/phase-38/handoff-01/delivery.json)

An early intake helper stopped after publishing two assets. Its partial, unregistered Venice staging directory and log are retained. The subsequent native intake completed Venice and Night and verified Studio and Sunny. The deliverable's four project sources were independently checked against the official hashes. The original failed performance-observer sample was excluded and its raw record retained. The disposable stress profiles have no remaining derived texture records. Cleanup included 666 records totalling 8.04 GiB logical across the four final runs, both reverse-order profiles' texture records, and 15 regenerable private benchmark catalogue indices. The ordinary Editor and project caches remain available. [Intake recovery](../../logs/pre_editor/phase-38/sources-01/import-02.log) · [Texture cache cleanup](../../logs/pre_editor/phase-38/delivery-cache-cleanup.json) · [Index cleanup](../../logs/pre_editor/phase-38/handoff-01/benchmark-index-cleanup.json)

Retain the 60 FPS objective, the historical first-use and frame-tail findings, OD-11 **INCONCLUSIVE**, and formal performance qualification **SUSPENDED**. The PRE_EDITOR phase-execution workflow requires Owner disposition of a production timing failure before formal READY. This candidate is unsealed. Phase 39 remains pending.
