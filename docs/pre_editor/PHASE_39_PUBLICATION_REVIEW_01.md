# Phase 39 · Owner acceptance and publication handoff

**APPROVED_WITH_DOCUMENTED_EXCEPTIONS.** The Owner passed final visual and functional inspection of the ordinary Release x64 Editor and issued `APPROVE PRE_EDITOR PHASE 39`. The reviewed executable is `bin/Release/GEngineEditor/GEngineEditor.exe`, SHA-256 `6c912c25f4d6a5c407efbfa5893a67d4d6b0b794d2c1b18356f8caf9a82574c4`. The predecessor is the published Phase 38 commit `8ad534232da7c5b609a88de2bc5204d1a6eec1ea`. The seal, completed journal and remote branch and tag establish publication.

## Accepted delivery

The Forward PBR receiver samples diffuse irradiance in its published E/π normalization, roughness-selected GGX prefilter mips and the shared BRDF integration LUT. It restores the environment radiance scale once, including Sunny Country Road's factor of two. Metallic, roughness, Fresnel and material AO govern indirect light. The Editor exposes independent environment rotation, IBL intensity and sky visibility. Published generations retain their leases during transactional replacement and retire safely. [Phase 39 review](PHASE_39_REVIEW.md) · [Sampling contract](PHASE_39_IBL_CONTRACT.md)

The Owner accepted Environment Showcase, its IBL-only companion and the four saved Sponza and Bistro IBL Showcase variants, including their presentation cameras and verified 512 × 288 Scene cards. The ordinary RenderingShowcase project retains the original assets, frozen Lighting Stress scenes and Mixed Independent Shadows. The project and its caches remain outside the engine checkpoint. [Owner inspection guide](PHASE_39_OWNER_REVIEW.md)

## Performance and capacity dispositions

| Criterion | Accepted result and scope |
| --- | --- |
| Incremental IBL GPU cost | The **+0.60 ms** receiver P95 ceiling was met in the documented Bistro Interior pair. At fixed 1920 × 1080, 4× MSAA, 16× AF, High shadows, 32 lights and six independent shadow owners, combined-motion P95 was **4.8794 ms off and 4.8640 ms on**. The stationary increment was **+0.0482 ms**. The result applies to this workload and its measured hardware conditions. [Performance evidence](PHASE_39_PERFORMANCE.md) |
| Large-scene frame targets | Sponza Day measured **52.34 FPS**, P95 **20.25 ms**, P99 **20.74 ms**. Bistro Exterior measured **51.77 FPS**, P95 **21.03 ms**, P99 **28.73 ms**. The retained objectives are sustained **60 FPS**, frame P95 **≤16.67 ms** and P99 **≤20 ms**. Sponza Day scene CPU P95 increased from **5.36 to 6.95 ms**. Bistro Exterior strict whole-frame non-regression and OD-11 remain **INCONCLUSIVE**. Formal performance qualification remains **SUSPENDED**. [Frozen workload comparison](PHASE_39_PERFORMANCE.md) |
| Direct Bistro Exterior → Sponza Day switch | Their 246 distinct large material mip chains alone require **9,227,468,490 bytes**, approximately **8,800 MiB**, against an **8,192 MiB** logical admission limit. The direct switch can be refused. The active Bistro scene survived, pending allocations retired, and the process exited with zero live tracked bytes. The verified same-session route is **Environment Showcase - IBL Only → Sponza Day - IBL Showcase → Sponza Night - IBL Showcase**. Night reused all 72 Day textures with zero new material uploads. [Transition review and Owner instructions](PHASE_39_RESOURCE_TRANSITION_REVIEW.md) |
| Earlier findings | Loading, scene CPU and peak process-memory non-regression remain open. Phase 38's strict **1 ms** cold interactive processing gate remains **FAILED** with its original candidate-specific publication exception. Low retains the original **250 ms** reference bake workload. Earlier adverse measurements and exceptions stand. [Phase 38 publication handoff](PHASE_38_PUBLICATION_REVIEW_01.md) |

## Bistro AO and indoor lighting

The original Bistro FBX connections and decoded textures confirmed red occlusion, green roughness and blue metalness. All 191 AO-bound materials selected source images whose red channel was zero throughout. The production receiver honors authored zero AO. The two visual showcase variants use their existing 157 local material descriptors with AO strength zero. The original assets and frozen benchmark assignments retain their original semantics. [Original-source comparison](PHASE_39_RESOURCE_TRANSITION_REVIEW.md)

The single environment fills recessed Sponza stone and areas under Bistro tables. Bistro's metal fittings reflect the studio environment indoors. The current sampler cannot represent nearby walls and chairs in reflections, local reflection parallax or spatial variation in indirect irradiance. Local box-projected reflection probes and spatial irradiance GI remain future architectural candidates. [Observed indoor and outdoor results](PHASE_39_REVIEW.md)

## Prospective work requiring separate activation

- **GPU texture residency.** Evaluate role-aware BC7, BC5 and BC4 cooking with the existing asset pipeline. Measure actual GPU memory and loading costs, preserve material channels and original source assets, and obtain separate Owner visual acceptance before adopting a lossy format.
- **Memory-aware staged scene transitions.** Evaluate a recoverable low-memory path when both documents exceed admission capacity. Preserve unsaved-edit handling, cancellation, visible loading status, recovery and the ordinary transactional path wherever both documents fit. The existing memory limit and authored quality remain binding.
- **Phase 43 visual review.** Carry forward the large-scene realism review and adaptive high-resolution thumbnails. The prospective 1024 × 576 and 2048 × 1152 tiers complement the existing 512 × 288 cards and require measured generation cost, bounded residency and Owner visual acceptance. [Phase 43 requirements](PHASE_38_PUBLICATION_REVIEW_01.md)
