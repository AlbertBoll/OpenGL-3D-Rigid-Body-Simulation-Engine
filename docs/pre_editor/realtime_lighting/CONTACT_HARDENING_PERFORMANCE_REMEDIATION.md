# Contact Hardening performance and shadow filter compatibility

**Ordinary GEngine Editor · Release x64 · Local Owner review · 19–20 December 2026**

In Bistro Day, on the same 250 camera poses, **Contact Hardening improved from 32.55 to 68.49 FPS**. P95 fell from 50.11 to 18.99 ms. The largest cost was shading masked geometry that would later be hidden. The fix keeps the full finite-source filter and restores visibility-based rejection for compatible receivers.

**Bistro Night still misses 30 FPS while stationary.** With its authored Contact Hardening setting the opening view averaged 29.36 FPS, the demanding view 27.87 FPS and navigation 32.45 FPS. All four filters retained the same compact lighting and reflection paths. No dynamic shadow owner was active. The [four-filter tests](#all-four-settings-in-the-ordinary-editor) also cover Sponza, Sun Temple and Warehouse.

## Bistro Day root cause

Bistro Day has one active unrestricted directional light. Its authored **Per Light** setting resolves to the 3 × 3 PCF branch. **Contact Hardening** uses the authored finite source, with a half-angle tangent of 0.00462516. The existing selector excluded that source from the lightweight profile because the profile explicitly omitted the finite disk. That was a valid restriction on that program. The problem was that masked replay and the fast single-sun opaque path also depended on this selector.

| Active path at the opening view | Authored Per Light | Contact before | Contact after |
| --- | --- | --- | --- |
| High Fidelity / directional lightmap | 3 stores / 322 draws | Same | Same |
| Resident scene data and compact mask capability | Available | Available | Available |
| Full emissive-reflection compact path | Ineligible | Ineligible | Ineligible |
| Eligible baked mask groups | 71 | 71 | 71 |
| Owner recording and masked replay | Active | Inactive | Active |
| Mapped opaque base receiver | Lightweight single sun | Complete general program | Finite single sun |
| Directional depth bounds | Unneeded | Active | Active |

The full compact path requires the emissive-reflection layout and no ordinary forward light records. Day uses sparse surface lighting with a forward sun. Night uses the other layout. Day's change was a receiver fallback within the forward path. The High Fidelity data remained compatible at 419,045,136 GPU bytes. No GPU allocation was refused. The old path even retained the 33,177,600-byte ownership texture after switching from Per Light but stopped using it. [Before path records](../../../logs/pre_editor/unified-showcase/contact-hardening/initial/paths.csv) · [After path records](../../../logs/pre_editor/unified-showcase/contact-hardening/dedicated/paths.csv)

On a dense foliage pose, direct masked shading previously ran **23,777,815** fragment invocations. The selected implementation ran **19,302,756** inexpensive ownership invocations and **898,972** masked shading invocations. At the opening view, full masked work fell from 2,229,779 to 297,787 invocations. These are separate GPU queries outside the timing windows. [Before counts](../../../logs/pre_editor/unified-showcase/contact-hardening/initial/queries.csv) · [After counts](../../../logs/pre_editor/unified-showcase/contact-hardening/dedicated/queries.csv)

## Matched performance

The ordinary Visual Studio solution target ran the existing [Stage 3A poses](../../../logs/pre_editor/unified-showcase/stage3a/final/day/poses.txt) from continuous rotation and translation. Both filters used identical positions, orientations and fixed exposure, 1920 × 1080, 4× MSAA, Full textures, 16× AF and High shadows. The five 4096² depth layers retained their existing allocation. VSync and manual limiting were off. The GPU was an RTX 3070 Laptop, driver 610.88.

Temporary measurement code in the Release target used delayed GPU timestamps around the frame through UI submission, excluding swap, plus the pass timers. Editor times use successive frame starts. The exact-pose runs exclude warm-up, filter changes and readbacks. Each column below uses the same 250-pose sequence. The extra timing slot named `qualification-cpu-submission` in the raw logs records a GPU interval around the depth reduction on Day and around compact evaluation on Night. GPU rows are means in ms. [Before](../../../logs/pre_editor/unified-showcase/contact-hardening/initial/stats.json) · [After](../../../logs/pre_editor/unified-showcase/contact-hardening/dedicated/stats.json) · [Measurement sequence](../../../logs/pre_editor/unified-showcase/contact-hardening/dedicated/schedule.json)

| Metric | Per Light before | Per Light after | Contact before | Contact after |
| --- | ---: | ---: | ---: | ---: |
| Average FPS | 80.72 | 81.00 | 32.55 | 68.49 |
| Mean Editor frame, ms | 12.39 | 12.35 | 30.73 | 14.60 |
| P95, ms | 16.14 | 16.34 | 50.11 | 18.99 |
| P99, ms | 18.23 | 18.00 | 53.55 | 21.16 |
| Worst, ms | 18.87 | 20.14 | 59.30 | 22.12 |
| Whole GPU frame | 12.02 | 12.06 | 30.70 | 14.55 |
| Directional map generation | 0.75 | 0.76 | 0.69 | 0.72 |
| Depth-bound reduction | 0 | 0 | 0.17 | 0.17 |
| Opaque | 8.09 | 8.13 | 11.55 | 10.41 |
| Masked including coverage | 2.75 | 2.75 | 17.89 | 2.85 |
| Mean GPU MHz | 1,428 | 1,412 | 1,626 | 1,535 |

Over 64 stationary frames at the opening view, Contact Hardening improved from 33.55 to 61.49 FPS. Per Light measured 71.02 then 71.48 FPS. Neither mode regenerated shadow maps every stationary frame. Per Light's moving P95 rose 0.20 ms and its worst interval rose 1.27 ms in this short run.

### Receiver costs

[The directional shader](../../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag) uses the center plus seven search taps, receiver-plane depth correction, blocker separation in metres and a projected penumbra capped at 12 texels. Surface and baked mask receivers evaluate up to 32 paired disk taps at actual sample positions. Ordinary pixel receivers use up to 12 taps at the centroid. The last 10% of a cascade blends into the next. Fully blocked regions can reject using the conservatively reduced 16 × 16 depth tiles.

The table estimates marginal GPU time by removing one operation at a time in temporary diagnostic shader branches. Each comparison used the same 50 moving poses twice in opposite mode orders. Values are differences in combined opaque and masked times. The estimates overlap and include branch and clock variation. These differences cannot be added or interpreted as direct timers inside a fragment. The restored measurements used the full-disk shader before its separation into a dedicated variant. [Original probes](../../../logs/pre_editor/unified-showcase/contact-hardening/ablation/stats.json) · [Restored probes](../../../logs/pre_editor/unified-showcase/contact-hardening/pairedDiff/stats.json)

| Receiver work, ms | Original | Restored |
| --- | ---: | ---: |
| Authored directional PCF | 0.59 | 0.54 |
| Contact directional filtering, entire receiver | 3.35 | 2.60 |
| Blocker search and penumbra estimation | 0.70 | 1.02 |
| Remaining contact tests, contour and disk filtering | 1.29 | 0.82 |
| Sample-frequency receiver contribution | 2.24 | 1.90 |
| Pixel-frequency receiver contribution | 1.02 | 0.60 |
| Additional blended cascade lookup | 0.24 | 0.15 |
| Extra cost with early depth bounds disabled | 4.52 | 2.88 |

The pre-fix masked pass still cost 17.23 ms with directional filtering bypassed in the diagnostic shader. This isolated the large cost of redundant full material and lighting work. The depth-bound program may link or load from cache on first use, and the 1.25 MiB bound buffer is created on entering this filter and released when no longer needed. Dirty layers trigger reduction. Repeated filtering at a stationary pose continued to be expensive before the fix even with no map regeneration. There was no ongoing material recompilation or replacement of the baked lighting.

## Why this implementation

Restoring only masked replay reached 60.00 FPS. Letting both mapped opaque and masked receivers use a single full-disk profile reached 67.84 FPS and 67.60 FPS with reversed run order. But that shared profile brought Per Light down to 78.65 and 77.25 FPS. Keeping the lightweight program separate recovered its performance. [Partial and shared implementations](../../../logs/pre_editor/unified-showcase/contact-hardening/replay/stats.json) · [Reversed order](../../../logs/pre_editor/unified-showcase/contact-hardening/order/stats.json)

- [SceneRenderResources.cpp](../../../GEngine/src/Renderer/SceneRenderResources.cpp) prepares the complete program, the existing lightweight profile and a separate finite-sun profile for sparse surfaces. The last uses `PROFILE_SHADOW_RECEIVER` without `PROFILE_NO_FINITE_SUN`. Ordinary UV cutouts already have a full lighting program for replay.
- [ShaderBackend.h](../../../GEngine/src/Assets/ShaderBackend.h) keeps the extra linked program with the owning generation. [SceneShaderReload.inl](../../../GEngine/src/Renderer/SceneShaderReload.inl) checks the profile interface on preparation and reload. The additional program has a first-load cost on a cold cache.
- [FrameSubmission.cpp](../../../GEngine/src/Renderer/FrameSubmission.cpp) checks the sparse layout and a single unrestricted directional light before selecting the finite receiver. Direct draws, indirect batches and ownership eligibility use the same selection. An absent finite profile leaves the complete program available. The MSAA, coverage, depth, material, light ownership and memory checks remain in place. No selector uses a project name or camera.

Ten of the twelve Contact probes admitted replay. A view with eight eligible baked groups used it. Views with five and six groups kept direct shading as intended. The same split applied to Per Light. All five shadow layers, alpha masking, sample positions, blocker search, penumbra growth, cascade transitions and filtering are unchanged.

The probes confirmed a benefit from existing depth bounds. The shader also uses hardware gathers. More levels would add reduction work for a small search radius. Fewer taps, an early exit on an isolated depth sample or sharing a shadow across all MSAA samples can miss thin blockers or move penumbra edges. The measured win came from discarding hidden material work before filtering. This change retains the existing sampling algorithm.

## All four settings in the ordinary Editor

The extended test exercised Per Light, PCF, Contact Hardening and Hard through the Editor's pending quality change and undo handling. It checked the document, submitted filter and resolved light owners. It used the same [Visual Studio target](../../../logs/pre_editor/unified-showcase/contact-hardening/filters/timed.log) with temporary camera playback, timestamps and readbacks. The project and all rendering policies came from the existing Showcase. [Test driver](../../../logs/pre_editor/unified-showcase/contact-hardening/filters/run.py) · [Measured results](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/stats.json) · [Runtime log](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/GEngine.log)

Both Bistro runs followed the stored Stage 3A camera paths twice per filter, reversing filter order for the second run. They used the same poses and fixed exposure within each scene, with 64 frames per stationary view per run. The demanding fixed pose was the center of the most expensive seven-frame masked interval in each prior Stage 3A route, index 53 for Day and 60 for Night, counting from zero. Each stationary result therefore covers 128 frames. The motion rows cover 500 frames per filter for Day and 250 for Night. Changes, warm-up, image capture and blocking queries stayed outside those rows.

### Bistro Day

| Filter | Opening FPS | Demanding FPS | Motion FPS | P95 | P99 | Worst | GPU | Map | Bounds | Opaque | Masked |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Per Light | 71.07 | 63.34 | 79.56 | 16.68 | 18.24 | 19.36 | 12.17 | 0.75 | 0 | 8.21 | 2.78 |
| PCF | 71.57 | 63.27 | 79.83 | 16.78 | 18.51 | 22.29 | 12.16 | 0.75 | 0 | 8.20 | 2.78 |
| Contact Hardening | 61.13 | 55.52 | 66.36 | 20.06 | 22.67 | **105.77** | 14.81 | 0.71 | 0.17 | 10.62 | 2.88 |
| Hard | 72.38 | 64.09 | 80.86 | 16.40 | 18.38 | 20.15 | 12.05 | 0.77 | 0 | 8.09 | 2.76 |

Times following motion FPS are navigation times in milliseconds. P95, P99 and worst use Editor intervals. GPU and individual passes use GPU means. **Frame 5851** took 105.77 ms, including 91.49 ms in CPU presentation. The GPU frame took 16.18 ms, with 3.01 ms of masked work and no map refresh. The same pose in the reverse run took 16.89 ms in the Editor. The outlier is included. These measurements locate the delay in presentation but do not establish its underlying driver or scheduling cause. [Pass timings](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/passes-1.csv) · [Frame starts](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/passes-1.csv.clock.csv)

All four Day modes retained the same High Fidelity field and the same 10 of 12 replay decisions. The extra Contact time is now concentrated in the finite-source receiver, mainly opaque shading. The [opening readbacks](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/route0/images.json) matched exactly for Per Light and PCF. Compared with Per Light, Contact changed 73,941 pixels and Hard changed 30,324. Depth matched. [Active light owners](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/route0/state.csv) · [Replay decisions](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/route0/paths.csv)

### Bistro Night

**The 30 FPS stationary objective remains unmet.** All four averages passed 30 FPS in navigation. All four demanding stationary averages fell below 30. Only Per Light narrowly reached 30 at the opening camera, and its second run was below 30. No performance waiver is implied.

| Workload | Filter | FPS | P95 | P99 | Worst | GPU | Compact evaluation | Frames over 33.33 ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Opening | Per Light | 30.05 | 34.30 | 34.44 | 34.65 | 33.27 | 31.15 | 51/128 |
| Opening | PCF | 29.67 | 35.19 | 35.39 | 35.47 | 33.68 | 31.54 | 78/128 |
| Opening | Contact Hardening | 29.36 | 36.11 | 36.27 | 36.57 | 34.05 | 31.86 | 77/128 |
| Opening | Hard | 29.71 | 34.96 | 35.29 | 35.80 | 33.65 | 31.50 | 72/128 |
| Demanding | Per Light | 28.86 | 36.18 | 36.51 | 37.15 | 34.63 | 32.29 | 116/128 |
| Demanding | PCF | 28.91 | 36.01 | 36.31 | 36.59 | 34.57 | 32.24 | 111/128 |
| Demanding | Contact Hardening | 27.87 | 38.60 | 39.38 | 39.93 | 35.87 | 33.47 | 112/128 |
| Demanding | Hard | 27.88 | 38.73 | 39.34 | 39.39 | 35.87 | 33.47 | 111/128 |
| Navigation | Per Light | 33.24 | 34.18 | 35.32 | 35.85 | 30.05 | 28.02 | 26/250 |
| Navigation | PCF | 33.09 | 34.24 | 35.05 | 36.66 | 30.20 | 28.14 | 32/250 |
| Navigation | Contact Hardening | 32.45 | 36.57 | 37.61 | 38.44 | 30.78 | 28.69 | 54/250 |
| Navigation | Hard | 32.98 | 34.29 | 35.36 | 36.28 | 30.29 | 28.24 | 40/250 |

Night's authored setting is **Contact Hardening**. All four selections reached the renderer. The scene has zero ordinary forward light records and no dynamic shadow owner. The filter controls runtime shadow maps. It cannot change visibility already supplied by compatible lighting data. Consequently map generation, depth-bound reduction, runtime map PCF, blocker search, penumbra filtering and cascade blending each have zero work in this view configuration. Authored finite-light visibility, materials and reflections continue to be evaluated.

- **High Fidelity.** All 36 instrumented probes kept the same field, 2,073,651,532 verified GPU bytes in three stores, and the same 1,591 mapped draws at scene binding. The settings revision rechecked compatibility once per change, visible in the [binding log](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/route1/scene.log). It did not regenerate lighting. [Submitted state](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/route1/state.csv)
- **Visibility and materials.** All modes retained the full compact path, its material program and masked raster program. Night records coverage for both opaque and masked geometry before evaluating winners. Day's separate sparse masked replay is inapplicable to this layout. The Night query measuring up to about 19.9 million [masked invocations](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/route1/queries.csv) measures visibility rasterization. It does not count full receiver shading per invocation.
- **Cache and reflections.** The winner and material textures, VDC3 buffer, 96-column stripe, 32 probes, planar command buffer and target retained their identities. The 181,671,072-byte compact allocation included 76,185,632 bytes for VDC3. There was one admission and one retirement on leaving Night. The four-view planar implementation projected two or three active views where visible. The same nine poses produced the same positive weights, reflector IDs and indirect instance counts under all four filters. The run did not require a fourth visible plane or the 64-column pressure fallback. [GPU command readbacks](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/route1/compact.csv)
- **Memory and images.** Managed usage across the recorded Night frames ranged from 6,561,225,422 to 6,561,225,722 bytes. There was no filter-driven increase in persistent allocation. Opening, translated and return captures matched in RGB, depth and view-projection across modes. [Images and return checks](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/route1/images.json) · [Frame records](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/route1/received.csv)

The table reports milliseconds after FPS. The compact evaluation timer surrounds material reconstruction, lighting and reflections together, nested inside the pass labelled masked. It must not be added to that pass or treated as a lighting-only measurement. In the demanding Contact view this work took 33.47 of 35.87 GPU ms. Changing to Hard left it at 33.47 ms. The first navigation runs clustered at 33.72–33.98 FPS. Contact averaged 33.98 FPS at 1,498 MHz and 31.06 FPS at 1,305 MHz in reverse order. The measurements show substantial clock variation, with no evidence of a filter-triggered fallback or redundant full shading. They do not isolate individual cache kernels.

### Other Showcase scenes

Each short check used 24 stationary frames, 42 matched moving poses, two path probes and one native image per mode. Navigation times are in ms after FPS. The last five columns show mean GPU costs. Map measures directional generation. Other shadow maps had no separate generation pass in these windows. Small values round to 0.00.

| Scene | Filter | FPS | P95 | P99 | Worst | GPU | Map | Bounds | Opaque | Masked |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Sponza | Per Light | 89.20 | 13.59 | 14.40 | 14.64 | 11.18 | 1.22 | 0.21 | 8.55 | 0.00 |
| Sponza | PCF | 102.17 | 11.78 | 12.75 | 13.28 | 9.79 | 1.19 | 0.00 | 7.51 | 0.00 |
| Sponza | Contact Hardening | 89.85 | 13.38 | 13.87 | 13.89 | 11.11 | 1.13 | 0.27 | 8.53 | 0.00 |
| Sponza | Hard | 103.51 | 11.26 | 12.02 | 12.06 | 9.62 | 1.20 | 0.00 | 7.34 | 0.00 |
| Sun Temple | Per Light | 72.79 | 15.33 | 15.89 | 15.93 | 13.68 | 0.21 | 0.07 | 12.38 | 0.57 |
| Sun Temple | PCF | 69.77 | 16.16 | 17.80 | 18.69 | 14.31 | 0.28 | 0.00 | 13.00 | 0.54 |
| Sun Temple | Contact Hardening | 65.31 | 17.27 | 19.05 | 19.82 | 15.25 | 0.25 | 0.09 | 13.85 | 0.59 |
| Sun Temple | Hard | 76.33 | 14.94 | 15.38 | 15.40 | 13.07 | 0.26 | 0.00 | 11.85 | 0.51 |
| Warehouse | Per Light | 212.60 | 6.29 | 7.18 | 7.38 | 2.77 | 0.14 | 0.00 | 2.28 | 0.00 |
| Warehouse | PCF | 221.54 | 5.58 | 6.15 | 6.50 | 2.77 | 0.15 | 0.00 | 2.17 | 0.00 |
| Warehouse | Contact Hardening | 184.16 | 7.70 | 8.37 | 8.55 | 4.60 | 0.16 | 0.00 | 4.09 | 0.00 |
| Warehouse | Hard | 239.09 | 6.64 | 6.71 | 6.71 | 2.62 | 0.15 | 0.00 | 2.12 | 0.00 |

- [Sponza](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/route2/state.csv) already selects a finite sun under Per Light. Explicit Contact resolved to the same source and changed only three opening pixels. High Fidelity remained bound. The opening view had no masked groups.
- [Sun Temple](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/route3/state.csv) retained High Fidelity with nine forward lights. The authored directional contact filter and local override differ. The multi-light scene retained full compatible receivers and had no eligible baked mask groups in the probes.
- [Warehouse](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/route4/state.csv) retained its authored directional lightmap with 15 forward lights. It used neither High Fidelity nor spatial sun depth bounds in these tests. Contact raised opaque cost from 2.28 to 4.09 ms with only 0.16 ms of map generation. No Stage 3A ownership path was lost.

The smoke checks showed matching depth and distinct shadow responses where different light filters applied. The limited sample counts support a compatibility check, with no claim of long-run tail qualification. [Sponza images](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/route2/images.json) · [Sun Temple images](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/route3/images.json) · [Warehouse images](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/route4/images.json)

## Visual stability, live operation and safety

For each of [Per Light](../../../logs/pre_editor/unified-showcase/contact-hardening/dedicated/compare0.json) and [Contact Hardening](../../../logs/pre_editor/unified-showcase/contact-hardening/dedicated/compare1.json), all 12 matched pre-fix and post-fix Day view-projection matrices, native RGB images and picking depths matched exactly. Those poses include foliage, contact edges and camera return. Comparing the opening pose with its return within a run yielded a small existing residual. Of 2,073,600 pixels, 645 changed under Contact and seven differed by more than eight code values. Per Light changed 12 pixels, two over eight. These counts and the peak differences were identical before and after the fix. [Return evidence](../../../logs/pre_editor/unified-showcase/contact-hardening/return.json)

In the ordinary build without measurement edits, the Editor navigated Day → Night → Sponza → Sun Temple → Warehouse → Day. Real rotation and free movement on Day averaged 85.04 FPS with Per Light and 60.01 FPS with Contact. Contact P95/P99/worst were 21.37/24.02/25.28 ms. This input-driven route ran at different clocks and is separate from the exact-pose tests. The [live settings](../../../logs/pre_editor/unified-showcase/contact-hardening/live/selected.png) changed to Contact, [Hard](../../../logs/pre_editor/unified-showcase/contact-hardening/live/hard.png), [PCF](../../../logs/pre_editor/unified-showcase/contact-hardening/live/pcf.png) and [back to Per Light](../../../logs/pre_editor/unified-showcase/contact-hardening/live/undo.png). The log confirmed finite-sun replay. [Live results](../../../logs/pre_editor/unified-showcase/contact-hardening/live/summary.json) · [Live log](../../../logs/pre_editor/unified-showcase/contact-hardening/live/GEngine.log)

Authored moving averages for Night, Sponza, Sun Temple and Warehouse measured 34.56, 109.95, 74.88 and 242.24 FPS versus the [earlier ordinary Editor run](../../../logs/pre_editor/unified-showcase/normal-editor/switch1/summary.json) at 34.21, 105.04, 71.57 and 239.14. Warehouse P95 rose from 6.56 to 6.79 ms. The five [sampled viewport regions](../../../logs/pre_editor/unified-showcase/contact-hardening/live/views.json) differed from Stage 3A by at most 0.25 RGB code values on average after display scaling.

During the extended run [board sampling](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/resources.json) recorded a peak of 6,824 MiB used and a minimum of 1,194 MiB free. The 1,024 MiB reserve, admission margins and 20 GiB disk floor held. The lowest sample on C was 28.01 GiB during the extended run. [GPU accounting](../../../logs/pre_editor/unified-showcase/contact-hardening/matched/gpu-memory.csv) ended at zero live bytes and zero refusals. No shader source rebuild, fallback or cache write occurred during that warm run. A cold cache can require linking during admission or first use.

## Delivery and remaining work

Visual Studio 2022 MSBuild built `GEngine.sln /t:GEngineEditor /p:Configuration=Release /p:Platform=x64`. The [ordinary Release x64 executable](../../../bin/Development/Release/GEngineEditor/GEngineEditor.exe) has SHA-256 `771a9fd46709fd2d63a6d3ebb0fb0c551c34a8a3d1a975075aabcdf14b3be3f5`. All measurement changes were removed. The final executable code section matches the ordinary live-test build. The original [entry executable and sources](../../../logs/pre_editor/unified-showcase/contact-hardening/entry.json) are preserved. Checks matched the original Stage 3A executable, all 79 scene files, the project and profile, 20 lighting and visibility files, and 328 runtime files including 74 shaders. No assets were rebaked or edited. [Build log](../../../logs/pre_editor/unified-showcase/contact-hardening/production.log) · [Identities](../../../logs/pre_editor/unified-showcase/contact-hardening/review.json)

The [inspection session](../../../logs/pre_editor/unified-showcase/contact-hardening/owner/editor-contact.png) uses the ordinary Editor with GEngine Showcase, Bistro Day and Contact Hardening selected in World Settings. Its [runtime log](../../../logs/pre_editor/unified-showcase/contact-hardening/owner/contact.log) confirms finite-sun masked replay, 1920 × 1080, 4× MSAA, 16× AF, VSync off and the saved 60 FPS limit. The filter is an unsaved session change. The authored Day file remains Per Light.

- **Stage 3B** still needs to meet the 30 FPS stationary and navigation objectives separately. Profile Night classification, refill, cached shading and precise finite-light work within compact evaluation against the 8.5 ms lighting design target. Verify sustained clocks and frame-time tails.
- **Stage 3C** should investigate the presentation stall, remaining finite-source and multi-light receiver costs, and visibility reuse outside the sparse eight-group threshold. Day's Contact P95 remains above the aspirational 16.67 ms. Preserve the contact, coverage, cascade and cross-view checks for any further changes.

Stage 3A awaits Owner manual acceptance. No later stage, publication, performance waiver or Phase 43 approval occurred.
