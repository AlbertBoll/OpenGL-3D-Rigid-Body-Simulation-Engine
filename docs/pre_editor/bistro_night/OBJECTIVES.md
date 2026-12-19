# Bistro Night research and stopping rules

The Owner's 19 December 2026 UTC clarification applies to the active campaign. All prior scene investigation, visual controls, reference renders, timing trials and work on the full lighting field carry forward. The [selected visual implementation](RESEARCH.md) provides the quality reference for optimization.

## Mandatory success criteria

**Success requires both substantial visual agreement and at least 30 FPS in each of the two representative workloads on the RTX 3070 Laptop.** Stationary and free-camera navigation must each achieve at least 30 FPS. A combined average cannot compensate for a miss in either group. This is mandatory even if the visual match is excellent.

1. Within that frame budget, maximize fidelity to the Owner-supplied NVIDIA nighttime image and matched Blender Cycles renders across the scene. Inspect natural illumination, exposure, colors, multiple diffuse bounces, emission, soft shadows, occlusion, architecture, material relief, reflections and consistency away from the reference camera. Measurements support visual review. The Owner decides visual acceptance.
2. When the strongest visual implementation is slower than 30 FPS, prioritize architectural and algorithmic optimization. Defer new expensive visual features. Continue evidence-driven optimization until both workloads reach 30 FPS or a termination condition below applies. Meeting the frame budget alone does not establish visual agreement.
3. Preserve 1920 × 1080 physical pixels, 4× MSAA, 16× AF, High shadows, Full textures and geometry, the strongest valid High Fidelity lighting, all contributing emitters, the lossless residency work and the 1,024 MiB GPU reserve. No silent or explicit fidelity reductions, frame reuse, reduced resolution, interpolation, disabled lighting terms, smaller light or shadow lists, sample reductions, artificial fill, per-view corrections or substitution of another lighting tier.

## Protect existing scenes

The 30 FPS criterion applies only to Bistro Night. Existing scenes retain their prior performance, memory and visual requirements. Select shaders and storage by verified lighting layout, receiver capabilities and view format. Only receivers that need emissive transport may evaluate it. Trace geometry and integrate glossy lobes only for samples with a relevant response. Preserve coverage, gradients, every contributing light and every required sample.

Before publication compare Sponza, Bistro Day and Sun Temple on the preserved pre-Night Release and the final ordinary Release. Match projects, cameras, native lighting configurations, detail, viewport, monitor, cache state for timed frames and measurement windows. Check frame intervals, GPU work, draw counts, managed allocations, board headroom and image differences. Investigate and correct material regressions. These focused comparisons leave the full earlier qualification requirements in force.

## Measurement and decision record

* Measure an uncapped Release x64 Editor on representative stationary holds and continuous free-camera trajectories, separately from image readback, offline baking and the showcase recording. Use the same scene, settings and poses for matched comparisons. Run an ordinary installed Release x64 control. Compute each group's FPS as its timed frame intervals divided by their total elapsed seconds. Thirty FPS permits 33⅓ ms per frame on average. Include stalls inside the windows. Report window results, distributions, GPU pass times, memory, sampling and both deficits. Never infer application throughput from video cadence or display refresh.
* Report instrumented pilot tests during the full bake as optimization evidence only. Decide the performance objective using the strongest stable final scene with no simultaneous solver. Keep all inherited performance, latency and scalability obligations for separate qualification.
* For a faster path, compare resolved linear HDR and displayed images and test changed data handling. Prefer byte equality. Investigate any disagreement before adoption. A different image needs its own visual and reference evidence. Count meaningful gains only when matched timings exceed normal variation without compromising quality, stability or resource safety.
* Track independent changes individually. A control suppressing a contribution can attribute cost only. Repeats, measurement repairs and subvariants of one idea do not count as distinct experiments.

## Termination and outcome

Stop research at the first applicable condition.

1. The visual objective is substantially achieved and **both** representative workloads achieve at least 30 FPS.
2. Three consecutive materially distinct optimization or architectural experiments produce no meaningful improvement.
3. Further progress requires a separate major rendering subsystem or architectural campaign. Identify the missing capabilities and the evidence for that boundary.
4. Hardware or storage constraints prevent safe continuation.

If either workload is below 30 FPS, or the evidence to establish 30 FPS is unavailable, report **INCOMPLETE**. Preserve the strongest stable implementation and the failed experiments. State the specific stopping condition, remaining visual gap, measured performance shortfall and blockers. Build, video verification and publication are independent of performance acceptance.

## Delivery

Build the complete solution in ordinary Release x64. The Owner authorized a combined GitHub checkpoint on `origin/pre-editor/refactor` for the integrated lighting, renderer performance, GPU residency, Release corrections and Bistro Night source and reports, even if the target is missed. Use the annotated non-approval tag `pre-editor-bistro-night-integrated-checkpoint`. Leave licensed assets, generated scenes and lighting, executables, local evidence, recordings and unrelated work out of the remote snapshot. Preserve old baselines and the 20 GiB disk floor. Use only the system drive for writes. Phase 43 remains rejected and unpublished.

Record the exact final review scene in the ordinary maximized Editor with the existing window capture and NVENC H.264 workflow. Include the loading UI and FPS from load initiation through five seconds of real-time camera input. Use VSync and a 60 FPS cap for this take, preserving the full quality configuration and actual render cadence. Deliver the local 1080p60 MP4 as `ShowcaseVideos/Final 60 Hz/Bistro_Night_High_Fidelity.mp4`. No engine changes for recording or post-production timing changes. Stop after the final report and checkpoint publication.
