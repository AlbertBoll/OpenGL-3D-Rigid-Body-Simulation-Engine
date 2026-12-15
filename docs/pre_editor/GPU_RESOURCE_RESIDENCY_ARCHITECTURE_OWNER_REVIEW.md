# GPU resource residency architecture · Campaign B

**Scoped Owner PASS · 14 December 2026, Pacific time · Current development baseline**

**Ordinary Release x64** · NVIDIA RTX 3070 Laptop GPU, 8 GiB · [Checkpoint and dependencies](../../pre-editor-checkpoints/campaign-b-gpu-residency-approved.json) · [Exact build](#exact-release-and-recovery) · [Eight windows](#eight-performance-windows)

## Owner decision

The Owner completed manual review and approved **Campaign B — Transactional GPU Resource Residency**. The selected source and the reviewed standard Visual Studio Release x64 build are the current development baseline on `pre-editor/refactor`, identified by `pre-editor-campaign-b-gpu-residency-approved`. The Owner authorized a checkpoint commit, annotated tag and remote push.

The PASS covers transaction planning, exact backing, reader-safe retirement, presentation and recovery. Phase 43 remains **rejected and unpublished**. All historical gates, misses and exceptions keep their original dispositions. Formal renderer qualification remains open, as do the moving Frontage P99 miss, cold-start regression, loading stalls, thumbnail limits, reflection defects and residual light leaks. Campaign A remains investigation evidence. This decision starts no further campaign.

## Measured handoffs

The unchanged Editor reproduced the Bistro → Sponza refusal. It had parked all 202 outgoing material images and still had only **340 MiB** for a **378 MiB** environment operation. The revised Editor had **723.72 MiB** at the same boundary with the full 1,024 MiB reserve intact. The ordinary Editor completed two full-quality round trips. Cancellation preserved an unsaved edit and its Undo history. A separate diagnostic restored the previous document after a forced late refusal.

| Owner decision point | Result on the reviewed build |
| --- | --- |
| First round trip | Sponza start 67.16 s → Bistro 59.24 s → Sponza 46.90 s |
| Warm round trip | Bistro 41.02 s → Sponza 45.49 s |
| Highest managed charge | 6,195.16 MiB, zero allocation refusals and zero live bytes on exit |
| Largest rollback file set | 453.33 MiB across the four switches. The control used up to 2,837.33 MiB |
| Costs still visible | Cold Sponza was 4.65 s slower than the control. A cold opening update took up to 2.21 s. A deliberately late diagnostic rollback took 28.65 s |
| Submission results | 8/8 absolute and 7/8 Recovery-relative passes. **Moving Frontage P99 missed** |

The [controlling roadmap](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md) and [Campaign A](SYSTEMATIC_PERFORMANCE_INVESTIGATION_OWNER_REVIEW.md) set the starting point. This is an implementation and a bounded check on one machine. Formal renderer qualification remains open.

## What changed

1. **Calculate the overlap before decoding the scene.** [InventoryScene](../../GEngine/src/Project/SceneResourceInventory.inl) reads the authored references, imported defaults and instance overrides, texture headers and source digests, geometry counts, lighting dependencies and environments on a worker. [SceneTransitionPlan](../../GEngineEditor/src/SceneTransitionPlan.h) combines that inventory with the live owner ledger, current render targets, incremental MSAA, picking, post-processing and shadow costs. Static lighting prepares after the plan balances. Cached and retiring stores stay in live usage. One physical store shared by aliases counts once.
2. **Use the existing allocator at every real boundary.** [Forecast](../../GEngine/src/Core/GpuMemoryBudget.cpp) applies the existing lighting reserve prospectively. Above the existing 32 MiB static-lighting threshold the reserve is one eighth of dedicated capacity. On this device, protected room is the smaller of remaining logical capacity and current NVX availability, each less the reserve, clamped at zero. The plan targets enough space for expected peak overlap. Its hard floor uses proven requirements only. The allocator and driver can still refuse. The plan grants no spendable credit.
3. **Choose the cheapest exact recovery source.** [The cache](../../GEngine/src/Project/DerivedTextureCache.inl) checks source SHA-256, interpretation, dimensions, format, payload, revision and, for generated mips, the producer and driver key. It holds a read handle that denies writes and deletion. A new record must decode to the upload bytes. A complete pin covers the whole image. A base-only pin covers level zero. [The transfer](../../GEngineEditor/src/DerivedMipTransfer.h) admits a generated tail only after completion and verification. Optional cache writes get one bounded lock attempt. Under contention the fill can be skipped.
4. **Retire only what is safe.** [The residency ticket](../../GEngineEditor/src/SceneOpeningResidency.h) prefers fully backed images, then dedicated imported static meshes with immutable CPU geometry, then partially backed and uncovered stores. It skips shared or leased versions, arena pages and unsupported layouts. Private HDR sky faces can participate. Uncovered rows are read in at most 2 MiB slices, written to delete-on-close storage and compared after decoding before exchange. Opaque alpha is omitted only when exact expansion was verified. Scratch is capped at 3 GiB with a 32 MiB free-space check above each file. The existing derived cache stays bounded at 6 GiB, 1,024 records and 2 GiB disk reserve.
5. **Commit after a real presentation.** [The host](../../GEngineEditor/src/ProjectEditorHost.cpp) stops speculative work, polls a GL fence without waiting on the CPU, and checks current and retired registry versions. The old document, unsaved edits, selection, workspace and Undo history survive while the new session draws an input-disabled trial. Each visible pane must have valid color, picking, snapshot and matching extent generation. The next scheduler tick after the swap releases the old session, updates recent projects and enables input. A deliberately empty workspace has no viewport requirement.
6. **Unwind in dependency order.** Cancel outstanding work, drain its workers and last GPU use, release the trial, restore previous view settings, rebuild exchanged versions and refresh the prior scene. Recovery uses the retained document without rereading the saved scene. If exact restoration is temporarily blocked, the Editor keeps the ticket and offers explicit retry. It never silently substitutes lower quality.

### Ownership and consolidation

[Registry checks](../../GEngine/include/GEngine/Assets/AssetRegistry.h) and [scene resources](../../GEngine/src/Renderer/SceneRenderResources.cpp) distinguish the internal instance → template → pipeline references from outside readers, by exact version. A non-transferable scene reader can refuse the switch. An outstanding project image lease keeps its original version charged. A stable handle needs room for two revisions before suspension. Both exchanges recheck exclusivity. A recovered image or mesh advances twice, invalidating stale observations. A future replacement can prepare a separate version, recheck the handle and revision before publication, and keep retired versions charged through final use. Streaming and Hot Reload remain future work.

The [opening path](../../GEngineEditor/src/SceneOpening.inl) replaces the material-only ceiling, late environment rescue and separate spot allowance with one plan, staged reclamation and a live capacity check. The [thumbnail path](../../GEngineEditor/src/ThumbnailPreparation.h) shares source identity, alias, sampler and environment estimates. A border sampler anywhere in a group prevents reuse of incompatible packed storage. The existing lossless packed representation is retained where proven. There is no scene-name branch, lossy default, general pool, sparse allocation or streaming system. Shader code, selection rendering, PBR, reflection and GI algorithms are unchanged.

## Why the failed return now fits

[Control log](../../logs/pre_editor/campaign-b/switch/control/console.log) · [Release event trace](../../logs/pre_editor/campaign-b/switch/integrated03/opening.csv) · [Measured bytes and images](../../logs/pre_editor/campaign-b/ordinary-analysis.json)

[Local diagram of control and candidate headroom at environment admission](../../logs/pre_editor/campaign-b/admission.svg)

The control admitted Sponza's materials, then ran out of exclusive material images at 73.26 s. Its 5,983.88 MiB managed total at the last exchange did not imply enough physical GPU room. It returned to Bistro at 93.54 s. The recovered Bistro crop matched its pre-request crop exactly. One allocation refusal was already visible before the failed return. The 378 / 340 MiB message came from the later capacity check.

The new plan counts the largest set of stages that coexist. It adds lighting to the larger of the lighting staging requirement and the material plus geometry path. On the latter path it adds the largest of mip capture, environment products plus transient source and transfer, or products plus first-frame shadows and additional view storage. Lighting uploads precede material work. Mip transfers drain before sky work. Serialized sky bakes share the peak transient allowance. The existing viewport remains charged.

| First Sponza return, MiB | What the Editor measured or estimated |
| --- | --- |
| After the last outgoing GPU use | 4,330.44 live, including 3,680.17 textures, 213.90 geometry, 267.74 environment and lighting, 168.23 views and 0.41 submission. Growth room 1,950.11 |
| Additional demand forecast | 5,120.00 images + 165.69 geometry + 62.99 lighting + 343.61 environment products + 320.00 shadows = **6,012.28**. The 34.00 environment transient and 21.33 mip buffer each fit inside the shadow allowance at separate times |
| Before preparing incoming lighting | 4,043.89 retired. 286.55 still live. The new device sample allowed **6,035.99** additional MiB |
| Before environment work | 5,618.94 live. Device availability 1,747.72 less 1,024 reserve left **723.72**. Environment peak 377.61. Products plus first shadows 663.61 |
| At the managed high point | 5,120.17 textures + 191.53 geometry + 394.71 environment and lighting + 320.00 shadows + 168.23 views + 0.52 submission = **6,195.16**. After commit 6,078.97 remained |

The first return reclaimed 171.89 MiB of dedicated meshes and an exclusive 192 MiB HDR sky in addition to the materials. The warm return had 731.85 MiB available before sky work. Earlier in that transaction, the first balanced sample cleared the 6,012.28 MiB forecast by only 1.83 MiB. Live rechecks matter even on a successful run. Neither pair shared material stores across these two scenes. Pins reduced transfer costs. They did not reduce the bytes required by the live full-quality images.

Geometry, lossless channel packing, final view extents, relevant shadow owners and free device memory are estimates until actual admission. The alternate expanded-image and whole-arena scenario was 7,084.28 MiB on the first return. It shows sensitivity to format and allocation choices. The live checks enforce safety. Exhausted safe retirement, missing exact recovery storage or a changed device budget can still cause refusal. There is no automatic retry or reserve reduction.

### Cost of making room

All quantities below are MiB of resource payload except counts. The pinned prefix, dedicated mesh bytes and uncovered readback sum to the retired payload before rounding. Disk is the verified temporary file set. The last column records optional GPU reads to persist or check **incoming** generated mips separately from outgoing rollback.

| Switch | Images / meshes retired | Retired | From pins | From CPU mesh | GPU readback | Disk | Incoming mip capture |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| First Bistro | 52 / 57 | 4,086.99 | 3,690.67 | 118.99 | 277.33 | 208.00 | 573.33 |
| First return | 175 / 1,094 | 4,043.89 | 3,333.33 | 171.89 | 538.67 | 453.33 | 448.00 |
| Warm Bistro | 48 / 0 | 4,096.00 | 4,096.00 | 0 | 0 | 0 | 344.00 |
| Warm return | 176 / 979 | 4,033.77 | 3,677.33 | 149.77 | 206.67 | 206.67 | 117.33 |

For the first two switches, temporary storage fell **92.67% and 83.95%** against the ordinary control's 2,837.33 and 2,824.29 MiB. Against Campaign A's [instrumented lossless readbacks](../../logs/pre_editor/campaign-a/switch/lossless.json) of 3,754.67 and 3,680.17 MiB, outgoing readback fell **92.61% and 85.36%**. The earlier return failed. These are recorded workload comparisons across different binaries. The readback comparison uses a diagnostic baseline because the ordinary control exposes file sizes only.

## Ordinary Editor experience

I used a fresh isolated profile and a byte-verified detached copy of the saved Showcase. Cold means an empty private derived cache. The OS and driver caches were left alone. The same [Content Browser gestures](../../logs/pre_editor/campaign-b/switch/integrated03/actions.csv) and saved view, fixed 1920 × 1080, 4× MSAA, 16× AF, High shadows, VSync and saved 165 FPS setting were used for the [control](../../logs/pre_editor/campaign-b/switch/control/run.json) and [candidate](../../logs/pre_editor/campaign-b/switch/integrated03/run.json). The client was 2560 × 1360 on the LG 4K display. The sole engine override was the existing loading trace. The time origin is the Editor request, excluding browser navigation, pointer travel and dialog time.

| Open | Control result, s | Candidate to presentation, s | First feedback, ms | Longest update gap, ms | Gaps >500 ms | Material uploads, MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [Sponza cold](../../logs/pre_editor/campaign-b/switch/integrated03/s0.png) | 62.51 | 67.16 | 744.50 | 1,935 | 9 | 3,840.00 |
| [Bistro first](../../logs/pre_editor/campaign-b/switch/integrated03/b1.png) | 78.68 | 59.24 | 15.05 | 2,206 | 7 | 2,760.13 |
| [Sponza return](../../logs/pre_editor/campaign-b/switch/integrated03/s1.png) | 93.54 to refusal and recovery | 46.90 | 23.94 | 158 | 0 | 4,554.67 |
| [Bistro warm](../../logs/pre_editor/campaign-b/switch/integrated03/b2.png) | — | 41.02 | 30.43 | 208 | 0 | 3,333.46 |
| [Sponza warm](../../logs/pre_editor/campaign-b/switch/integrated03/s2.png) | — | 45.49 | 25.82 | 157 | 0 | 5,002.67 |

Cold startup regressed **7.43%**. First Bistro improved **24.71%** with the same material upload bytes. No successful control return exists for a speedup ratio. The return uploaded 128 MiB less than the failed attempt. Warm uploads can grow because cached mip chains are uploaded directly. The startup also captured 714.67 MiB of incoming mips.

First return spent 13.78 s through retirement and lighting admission, 30.66 s preparing scene resources, 2.19 s through environment readiness and 0.28 s through trial and commit. Those stages took 9.05, 33.23, 2.95 and 0.26 s on the warm return. The first Bistro environment stage took 12.07 s versus 1.90 s warm. Six of the seven first-Bistro gaps over 500 ms and six of the nine cold Sponza gaps occurred during environment preparation. The stage timing includes main-thread and driver work and does not identify the responsible individual call. The update gaps measure the opening scheduler. Campaign A measured swap intervals separately. Neither is a direct measurement of desktop input latency.

The Editor yielded between preparation steps. The reported interval from the presentation mark to input enable was 0.2–0.3 ms. The opening scheduler targets four calls, 4 MiB and 2 ms per update, with separately bounded recovery slices. An indivisible first upload can exceed the byte target and individual calls can run longer. Stale work is cancelled and drained before its owners disappear. A speculative scene card may use resident or cached data, but cannot retire the open scene. The first Bistro card estimated 4,225 MiB against 193 MiB of spare capacity and the Sponza card 5,726 against 1,629. Both were deferred with a direct-open or explicit-retry message. The existing unreadable published preview cards for Kloppenheim and San Giuseppe were also observed in the control. These preview limits remain visible.

| Visit | Managed after publication | Process local peak | Minimum local budget margin | Board peak | Private CPU peak |
| --- | ---: | ---: | ---: | ---: | ---: |
| Sponza cold | 6,084 | 6,387 | 862 | 6,826 | 7,343 |
| First Bistro | 4,650 | 6,479 | 770 | 6,826 | 7,888 |
| First return | 6,079 | 6,437 | 812 | 6,991 | 7,866 |
| Warm Bistro | 4,628 | 6,372 | 877 | 6,811 | 8,000 |
| Warm return | 6,079 | 6,440 | 809 | 6,880 | 7,804 |

All memory columns are MiB. [Managed charges](../../logs/pre_editor/campaign-b/switch/integrated03/gpu-memory.csv) follow actual store lifetimes. [Process local](../../logs/pre_editor/campaign-b/switch/integrated03/wddm.csv), [board](../../logs/pre_editor/campaign-b/switch/integrated03/board.csv) and [private memory and disk](../../logs/pre_editor/campaign-b/switch/integrated03/rollback.csv) are independent samples about every 400, 500 and 180 ms, from launch or drag through a settled crop. Sub-sample peaks can be missed. The control reached 6,270.39 managed, 7,097 board and 8,244 private MiB. First Bistro's local peak increased by 287 MiB. The chief gain is **when** space becomes available.

## Quality and recovery

**Ordinary presentation.** Every successful draw recorded 1920 × 1080, 4 samples, 16× anisotropy, five 4096² depth layers and valid environment, local probe and reflection state. The directional map bound 401 Sponza or 127 Bistro static draws with no fallback. Against the control the 930 × 502 displayed crop changed at three pixels in Sponza and none in Bistro. Successive returns changed 9 and 15 pixels in Sponza, none in Bistro. Maximum RGB difference was one 8-bit level. These comparisons sample the settled viewport. Exact storage checks are separate.

**Cache protection.** [Open-only access probes](../../logs/pre_editor/campaign-b/pins.py) checked every one of 492 derived records. All were readable. The [live session](../../logs/pre_editor/campaign-b/switch/integrated03/pins-live.json) denied both write and delete access to 72 base and 72 mip records, 3,656.53 MiB on disk. [After exit](../../logs/pre_editor/campaign-b/switch/integrated03/pins-closed.json) the same 492 headers and lengths remained and none denied access.

**Unsaved edit and cancellation.** On the second Sponza return I selected `decals_1st_floor` and moved X from −11.12 to −10.92 m. The edit made the map stale and the Editor correctly used the fallback. Opening the browser cleared selection before the request. I chose to leave the detached document, then sent Escape after the [fourth retirement](../../logs/pre_editor/campaign-b/switch/integrated03/cancel.json). By cancellation handling, six images totaling 512 MiB had retired. The Editor restored all 536,870,904 bytes in 2.36 s, 3.84 s from request, with no rollback files. The longest opening update gap was 26.37 ms.

The [status](../../logs/pre_editor/campaign-b/switch/integrated03/afterStatus.png) retained the unsaved indicator and the original scene. Revision 2, dirty state and the selection at request survived. I reselected the same entity, ID `2740774896988696049`. [Edited](../../logs/pre_editor/campaign-b/switch/integrated03/dirtyProps.png) and [recovered](../../logs/pre_editor/campaign-b/switch/integrated03/afterProps.png) Properties crops were identical. [Undo](../../logs/pre_editor/campaign-b/switch/integrated03/undo.png) returned to revision 1, clean state, the original Properties and all 401 lit draws. The request and recovered viewport crops differed at three pixels by one level.

**Held reader and late refusal.** A [private diagnostic](../../logs/pre_editor/campaign-b/reader03.json) linked a detached copy of the Editor host against the reviewed engine. It injected one refusal after Sponza drew successfully and before swap. The [trace](../../logs/pre_editor/campaign-b/switch/reader03/opening.csv) has no incoming publication or input enable. A 21.33 MiB Bistro image stayed live under a reader. Its native name 190 and revision 1 stayed constant. Suspension remained unavailable until the reader released it.

The diagnostic restored 4,202,237,554 bytes across 175 images and 965 dedicated meshes in 28.65 s including verification. [SHA-256 block comparisons](../../logs/pre_editor/campaign-b/switch/reader03/reader.csv) matched all 222 samples across the lease, a fully pinned image, a base plus uncovered mip tail, and all levels of a six-face HDR sky. The three exchanged handles advanced from revision 1 to 3. Document revision, selection and dirty state matched. [Before](../../logs/pre_editor/campaign-b/switch/reader03/before.png) and [after](../../logs/pre_editor/campaign-b/switch/reader03/after.png) crops were pixel-identical. The diagnostic also checked single-level 13 × 7 RGBA storage, stale revision refusal and packed sampler aliases with and without a border requirement.

[Recovery checks](../../logs/pre_editor/campaign-b/integrity.json) passed. Both processes exited zero with zero live managed bytes and no outstanding temporary files. The diagnostic's [WDDM sampler](../../logs/pre_editor/campaign-b/switch/reader03/segment.log) exited 1 with `STATUS_PROCESS_IS_TERMINATING`. Its last complete sample was 7.11 s after the recovery crop and 0.10 s before Close. The [separate reduction](../../logs/pre_editor/campaign-b/switch/reader03-metrics.json) retains that failure. There is no final WDDM reading for the diagnostic. The ordinary run's sampler exited zero.

## Eight performance windows

The [frozen plan](../../logs/pre_editor/campaign-b/plan.json), [fixture](../../logs/pre_editor/campaign-b/fixture.json), [preflight](../../logs/pre_editor/campaign-b/preflight.json) and [collector](../../logs/pre_editor/campaign-b/baseline.py) fixed one visit per view in the order shown. Windows 10 build 19045, Ryzen 9 5900HX, NVIDIA 610.88, LG 4K, 1600 × 960 client, uncapped timing and the same physical 1080p quality settings. I used the archived Atrium measurement camera in the detached copy for these windows. Scene, descriptor, shader, lighting payload, seed, display, draw and preferences matched Campaign A. [Recovery](bistro_performance/cost.json) used earlier lighting maps and a different shader. Its thresholds remain binding. This comparison cannot isolate one cause.

Each cell shows **FPS / P95 ms / P99 ms**. After 120 warm submissions, the [interval reducer](../../logs/pre_editor/campaign-b/tails.py) took the first 2,000 consecutive application submission intervals on one thread per window. FPS is 1,000 divided by mean milliseconds. Percentiles use nearest ranks 1,900 and 1,980. [The cross-check](../../logs/pre_editor/campaign-b/score_eight.py) recomputed 16,000 intervals from QPC boundaries and compared unrounded values.

Absolute limits are ≥60 FPS, P95 ≤16.67 ms and P99 ≤20 ms. **Over** counts individual intervals exceeding 16.67 / 20 ms. Relative to Recovery, retain ≥95% FPS and limit increases to the greater of 5% or 0.2 ms for P95, and 5% or 0.5 ms for P99.

| View | Recovery | Campaign A | Campaign B | Over | Absolute | Relative |
| --- | --- | --- | --- | ---: | --- | --- |
| [Frontage still](../../logs/pre_editor/campaign-b/cost/frontage-stationary-intervals.csv) | 117.61 / 9.6714 / 10.5174 | 121.34 / 9.6323 / 11.3671 | 123.32 / 9.4200 / 10.1950 | 0 / 0 | Pass | Pass |
| [Frontage moving](../../logs/pre_editor/campaign-b/cost/frontage-camera-motion-intervals.csv) | 115.16 / 9.6187 / 10.5666 | 122.30 / 9.1843 / 10.0093 | 120.30 / 9.8290 / 11.3232 | 6 / 0 | Pass | **Miss P99** |
| [Terrace still](../../logs/pre_editor/campaign-b/cost/terrace-stationary-intervals.csv) | 114.64 / 10.0370 / 10.7681 | 114.51 / 10.0971 / 10.6971 | 114.33 / 10.0626 / 10.7235 | 0 / 0 | Pass | Pass |
| [Terrace moving](../../logs/pre_editor/campaign-b/cost/terrace-camera-motion-intervals.csv) | 106.92 / 11.3642 / 12.2568 | 109.67 / 11.1271 / 12.1319 | 108.16 / 11.2222 / 12.2866 | 4 / 0 | Pass | Pass |
| [Warehouse still](../../logs/pre_editor/campaign-b/cost/warehouse-stationary-intervals.csv) | 294.21 / 3.9903 / 4.2584 | 318.20 / 4.1296 / 4.4375 | 314.42 / 4.1167 / 4.4492 | 0 / 0 | Pass | Pass |
| [Warehouse moving](../../logs/pre_editor/campaign-b/cost/warehouse-camera-motion-intervals.csv) | 290.44 / 4.1978 / 4.8936 | 313.14 / 4.1380 / 4.4066 | 312.53 / 4.1448 / 4.5038 | 0 / 0 | Pass | Pass |
| [Atrium still](../../logs/pre_editor/campaign-b/cost/sponza-stationary-intervals.csv) | 123.07 / 9.1203 / 9.4539 | 130.23 / 8.5348 / 8.9839 | 130.09 / 8.5042 / 9.0092 | 0 / 0 | Pass | Pass |
| [Atrium moving](../../logs/pre_editor/campaign-b/cost/sponza-camera-motion-intervals.csv) | 116.22 / 9.6524 / 10.1180 | 125.54 / 9.1457 / 9.5230 | 125.56 / 9.1514 / 9.5730 | 0 / 0 | Pass | Pass |

**Moving Frontage is the one relative miss.** Its P99 of 11.3232 ms exceeded the 11.09493 ms cap by 0.22827 ms. Of 2,000 intervals, 28 exceeded that cap against an allowance of 20. [The longest run was nine](../../logs/pre_editor/campaign-b/cost/frontage-tails.json). Blocks five and six of eight contained 26 of the 28. The worst interval was 19.7867 ms. All 41 local samples in the window showed 4,861.22 MiB used with 2,387.78 MiB of margin. These data do not establish the cause. Campaign A recorded a different miss at still Frontage, which remains on record.

All eight retain `UNQUALIFIED_MAPPING` for unresolved token outcome. These are submission results. Scanout and displayed pacing remain unqualified. The [raw traces](../../logs/pre_editor/campaign-b/cost/release/) and [full-precision scorecard](../../logs/pre_editor/campaign-b/eight-windows.json) are retained. Each Editor and WDDM observer exited zero. Each GPU ledger closed with zero live bytes and zero refusals. The [inherited collector](../../logs/pre_editor/phase-42/stage-4b/abba-01/run.py#L36) stops the auxiliary typeperf sampler explicitly, recording exit 1 in all four sessions. It supplies no submission times. No scored window was rerun.

## Exact Release and recovery

The base is `2945fa100f80b995c86d8c58fa131df4081fd6db`, the commit behind `pre-editor-local-release-baseline-provisional` on `pre-editor/refactor`. I used the ordinary Visual Studio 2022 solution and MSVC 14.44.35207. The [final build log](../../logs/pre_editor/campaign-b/integrated-03-build.log) records zero errors and zero warnings. [The invocation](../../logs/pre_editor/campaign-b/integrated-03-build.json) was `MSBuild.exe GEngine.sln /t:GEngineEditor /p:Configuration=Release /p:Platform=x64 /m:4 /nr:false`.

| Local artifact | SHA-256 |
| --- | --- |
| Reviewed executable inside `integrated03.zip` | `9f8038ddf761e5ee1d2472c338506b62ce9ab9537fbb79645e0cdff4c31d133a` |
| [Preserved Release package](../../logs/pre_editor/campaign-b/integrated03.zip) | `aa9b07337067ff7fdbf4fa743b7871da51489bb7ca938e3cd813e1338a1e796f` |
| [Changed source overlay](../../logs/pre_editor/campaign-b/integrated03-source.zip) | `aba6f8371bf2672437ed27550b654dd750878ea74c40795c18ee9b92efc6b404` |
| [Source set, 971 members](../../logs/pre_editor/campaign-b/integrated03.json) | `d0b8246ffdad157e76fe10b7125794d7c28aac3e495007fadec8309ab2e4bb9b` |
| [Release runtime assets, 281 members](../../logs/pre_editor/campaign-b/integrated03.json) | `d4d78ffaa6f3a8f4bf1a08ef455e45c6cc02fdff3e32a11ed94e972520f00f89` |

The [32-file overlay](../../logs/pre_editor/campaign-b/integrated03-source.json) contains 29 modifications and three additions. The additions are `SceneResourceInventory.h`, `SceneResourceInventory.inl` and `SceneTransitionPlan.h`. The [Release package](../../logs/pre_editor/campaign-b/integrated03.zip) contains the Editor, 12 DLLs, 281 runtime assets and four matching libraries, at repository-relative paths. The executable is 8,785,408 bytes, PE AMD64. Use the entire package in a separate directory to inspect the exact build. The executable at the ordinary build path during publication had SHA-256 `9309c2a673eb3624dc3a3eb2ad39b543ac6fc432caa56e19ce16fe91c8c1578a`. It was left intact and is outside this PASS. The [preserved ZIP](../../logs/pre_editor/campaign-b-publication/preserved/integrated03.zip) matches the approved package byte for byte. The detached diagnostic is in a [different archive](../../logs/pre_editor/campaign-b/reader03.zip). No diagnostic switches are required for ordinary use.

Before building I preserved the [installed Release](../../logs/pre_editor/campaign-b/incoming.json) as [incoming.zip](../../logs/pre_editor/campaign-b/incoming.zip), including executable `dc5287e803c9175b096a6d85469b9b10e5341d2ef781212a7754be0ba7d1520c`. That was the control. I separately verified [Campaign A's measured package](../../logs/pre_editor/campaign-a/measured-release.zip). The [original Owner decision](LOCAL_RELEASE_BASELINE_INTEGRATION_OWNER_REVIEW.md#owner-decision) covers a different historical executable, SHA-256 `1396fdba8062d3f79883827c30eb28cb6063036f62bd10b28535ca1a63de39e3`. That binary was unavailable here. The source checkpoint and separate local executable identities are recorded above.

### Development record and limits

- The [initial engine compilation](../../logs/pre_editor/campaign-b/engine-01-build.log) failed on a naming conflict. The [first integrated candidate](../../logs/pre_editor/campaign-b/switch/integrated01/console.log) refused a switch because the reader check counted internal material dependencies as external readers. The correction counts references by version. [Candidate 02](../../logs/pre_editor/campaign-b/switch/integrated02-metrics.json) completed both cycles and cancellation, and its [diagnostic](../../logs/pre_editor/campaign-b/switch/reader/reader.csv) recovered. Review then found cache writer cleanup and contention risks, packed border aliases, single-level storage and view restoration ordering. I preserved those results and checked the corrected build separately. Only the final ordinary binary entered the scored visits.
- [All existing dispositions](SYSTEMATIC_PERFORMANCE_INVESTIGATION_OWNER_REVIEW.md#limits-retained-failures-and-recovery) stand. This includes Campaign A's still Frontage P99 miss, Outline's three misses, Stability, the older cold and stress misses and scoped exceptions, all prior relative baselines, OD-11 and Bistro Exterior, the daylight misses, GI-2 rejections and pilot exceptions. Phase 43 remains rejected and unpublished. The 32-light and six-owner workloads, dirty-shadow limits, D0, PERF65-04 and Milestone D exit remain unqualified. Expensive selection, the Entry reflection gap, light leaks, collision integration, the isolated Jolt failure and roadmap lighting obligations remain open.
- [Final input checks](../../logs/pre_editor/campaign-b/release-check.json) cover 6,624 paths including all 5,015 original project files. [Disk monitoring](../../logs/pre_editor/campaign-b/disk.csv) and [verified cleanup](../../logs/pre_editor/campaign-b/cleanup.json) show 90.30 GiB free at the start and a 74.94 GiB low. I removed 2,359 verified private cache files and 5,153 verified duplicate or disposable scratch files, 30.49 GiB in total across the campaign. 87.50 GiB remained after cleanup. The [local evidence inventory](../../logs/pre_editor/campaign-b/SHA256SUMS) and [closeout](../../logs/pre_editor/campaign-b/closeout.json) bind the measurements and report. I left the original project, Owner profile, cache, runtime dependencies and historical checkpoints in place.

**Evidence and scope.** The Owner approved the executable and package hashes above. Publication verification covered all 298 package members and the reviewed source overlay. No rebuild or accepted test was repeated. The [original handoff](../../logs/pre_editor/campaign-b-publication/preserved/GPU_RESOURCE_RESIDENCY_ARCHITECTURE_OWNER_REVIEW.md) retains the exact Markdown bytes identified by the Campaign B closeout. Links into `logs/` and Campaign A's investigation report refer to local evidence. They are separate from the source checkpoint. Sun Temple and San Miguel were unused.
