# Night Cinematic resident lighting and adaptive reconstruction

**Stage 3C-LookDev-2C-U-R · Private feasibility decision · OPEN AND UNPUBLISHED**

**Stop here. The tested configuration is unsuitable for the ordinary Editor.** The complete coarse field fit, Day Cinematic returned intact and the two largest stages became much cheaper. Every one of the 448 measured completion intervals still exceeded 33.333 ms. The field also leaked blue light through a wall, missed important reflected detail and produced negative linear totals. Those failures independently block promotion. No ordinary Night Editor entry point was installed.

[Inspect the actual frames offline](stage3c/night-resident/index.html) · [Motion and reference measurements](../../../logs/pre_editor/cinematic-2cur/score2/assessment.json) · [Residency ledger](../../../logs/pre_editor/cinematic-2cur/ledger1/ledger.json) · [Private implementation](../../../tools/cinematic_bridge/resident/)

| Native 1920 × 1080, uncapped | Moon Court | Silk Arcade |
|---|---:|---:|
| U → U-R sweep time, ms | 124.03 → **40.30** | 106.33 → **37.87** |
| U → U-R work FPS | 8.06 → **24.82** | 9.41 → **26.40** |
| U-R rate from consecutive completions, FPS | 24.78 | 26.37 |
| Mean work reduction | 67.51% | 64.38% |
| Mean additional saving needed for 30 FPS, ms | 6.96 | 4.54 |
| Sweep completion p99, ms | 41.22 | 38.65 |
| Reflected front / required reverse address misses, entire trace | 0 / 0 | 0 / 0 |
| Lowest observed CUDA free, MiB | 1,292.47 | 1,285.03 |
| Margin over the 1,260 MiB study guard, MiB | **32.47** | **25.03** |
| Jobs with a component below −0.001 before display | **7** | **2,004** |

The [objectives](OBJECTIVES.md) require stable native 30 FPS and preserved reflection quality in the Editor. The 27–29 ms private target is engineering headroom. Reaching even 29 ms would require another 11.30 / 8.87 ms on the average sweep before Editor overhead. The [2C-T result](STAGE_3C_SPONZA_CINEMATIC_QUALITY_FIRST_NIGHT_DECISION.md) of 36.88 / 42.86 FPS reused previous-view shading and remains ineligible. The baseline here is [2C-U](STAGE_3C_SPONZA_CINEMATIC_HYBRID_INTEGRATION_REMEDIATION.md), using its saved measurements and controls. No architecture selection, reference generation or prior candidate qualification was repeated.

The evidence below separates [frame cost](#where-the-time-went), [field coverage](#complete-coarse-illumination-and-the-cost-of-precision), [live memory](#admission-and-recovery), [the adaptive workload](#how-much-shading-was-avoided), [quality](#quality-decision) and [Owner options](#owner-options).

## Reviewing the evidence

Open the local inspector with the workspace and logs in their existing relative locations. Choose **Silk Arcade** and compare the wall and ceiling crops against the approved image and U. On the sweep, watch the capital as the camera turns. Use the comparison menu for U at the same pose, then swap a matched pose. In **Moon Court**, watch the velvet at the top and the warm paving reflection during the walk. Cuts have their own trace. The timeline plots recorded intervals. Browser playback uses saved images and does not measure rendering speed.

The [Moon Court](../../../logs/pre_editor/cinematic-2cur/court2/device.json) and [Silk Arcade](../../../logs/pre_editor/cinematic-2cur/silk1/device.json) sessions ran sequentially on the RTX 3070 Laptop GPU, 8 GiB, NVIDIA 610.88, OpenGL 4.6 and optional OptiX 7.7. Both used U's pinned x64 Release resource host and provider, the same new compiled shader inputs, allocations, solver generation and policy. The [entry record](../../../logs/pre_editor/cinematic-2cur/entry.json) identifies the baseline. The [ledger check](../../../tools/cinematic_bridge/resident/account.py) compares every emitted GL compute source, CUDA source and shared header, frame layout, revisions and byte totals. The field generation begins `2d4f6b3ce5a43f46`. Offline analysis additions during the study did not change the rendered workload.

Each private session used the same 224 matrices, pose order and cut flags as U. A hidden native SDL drawable ran with VSync off, event processing, actual GL blit, swap, finish, demand, resource checks and signatures. This excludes Editor UI, other Editor passes, visible desktop presentation and user input. A separate untimed replay saved 100 native images per camera, HDR control windows and verified identical work counts, requests and signatures. It supplies the pixels for the measured workload. The five registered poses per region use the existing two-seed OCIO comparisons. The full approved stills, U and T evidence, matched Cycles references and six-update Bistro data remain unchanged.

## Where the time went

These are disjoint mean wall times for the 64-frame sweep, in ms. The expensive stages include their own synchronization. [Court frames](../../../logs/pre_editor/cinematic-2cur/court2/frames.json) · [Arcade frames](../../../logs/pre_editor/cinematic-2cur/silk1/frames.json) · [U baseline](../../../logs/pre_editor/cinematic-2cu/score2/assessment.json)

| Work | Court U | Court U-R | Arcade U | Arcade U-R |
|---|---:|---:|---:|---:|
| Visibility and preparation | 4.901 | 4.687 | 4.838 | 4.696 |
| First shading and return | 78.068 | **21.527** | 70.691 | **19.513** |
| Additional samples and coats | 37.916 | **10.865** | 27.804 | **10.468** |
| Measurement | 0.192 | 0.095 | 0.169 | 0.094 |
| Display | 1.671 | 1.685 | 1.618 | 1.666 |
| Presentation and remaining work | 1.278 | 1.437 | 1.206 | 1.434 |
| Total from unrounded frames | 124.025 | **40.296** | 106.326 | **37.872** |

First shading saved **56.54 / 51.18 ms** (72.43% / 72.40%). Additional work saved **27.05 / 17.34 ms** (71.34% / 62.35%). Together they still cost 32.39 / 29.98 ms. These are joint savings from different work scheduling, complete direct addressing, tighter finite queries, reduced repeat material evaluation and reconstruction. U had no matching detailed split. Assigning independent speedups to those changes would require separate experiments that were unnecessary for this decision.

[GL timestamps and host boundaries](../../../tools/cinematic_bridge/resident/measure.py) surround the actual dispatches. The next table partitions the new sweeps in ms per frame. The ray windows include dependency time across APIs.

| Instrumented work | Court | Arcade |
|---|---:|---:|
| Visibility | 1.477 | 1.516 |
| Primary material, footprint gradients and signed field | 0.891 | 0.900 |
| Primary High shadow response | 0.439 | 0.207 |
| Ordered layer processing | 0.322 | 0.234 |
| Primary finite correction | 0.639 | 0.549 |
| Selective GGX footprint integration | 1.241 | 1.299 |
| Work selection and stable list scans | 0.577 | 0.579 |
| Main sample generation | 0.951 | 0.833 |
| Extra lane and coat material, light and sample generation | 2.505 | 1.714 |
| First query window, including primary local lights | 7.526 | 6.159 |
| Reflected-hit material, signed field and solar response | 4.131 | 4.854 |
| Reflected-hit finite correction and query setup | 1.597 | 1.413 |
| Secondary local-light query window | 8.058 | 7.710 |
| Return composition | 0.879 | 0.844 |
| Reconnection and reconstruction | 2.186 | 2.234 |
| Film, display and signature | 1.610 | 1.594 |
| GL intervals combined | **35.029** | **32.640** |
| Outside those intervals, including submission gaps, readbacks and presentation | 5.267 | 5.232 |

Nested CUDA events measured 5.279 / 3.901 ms on the first queue and 5.812 / 5.441 ms on the second. Across 16 mean dispatches, CPU map calls took 0.457 / 0.450 ms, enqueue through unmap 0.987 / 0.991 ms and the last wait 0.045 / 0.048 ms. Their total was 1.489 ms on each trace. These intervals overlap the work above. The outside time includes the final GL finish and synchronization and cannot all be attributed to interop. In Court the GL intervals alone already exceed 33.333 ms.

### Frame delivery

Mean, p95, p99 and worst consecutive completion intervals in ms include gaps between submissions. Each session begins with an independently submitted first full frame, followed by the timed run. The first timed hold frame is counted in the complete trace and excluded from the 31-frame steady row.

| Sequence | Frames | Court mean / p95 / p99 / worst | Arcade mean / p95 / p99 / worst |
|---|---:|---:|---:|
| Held after first frame | 31 | 40.52 / 44.02 / 48.10 / 48.72 | 37.90 / 42.06 / 44.52 / 44.55 |
| Sweep out and back | 64 | 40.35 / 40.98 / 41.22 / 41.35 | 37.93 / 38.37 / 38.65 / 38.82 |
| Free movement and return | 96 | 41.00 / 42.39 / 42.66 / 43.46 | 36.59 / 38.93 / 39.06 / 39.08 |
| Cuts | 8 | 40.87 / 42.60 / 42.79 / 42.84 | 37.47 / 38.71 / 38.74 / 38.74 |
| Entire trace including 16 settling and 8 final frames | 224 | 40.68 / 42.19 / 45.91 / 50.41 | 37.31 / 38.86 / 43.35 / 46.18 |

Held work rates were 24.72 / 26.43 FPS. The missed budget persists throughout navigation and at rest. The first timed interval was the worst in each trace. The eight cuts are a small sample. Activation took 75.03 / 71.99 seconds including private controls and, in Court, the initial Day load and retirement. Full texture setup took 32.29 / 33.07 seconds and program preparation 28.63 / 29.22 seconds. The separately submitted first frames took 49.83 / 46.06 ms. Those startup costs are excluded from steady rates.

## Complete coarse illumination and the cost of precision

### A field independent of the camera

[Domain builder](../../../tools/cinematic_bridge/resident/domain.cpp) · [Layout](../../../logs/pre_editor/cinematic-2cur/layout2/layout.json) · [Signed lookup](../../../tools/cinematic_bridge/resident/address.glsl) · [Coarse solve](../../../logs/pre_editor/cinematic-2cur/coarse1/coarse.json)

The single **coarse research field** addresses the entire signed domain. No camera marks, frustum selection or image-space fallback determine illumination. Reusing the verified Day correspondence on 412 placements mapped 159,075 signed sides onto 28,012 connected panels. Remaining surfaces use welded half-edge connectivity within placement and side, with crease, plane and seam limits, plus strips for extended triangles. Of 6,913,574 oriented side entries, 6,663,571 use connected support, 90,898 use strips and the rest use panels. The 15 cm nominal pitch and 3 cm near-light support on 133 placements produced 2,092,802 representatives, including 381,140 close sites. This leaves just 4,350 unused values in the 21-bit site index. Enlarging the domain requires checking both site and page limits.

The representative round trip had zero address errors. The audit included 565,096 through checks and 412,854 reversed representatives. The builder classified 30 degenerate sites and the GPU observed 21 low-length geometric normals. Spare chart cells are outside actual support. The lookup can retreat toward the same face interior on a cell boundary, and counts an unresolved address as an error. Neither final trace used that retreat or recorded a missing address. A complete directory does not establish accurate illumination at each representative.

The [solver](../../../tools/cinematic_bridge/resident/research.py) and [gather](../../../tools/cinematic_bridge/resident/gather.comp) retain Bistro's ordered recurrence. **Q₀ = P, then Qₙ₊₁ = P + gather(Qₙ) six times.** Each step read the preceding complete buffer and wrote a different one. A barrier, full readback, count, level stamps, finite-value checks and SHA-256 chain precede each swap. All seven outputs covered all sites. The direct buffer digest stayed constant. The final solution had 978 zero-valued sites. Those were computed values, distinct from missing addresses.

* The direct pass used 16 spherical strata per pane across 280 panes and 29 owners, 512 sky directions and 32 solar directions. The six gathers used 128 directions for each of the first five and 512 for the last. The fixed source supplied diffuse bounces. Emission and escapes contribute zero in gather. The root directional term remains separate. Signed moments and four horizon residuals preserve response to shading normals.
* The finite pass took 15.68 seconds. Q₀ took 2.23 seconds and the six updates together took 7.61 seconds. This constrained quadrature and simplified diffuse transport are research approximations. U's 768-sample independent six-encounter walk and its held 2,048-sample point controls are alternative estimators. Neither was used as a previous buffer in this recurrence. The production Bistro six-update implementation, inputs and acceptance remain untouched.
* The solver's separate bounded GPU storage was 362.05 MiB, including addressing, sites, structured outputs and recurrence scratch. Minimum free readings were 1,698.75 MiB CUDA, 2,431 MiB GL and 2,420 MiB board. The solver retired before live reconstruction. No production Night bake was generated.

### What the resident pages contain

[Package](../../../logs/pre_editor/cinematic-2cur/packed1/root.json) · [Encoder](../../../tools/cinematic_bridge/resident/pack.py) · [Decoder](../../../tools/cinematic_bridge/resident/resident.glsl) · [Revision and range checks](../../../tools/cinematic_bridge/resident/cache.py)

| Always present while shading | MiB |
|---|---:|
| Side addresses, panel charts, cells and strips | 31.444 |
| Signed base, residuals, solar visibility, finite angles, close samples and slots | 72.033 |
| Pinned FP16 directional and contact data, 640 × 256 × 48 bytes | 7.500 |
| **Resident field** | **110.978** |

The base packs three signed RGB moment vectors with 9-bit components and a shared exponent per vector, four square-root encoded RGB residuals with 5-bit components, and the 32-ray solar hit count. Sparse owner masks retain 4,134,602 nonzero finite terms with the original logarithmic angle codes. A further 1,289,428 near directions use octahedral 16-bit coordinates and float weights. Through-sheet response reads the opposite signed address independently. An absent refinement slot always reads the base at the same site with its finite and through contributions intact.

The directory applies [R4A's](STAGE_3C_EMERALD_NIGHT_SCALE_ARCHITECTURE_REVIEW.md) bounded page addressing and integrity principles to the new field. The 8,176 logical pages have generation, ordinal, first site, true extent and payload identity. Pages with high directional or horizon quantization error receive priority, weighted toward close lights. The 640 chosen pages are fixed before rendering. They improve precision at the existing positions and add no spatial samples. Across the domain, relative component L1 against the uncompressed field fell from 0.253% to 0.055% for moments and from 2.931% to 0.588% for residuals. These are encoding errors only.

### Measured page pressure

Four 8,192-bit request sets captured primary, primary through, reflected and reflected through demand on the actual frame path. The rows count distinct logical pages. A page may serve both view and reflected work. Counts do not weight how often a page was sampled.

| Per trace | Court | Arcade |
|---|---:|---:|
| Mean primary demand including transmission | 2,121 | 1,682 |
| Mean reflected demand including transmission | 5,820 | 5,279 |
| Mean needed exclusively by reflections | **3,707** | **3,601** |
| Combined mean / peak / union | 5,828 / 5,887 / 6,627 | 5,283 / 5,352 / 6,410 |
| Mean newly demanded pages per change of frame | 162 | 196 |
| Mean requested pages found in the fixed high bank | 316 | 261 |
| Mean found with preceding-frame prefetch, transfer study only | 533 | 541 |

The [Court](../../../logs/pre_editor/cinematic-2cur/court2/stream.json) and [Arcade](../../../logs/pre_editor/cinematic-2cur/silk1/stream.json) transfer records exercise the [bounded prefetch policy](../../../tools/cinematic_bridge/resident/demand.py) **after** rendering. It replayed requests in order, predicted only from previous demand, prioritized high error and evicted unneeded or least-recent pages. Actual GL transfers used the same unbound bank, at most 32 pages or 384 KiB of host staging per update. The test rejected stale, misaddressed, short and corrupted input, checked final payloads, then restored and verified the original bank byte for byte. The timed images always used the pinned contents. Dynamic replacement has no visual or live frame-time qualification.

| Transfer-only measurement | Court | Arcade |
|---|---:|---:|
| Frames with replacement | 185 | 186 |
| Pages uploaded and same number evicted | 5,875 | 5,926 |
| Arrivals needed immediately / evictions still needed | 2,506 / 1,837 | 2,022 / 1,368 |
| Mean rank / prepare and verify / upload and finish, ms per changed frame | 0.354 / 0.419 / 0.232 | 0.321 / 0.408 / 0.228 |
| p95 upload and finish, ms | 0.257 | 0.250 |

The transfers were small, but a 640-page bank cannot cover even the primary working set. Giving every peak request the existing 12 KiB representation would need 68.99 / 62.72 MiB of precision pages, **61.49 / 55.22 MiB extra**. This exceeds the measured guard margins before adding any denser geometry. This calculation is a sensitivity check. The observed precision error is already much smaller than the spatial error, so filling every page would also target the wrong defect.

## Admission and recovery

The historical 861.28 MiB model remains an unallocated sensitivity estimate. Starting with U's [actual refusal and recovery](../../../logs/pre_editor/cinematic-2cu/return4/device.json), the 208.090 MiB conditional allowance falls by 47.038 MiB for the revised non-field allocations. That leaves 161.052 MiB, or 50.074 MiB after the 110.978 MiB field. The live check is stricter. After leases the new admission sampled CUDA, GL and board independently, reserved the inherited 712 MiB GL allowance, forecast another 692.78 MiB of dimensioned work and required an additional 32 MiB at admission. The study guard of 1,260 MiB remains above the 1,088 MiB and absolute 1,024 MiB floors. Neither the historical projection nor a fixed cross-API offset can clear the live check.

| Dimensioned GPU ownership during presentation | MiB |
|---|---:|
| Shared Full images, 77 maps and 101 views | 4,458.67 |
| Shared geometry, 60-byte layout, 5,374,372 placed triangles | 225.86 |
| 438 compact GAS plus IAS for 482 placements | 142.41 |
| Ordered alpha, UVs and ranges | 16.19 |
| One bounded exchange | 24.00 |
| Native 4× ID and depth | 63.28 |
| Five 4,096² High depth layers | 320.00 |
| Replay/signature storage and presentation surface | 7.00 + 7.91 |
| Topology, base and pinned pages | 110.98 |
| Requests, ordered layer data and world metadata | 0.004 + 15.91 + 0.10 |
| Guides, jobs, anchors, RGB, history, split lanes, transform and bounds | 166.67 |
| **Total from byte counts** | **5,558.99** |

Raw geometric build scratch peaked at 4.37 MiB and the largest uncompacted output was 14.45 MiB. The measured serial construction sizes imply a 145.18 MiB bound including accumulated compacted storage. These temporary spans retire before frame allocations. The GL owner lends geometry for acceleration construction, retains the Full mip chains and supplies the actual samplers. The exchange is 786,432 records including its header. Peak payloads were 293,230 / 268,974 records. The job arena is reused during stable list scans, and stationary intersection history occupies 15.82 MiB.

The initial topology and compact base uploads use 1 MiB chunks. Initial topology / base / 7.5 MiB precision-bank setup took 51.99 / 56.87 / 7.10 ms in Court and 26.67 / 57.94 / 7.11 ms in Arcade. The bank readback verified the upload hash. No second graphics asset set, second queue or full high bank is resident.

| Observed free memory and retirement, MiB | Court | Arcade |
|---|---:|---:|
| Board on entry / low / after | 7,949 / 2,012 / 7,931 | 7,949 / 2,013 / 7,931 |
| Lowest paired GL | 2,012.36 | 2,012.36 |
| Lowest CUDA, during continuous rendering | 1,292.47 | 1,285.03 |
| Largest paired GL minus CUDA | 719.89 | 727.32 |
| Peak sampled board decrease | 5,937 | 5,936 |
| Difference from dimensioned ownership | 378.01 | 377.01 |
| Engine ledger after teardown | 0 | 0 |

[CUDA samples](../../../logs/pre_editor/cinematic-2cur/court2/cuda.csv) · [Board samples](../../../logs/pre_editor/cinematic-2cur/court2/board.csv) · [Arcade CUDA](../../../logs/pre_editor/cinematic-2cur/silk1/cuda.csv) · [Arcade board](../../../logs/pre_editor/cinematic-2cur/silk1/board.csv)

Court actually transitioned from Day Cinematic. The original GELM, GEHF and GERV charged 638.83 MiB. With no optional modules present, the host prepared a CPU restoration ticket, released the Day fields in 69.74 ms and kept the Full images and mesh. Board free went from 3,215 MiB after retirement to 2,740 with leases, 2,627 with the bank and 2,012 during the run. CUDA read 1,802.74 MiB at leases and 2,026.84 at forecast. After optional teardown the board reported 2,866 MiB, then 3,182 with the original assets returned. Day reload took 868.51 ms. Exposed SSBO, mip and reflection-array digests, charged bytes and borrowed asset identities matched. Day and Night GPU fields never needed to coexist. The refusal branch and U's actual refusal evidence remain intact.

**Private coarse allocation admitted, ordinary Editor residency unproven.** Driver accounting, contexts, allocations outside the engine ledger and other clients can affect the board delta. The 75 ms external sampling cannot bound every transient. The measured CUDA margin of 25.03 MiB in Arcade cannot be promised to the Editor. The operation offers recoverable refusal, with no claim of device-loss recovery or interactive switching speed.

## How much shading was avoided

[Primary material](../../../tools/cinematic_bridge/resident/material.comp) · [Ray generation](../../../tools/cinematic_bridge/resident/issue.comp) · [Reflected hit](../../../tools/cinematic_bridge/resident/hit.comp) · [Reconnection](../../../tools/cinematic_bridge/resident/reconstruct.comp) · [Composition](../../../tools/cinematic_bridge/resident/finish.comp)

The selected path decouples visibility, material and ray work. It retains native 4× MSAA coverage, 16× AF, Full material maps and original roughness, signed geometry, sheen and transmission. Shaded material guides are built fresh at each primary pixel. The compact guide carries two octahedral normals, depth, 10-bit base color, 11-bit roughness, a signed site index and half-precision metallic and transmission data. These are private storage approximations. All 59 material definitions remain authored. The implementation uses U's High receiver with a bounded fit over the actual traces. Secondary solar visibility uses the representative's 32-direction estimate. The study did not qualify an arbitrary moving cascade fit.

1. **Current visibility.** Resolve actual coverage and ordered transmission at native positions. Evaluate visible emission at all four positions with ordered attenuation. Use three additional independent surface lanes at uncoated placement or signed-side edges and near emitters. A sampled covered layer and the current transmittance handle coats. The Blackman–Harris resolve retains U's film weights and AgX display. No global blur, generated frames, roughness edits or scene-specific color corrections enter the images.
2. **Current specular samples.** Use one deterministic stratified anchor per 2 × 2 group, 518,400 per frame. A sharp, split, close-light, emitter or unsupported receiver requests its own current sample. Other receivers try up to nine local anchors plus four outer candidates on rough surfaces. Re-evaluate the receiver BSDF, proposal overlap and solid-angle Jacobian. Include zero-valued VNDF outcomes. Reject incompatible signed placements, normals, roughness, metalness, depth planes, source ownership, grazing hits and large shifts. Strong variance or a lone bright sample adds an independent observation before combining estimates.
3. **Limits on sharing.** The anchor carries actual secondary identity, distance, normal, incoming direction and the current incident sample. Reconnection limits primary separation to 8 cm, secondary angular change to at most 0.017 rad with tighter roughness and grazing limits, and Jacobian change to 9%. Direct emitter hits are excluded. For accepted neighbors the short shifted visibility segment is not retraced and the secondary response is approximated over that cone. This biased spatial approximation cannot guarantee visibility near an intervening edge or exact view-dependent secondary response. No finished primary color crosses receivers.
4. **Stationary reuse.** Only an identical camera matrix in a fixed generation can skip a geometric query. The 32-byte anchor record keeps a raw hit, barycentrics, distance, signed identity, normal, source, moments and age. A held query expires after at most three reuses. Layer uncertainty, high variance, emitter ownership, sharp unsupported hits and splits disable reuse. Material, lighting and current weights are evaluated again. Steady frames saved about 247,201 / 265,233 raw queries per frame. All movement and cuts used zero stationary hits. A reset enters the same adaptive workload, with no compulsory full-frame ray refresh or previous-camera radiance.

| Actual work per sweep frame, means | Court | Arcade |
|---|---:|---:|
| Independent main samples beyond the anchors | 604,448 | 516,149 |
| Anchor plus independent share of native pixels | 54.2% | 49.9% |
| Sampled coats / split pixels with three extra lanes | 469,157 / 57,316 | 524,339 / 33,877 |
| Reflected front lookups U → U-R, millions | 2.296 → 1.310 | 2.251 → 1.272 |
| Reflected surface hits outside the primary frustum, millions | 0.327 | 0.534 |
| Issued ordinary rays / eligible local directions, millions | 1.331 / 1.099 | 1.275 / 0.728 |
| Local directions rejected before traversal, millions | 0.876 | 0.410 |
| Ordinary / finite-light OptiX trace calls, millions | 1.784 / 1.704 | 1.563 / 1.048 |
| Of those, ordered continuation traces, millions | 1.058 | 0.607 |
| **Total actual trace calls, millions** | **3.488** | **2.611** |

The [query counters](../../../tools/cinematic_bridge/resident/intersections.py) occupy reserved header words. A continuation is counted both in its category and in the continuation subtotal. A direction that misses the expanded emitter bounds needs no trip through OptiX. Eligible local rays terminate just beyond the actual source bounds, padded by 2 mm. Even with this culling the finite-light fan consumes nearly half of Court's trace calls. Its physical visibility and signed response remain required.

### Materials and source ownership

[Footprint choices](../../../tools/cinematic_bridge/resident/footprint.glsl) · [Measured accuracy](../../../logs/pre_editor/cinematic-2cur/accuracy1/precision.json) · [Finite ownership](../../../tools/cinematic_bridge/resident/finite.glsl) · [Hit correction](../../../tools/cinematic_bridge/resident/correction.comp)

The compact footprint uses joint normal and roughness samples along the projected triangle derivatives. Ordinary low-contribution receivers stay at hardware AF. A selected dominant finite lobe receives 4 samples, 8 Latin strata or a 16- or 64-point grid as textured extent, importance and sharpness grow. The isolated paired test held other terms fixed on 6,912 grazing paving lanes and the archived Q48 directions. All 49,024 signed AF receiver records agreed with U on the shared material outputs.

| Footprint substitution, aggregate across four lanes | Mean code error vs two-seed raw | Mean code error vs approved |
|---|---:|---:|
| AF | 20.911 | 22.470 |
| 4 | 11.926 | 14.932 |
| 8 | 7.695 | 12.097 |
| 16 | 6.614 | 11.167 |
| U 16 reference | 6.620 | 11.176 |
| U 64 reference | 4.798 | 10.364 |

Runtime refinements averaged 342,534 / 419,350 receivers. The 4, 8, 16 and 64 counts were 52,301 / 138,280 / 104,661 / 47,292 in Court and 126,665 / 147,202 / 116,942 / 28,541 in Arcade. That totals 6.02 / 5.38 million GGX taps for the measured 1.24 / 1.30 ms. A uniform 16 over those same selected receivers would require 5.48 / 6.71 million taps. Court spends extra work on the most demanding footprints. This is a measured quality and workload tradeoff, with no independent per-rule timing claim. A fitted normal distribution was unnecessary to test this bounded representation.

The field owns static diffuse transport and the diffuse part of relevant finite illumination. The current receiver adds the signed difference to its full finite response. Close lights use visible-normal directions, 32 distributed over four primary lanes or 32 on one secondary. That direct estimator owns emitted radiance. A reflected surface contributes its own response without adding the same Le again. The finite correction consumes the filtered hit and its site from the dead return slot, avoiding another material fetch and topology lookup. The witness compared 2,789 / 4,562 local cases with U, reproducing 8,514 / 13,565 hits with zero count or value differences. This tests the bound optimization against U, leaving U's sampling error against its 1,024-direction control.

The inherited 374,432-ray comparison retained zero source-owner or miss disagreements, eight face and eight side differences, and ten transmission differences above 0.001, maximum 0.326696. The film check had zero discrepancies outside rounding on 35,657 / 21,445 pixels. Isolated emission had zero mask or half-output changes over 4,608 / 7,648 checked pixels. Finite-source visibility can match while total lighting still fails.

## Quality decision

### Same pose is repeatable, motion detail is mixed

The timed and replayed traces matched all **1,835,008 signature words per camera**. Each had 59 home comparisons, 31 opposite-direction sweep pairs, 31 free-return pairs and eight cut comparisons with zero changed words. The saved matched image hashes also agreed. [Court replay](../../../logs/pre_editor/cinematic-2cur/court2/matching.json) · [Arcade replay](../../../logs/pre_editor/cinematic-2cur/silk1/matching.json)

Against the frozen home stills, the overall RGB averages improved slightly. The tails and important local highlights tell a different story.

| Held image, U → U-R | Court | Arcade |
|---|---:|---:|
| Whole-frame mean absolute RGB code error | 6.239 → 6.125 | 5.655 → 5.586 |
| Pixels exceeding 20 codes | 196,560 → 188,280 | 203,983 → 206,429 |
| Isolated bright excess above 32 | 2,290 → **2,358** | 1,431 → **1,044** |
| Isolated bright excess above 64 | 300 → **400** | 651 → **429** |
| Isolated missing peaks above 32 | 16 → 16 | 2 → 3 |
| Bright reference deficits above 32 after allowing a one-pixel search | 23 → 26 | 8 → 8 |

[Visual measurements](../../../logs/pre_editor/cinematic-2cur/visual1/visual.json) count a bright speck only when luminance exceeds both its eight neighbors and the reference by the threshold. Exchanging reference and output gives the isolated missing count. The broader deficit test requires reference luminance above 200 and checks the best match in a 3 × 3 area. Of Court's 2,358 isolated excesses above 32, 1,917 had the largest excess in blue. The viewer exposes these residuals directly.

The registered comparison uses home and outbound steps 8, 16, 24 and 32. Detail is luminance minus the four-neighbor average. Moving error is mean absolute change in the difference from the reference detail. Missing counts are reference-minus-render luminance above 32 across the five poses. The [free-walk test](../../../logs/pre_editor/cinematic-2cur/tracks1/tracks.json) projects actual same-surface primary samples through adjacent saved matrices and compares their detail changes. It checks in-bounds pairs only, nine steps for paving and 16 for each other region. Occlusion, parallax and genuine BRDF changes can affect it. There is no fresh ground-truth free walk.

| Region, U → U-R | Registered moving error | Registered missing | Walk detail change | Walk changes above 32 |
|---|---:|---:|---:|---:|
| Floor lamp | 5.09 → 4.85 | 282 → 252 | 1.51 → 1.48 | 129 → 123 |
| Paving | 10.48 → 8.43 | 18 → 25 | 7.81 → 6.60 | 72 → 37 |
| Capital | 8.49 → **8.84** | 71 → **390** | 4.70 → **4.90** | 61 → **149** |
| Lantern | 8.42 → 8.10 | 740 → 739 | 5.42 → 5.25 | 1,891 → 1,872 |

The capital worsened by both measures. Paving is more stable on the measured walk but loses some highlight energy. The deterministic return therefore passes a narrower test than the mandatory motion and reflection gate. No stability or visual acceptance is claimed.

### Complete lookup, inaccurate illumination

The final traces recorded zero missing primary, through, reflected or reflected-through lookups. In Court that covers 609,863,105 / 130,189,909 / 295,016,822 / 68,401,153 requests respectively. In Arcade the counts were 593,864,386 / 130,183,866 / 276,079,721 / 59,086,109. U's marked field missed 10.856% / 4.689% of reflected front attempts on those traces. The adaptive path changes the attempt population.

[Held support and spatial errors](../../../logs/pre_editor/cinematic-2cur/spatial1/spatial.json) compare the same primary and reflected control hits against the independent point estimator. Relative L1 is summed absolute RGB difference divided by summed absolute reference RGB. Distances and angles below refer to the front representatives. The last angle is the p95 change in the luminance moment direction due to encoding for nonzero moments.

| Control | Front / required reverse covered | Front / reverse incident L1 | Outgoing L1 | p95 separation | p95 geometric normal angle / encoding angle |
|---|---:|---:|---:|---:|---:|
| Court primary | 4,608 / none required | 9.39% / — | 6.63% | 82.14 mm | 0.00° / 0.145° |
| Court reflected | 4,397 / 440 | 12.87% / 28.09% | 4.23% | 88.40 mm | 10.70° / 0.134° |
| Arcade primary | 7,648 / 1,741 | 17.01% / **65.95%** | 12.31% | 60.82 mm | 13.14° / 0.155° |
| Arcade reflected | 6,332 / 850 | 20.72% / 20.73% | 4.96% | 91.34 mm | 10.04° / 0.144° |

Arcade primary reverse reference energy is small, averaging 0.001675 with MAE 0.001105. Relative errors still reveal deficient signed support. Raw front errors before compact encoding were 9.38%, 12.86%, 17.01% and 20.72%. Precision pages alone cannot cure the separation, estimator and visibility errors. The controls share transport assumptions and are not exact Cycles ground truth.

**Visible leak.** On the [Silk Arcade wall](../../../logs/pre_editor/cinematic-2cur/wall1/wall.json), all four lanes at (1540, 910) map to unpinned site 1,563,121. The raw blue incident value was 0.22257 and the compact value 0.22258. The neighboring sample at (1540, 835) was 0.01191. The resulting pixel was RGB (55, 71, 96), versus (36, 18, 3) in U and (42, 22, 4) approved. Of the 2,730 pixels in the 35 × 78 patch, 2,174 had blue more than 20 above red. Both controls had zero. The [independent segment test](../../../logs/pre_editor/cinematic-2cur/sections1/segments.json) intersects the intervening wall, leaving the representative 0.338 mm behind it. Another at (1348, 878) lies 3.474 mm behind. A connected patch on one draw can straddle an occluder from a different draw. The ceiling also shows coarse steps in fixture contact. The defect exists with the full-precision site and fixed residency.

**Signed correction failure.** The linear counter in the finish pass found totals below −0.001 in 7 jobs across 7 Court frames and 2,004 jobs across 214 Arcade frames, versus 0 / 488 in U. Arcade peaked at 25 in a frame. These are job observations, not unique pixels. Anchor checks precede reconstruction of the final main specular contribution. Display clamping cannot certify energy conservation. The count flags a failed signed composition check. No unique cause or all-pixel lower bound is inferred.

## Compatibility, limits and decision for the Owner

The private [capability selector and session](../../../tools/cinematic_bridge/hybrid/provider.py) retain the inactive, absent-binary and unsupported paths. New histories are allocated only inside the eligible, admitted session. The actual inactive Day load had no provider, CUDA, NVRTC or OptiX modules. This host assumes static ownership, the existing mesh and sampler layout, at most 29 owners and one ordered alpha atlas. Scene names choose fixture data only.

Geometry and placement, material graph and Full image identities, finite sources, scene layout and solve generation determine eligibility. A revision mismatch requires retirement, invalidation and fresh admission. No moving radiance history survives a camera change. This private fixture assumes fixed assets during a session. It does not detect arbitrary edits inside live GPU storage. A live dynamic change would require fresh direct and shadow evaluation and invalidation of dependent visibility, weights and history. A change to a baked source would also invalidate its static transport. No dynamic GI was attempted.

Production Directional, Point and Spot evaluation and shadows, legacy material paths, AA choices and the 4× default are unchanged. No dynamic lights were injected to claim coverage. The ordinary Release executable remains mutable. [Day Cinematic](STAGE_3C_SPONZA_CINEMATIC_DAY_INTEGRATION_REVIEW.md), Sponza Day, Bistro Day, Bistro Night, Sponza Q6 and [Emerald R4A](STAGE_3C_EMERALD_NIGHT_SCALE_ARCHITECTURE_REVIEW.md) retain their resources and requirements. Existing accepted scene observations remain historical. No compatibility smoke or ordinary Release Editor integration was justified by these results. No manual acceptance is recorded.

### Failures retained and checks available

* The domain sizing trial remains separate. [First](../../../logs/pre_editor/cinematic-2cur/link1/console.log) and [second](../../../logs/pre_editor/cinematic-2cur/link2/console.log) shader link failures remain with their sources. The final programs linked within the device limits. The intermediate footprint trial omitted the isolated close-light fan in its field diagnostic. The final witness includes that term exactly once. Only the paired material output from that trial supports the isolated footprint comparison.
* [Court's first replay](../../../logs/pre_editor/cinematic-2cur/court1/console.log) differed in one signature word at the unsaved walk step 57. Stable work-list ordering replaced variable append order. The [focused repeats](../../../logs/pre_editor/cinematic-2cur/court2/focused.json) from both directions, a hold and a reset produced zero differing bytes. The selected trace matches that earlier replay and its own full replay. The underlying cause of the original word difference remains unproven.
* The first scoring attempt stopped on negative totals. The [final analysis](../../../tools/cinematic_bridge/resident/scores.py) reports the signed check as **FAIL** while measuring the remaining evidence. No rendering change or qualification waiver followed. Intermediate failures have no acceptance status.
* All private changes live in [the resident tools](../../../tools/cinematic_bridge/resident/), [the new evidence tree](../../../logs/pre_editor/cinematic-2cur/) and this review with its offline viewer. From the worktree root, `C:/Python/venv/Scripts/python.exe -B tools/cinematic_bridge/resident/verify_study.py check` checks retained inputs, the current report and the viewer without launching a renderer. The Node check exercises the script and local file references through a DOM stub. It is not a browser screenshot or an Editor run.

### Owner options

1. **Recommended — keep this as a negative feasibility result.** Preserve the complete addressing, compact representation, counters, shared ownership and deterministic return evidence. Continue using the existing accepted scene paths. Leave Night Cinematic unadmitted with the native 30 FPS and quality requirements intact.
2. **Authorize a separate, bounded follow-up only if the expected benefit warrants it.** Require occluder-aware placement at the demonstrated wall and ceiling contacts, a signed-energy check before display, and an explicit time and residency case before another run. The current numbers put the second finite-light query window and repeated coat and return work first for cost. Any proposed reduction must preserve source visibility, moving highlights and the six complete updates. More precision at the existing sites or cheaper map calls alone cannot justify a run.

The decision applies to the measured configuration on this hardware. It does not establish a general lower bound for OpenGL or OptiX. Work stopped before full Night generation, LookDev-2D, Emerald R4B or later stages. No changes to production source, installed settings, accepted packages or publication state. No staging, commit, tag, push or publication. **Stage 3C remains OPEN AND UNPUBLISHED.**

## Disk Cleanup

[Pre-cleanup identities](../../../logs/pre_editor/cinematic-2cur/audit.json) · [Retained hashes](../../../logs/pre_editor/cinematic-2cur/retained.json) · [Measured cleanup](../../../logs/pre_editor/cinematic-2cur/cleanup.json) · [Focused verification](../../../tools/cinematic_bridge/resident/verify_study.py)

C: free space was **47.60 GiB** at task entry, **45.82 GiB** immediately before cleanup (49,198,243,840 bytes), and **46.76 GiB** immediately after (50,211,995,648 bytes). The independent volume delta was +1,013,751,808 bytes. **Allocated storage reclaimed was 1,013,764,096 bytes (966.80 MiB)** counted once per file identity.

* Shared 207 verified identical immutable PNG duplicates within the new study, preserving all 312 paths and 105 distinct files, saving 751.03 MiB. Their bytes and link ownership were verified. Never edit these shared captures in place.
* Losslessly compressed 80 new readbacks, field tables, telemetry, manifests, signatures and shader outputs, saving 214.61 MiB. Removed only the proven reproducible second layout build intermediates (0.60 MiB) and this study's private OptiX cache (0.56 MiB).
* Rechecked all 906 retained file hashes, page generation and payloads, recorded signatures and work counts, both Release service binaries, selected production inputs, 12 runtime libraries, 80 shaders and four current scene identities and settings. Verified the linked resource paths and 11 nonempty extents, Day's measured return digests, Q6 and R4A identity roots, and availability of four recovery bases and 15 archives. Large unused historical archives and lighting volumes were not rehashed. The ordinary executable matched its entry bytes without restoration. Current and recoverable releases, dependencies, original work, references, logs and lighting data are preserved.

| Final worktree | Branch | HEAD |
|---|---|---|
| `C:/dev/GEngine` | `feature/imgui_editor` | `2829cfa` |
| `C:/dev/GEngine-physics` | `physics/refactor` | `8903028` |
| `C:/dev/GEngine-pre-editor` | `pre-editor/refactor` | `c964bbc` |
| `C:/dev/GEngine-rendering` | `rendering/refactor` | `9995074` |

No worktrees were removed. Salvage and worktree savings were zero. C: stayed above the 20 GiB floor and within the preferred 40–50 GiB range at close. The new retained evidence consumes some of the original free space. The evidence tree is local and Git-ignored. Keep it with the viewer, including the post-cleanup receipt at `logs/pre_editor/cinematic-2cur/verified.json`. A production generation would need a fresh disk and GPU assessment. The external SSD was untouched.
