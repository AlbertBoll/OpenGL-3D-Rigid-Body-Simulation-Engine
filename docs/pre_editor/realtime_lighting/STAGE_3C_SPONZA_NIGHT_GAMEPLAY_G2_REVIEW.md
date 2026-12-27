# Stage 3C · Sponza Night Gameplay G2

## Owner acceptance on 27 December 2026

**The Owner completed manual inspection and approved Gameplay G2 with four documented exceptions.** The [acceptance record](../active/STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G2_OWNER_ACCEPTANCE_01.json) authorizes one integrated commit, one annotated tag and a push of both refs to `origin`. The [checkpoint manifest](../../../pre-editor-checkpoints/stage-3c-sponza-night-gameplay-g2-checkpoint.json) records the build, content hashes and recovery inputs. The post-push receipt belongs in `STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G2_PUBLICATION_REPORT.md` locally. Only that receipt can establish remote verification.

This acceptance covers scene `96dcf5ea39ca73fb`, its 29 octagonal lanterns and paired Points, G1 materials, moon, sky, exposure, 1024² stationary Point depth, the connected surface field with occluder-aware contact support and signed front and reverse illumination, and the standard OpenGL integration and performance work. All 1,933 G2 solver blocks remain available. Reflected silhouettes are incomplete, warm off-probe reflections are missing in places, sustained 60 FPS remains unresolved and Bistro Night coverage stops at the focused resource checks. The full-scene Bistro Night estimate of 1,142 MiB falls below the 1,260 MiB study guard. No performance or safety threshold changed. G3 remains outstanding. **Stage 3C stays open. Phase 43 is not approved.**

### Final standard integration

The ordinary Visual Studio 2022 **GEngine.sln → GEngineEditor → Release x64** build passed with zero warnings and errors. MSBuild found compilation and linking up to date. Deployment checked 318 assets and copied zero. All 337 Release identities match the reviewed build, including the executable, engine library and deployed shader in the [Release table](#release-integration-and-runtime-cost). The reviewed executable SHA-256 remains `3793d7fdd0e1c476137c1a830543deb88d80fe33df1a88f8704a6c4b04fd24db`.

One ordinary Editor launch opened the empty Sandbox, selected **Sponza Night Gameplay** independently through GEngine Showcase and returned to the empty Sandbox. It presented 176 entities and 436 draws with High Fidelity active. Minimum free GPU memory was 1,719 MiB. Shutdown returned zero with no managed allocations left or allocation refusals. All five current preference files were restored. See the local [build](../../../logs/pre_editor/gameplay-g2/buildpublication/result.json), [smoke record](../../../logs/pre_editor/gameplay-g2-publication/smoke.json) and [preservation checks](../../../logs/pre_editor/gameplay-g2-publication/integrity.json). The image and timing results below are the original qualification.

### Reopening and recovery

1. Use the [normal Windows setup](../../../README.md) and the standard Release target. If the solution needs generation, run `.\vendor\bin\premake\premake5.exe --with-jolt vs2022` at the repository root. Open `C:\dev\GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject` in the Editor. Under **Content Browser → Project Assets → Scenes → Showcase**, double-click **Sponza Night Gameplay**. The existing [Showcase command](../../../Open-GEngine-Showcase.cmd) opens the same project.
2. Git carries the source, selected tools and records. Keep the licensed Showcase library, shared Day assets, project and profile, generated streams, solver blocks, offline inputs, captures and Release recovery files locally. Gallery images and log links resolve against those retained directories. A Git checkout alone cannot reconstruct the licensed project.
3. For recovery, close the Editor and use a fresh destination on C: with sufficient guarded capacity. Restore the retained Showcase base and verify the 214 shared inputs against `logs/pre_editor/gameplay-g2/install02/manifest.json`. Verify `logs/pre_editor/gameplay-g1/Gameplay-G1-Showcase.zip` against the checkpoint and its 186 entries against `gameplay-g1/package3/manifest.json` under the same log root. Keep the G1 scene separately. Copy the other G1 entries, including the unchanged GERV and inactive GEIRF, to their project-relative paths.
4. From `logs/pre_editor/gameplay-g2/package02`, use `bound.gescene` for `Assets/Scenes/Showcase/Sponza Night Gameplay.gescene` and copy both final streams to `Assets/Directional Lightmaps/`. Verify all 188 file hashes in the G2 install manifest before using the recovered project. Keep the package, G1 archive and licensed sources intact. Never overwrite a shared file or either name of a hard link in place.
5. For exact binary recovery, `logs/pre_editor/gameplay-g2/entry.json` maps the retained G1 Release members. In a fresh output tree take the 334 unchanged members from that mapping and the three changed members from `logs/pre_editor/gameplay-g2-publication/reviewed-release-delta.zip`. Verify all 337 hashes in `gameplay-g2/buildpublication/products.json` under the log root. Ordinary use needs no offline solver or alternate Editor.

## Original G2 handoff before Owner inspection

The following review and the linked gallery preserve the original observations, status and measurements at handoff. The acceptance above supersedes the pending review language.

**Stage 3C remains open and unpublished.** The Owner accepted the [G1 visual design](STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G1_REVIEW.md). G2 has its own review. This record covers the editable OpenGL scene `96dcf5ea39ca73fb` in GEngine Showcase.

[Open the six-camera gallery](STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G2_COMPARE.html) · [Inspect the scene](#inspect-the-final-scene) · [Frame times](#performance-and-stability) · [Free View](#verified-free-view) · [Recovery and disk](#disk-cleanup)

**The complete surface field is installed for Owner review.** The new directory keeps the 1024² Point depths and fits the existing 256 MiB combined limit. All six views moved closer to the matched offline controls in mean display luma error. The paving in Silk Arcade still lacks much of the warm reflection visible in the offline control.

The ordinary Release Editor met 30 FPS in all reported windows. Moon Court measured **39.16 FPS**, forward travel **47.88 FPS** and the turn at the arch **56.74 FPS**. The 60 FPS preference was met only in two stationary views. The [final checks](../../../logs/pre_editor/gameplay-g2/post03/integrity.json) confirmed the installed resources, all 1,933 solver blocks and G1 recovery.

## Scope and recovery

The comparison baseline is the Owner-inspected G1 scene, SHA-256 `c62ad8c91dd7903e9440c140c3f769d1554b41907bebb904edd31d4e6bf7d702`. Its 23 hanging lanterns, six votives, 29 paired Points, moon, sky, signed material frames, ordered layers, cameras and AgX +1.43 EV stay fixed. The lighting input removes only the coarse irradiance-field binding. The [input inventory](../../../logs/pre_editor/gameplay-g2/dgeo/source.json) binds 883 project inputs, including the original visibility resource. The geometry key is `8084c55219c469f1c09d58639461703c694336458e8e30d5c90ce8c1785238b9`.

The [entry record](../../../logs/pre_editor/gameplay-g2/entry.json) binds the [G1 recovery archive](../../../logs/pre_editor/gameplay-g1/Gameplay-G1-Showcase.zip), the previous 337 Release products or their identical retained copies, source snapshots, original preview, six screenshots, two full-rig references and [timings](../../../logs/pre_editor/gameplay-g1/finalEditor/timings.json). The archive holds 186 project members and requires the shared library. Keep the shared files in place. Recovery must preserve subsequent edits. No earlier scene supplies any lighting samples to G2.

I followed the [real-time objectives](OBJECTIVES.md), [Bistro objectives](../bistro_night/OBJECTIVES.md), [Day integration](STAGE_3C_SPONZA_CINEMATIC_DAY_INTEGRATION_REVIEW.md), [standard Day Release](STAGE_3C_SPONZA_CINEMATIC_DAY_STANDARD_RELEASE_INTEGRATION.md), [Night Q6](STAGE_3C_SPONZA_NIGHT_HIGH_FIDELITY_REFERENCE_REVIEW.md), [Night final reference](STAGE_3C_SPONZA_NIGHT_FINAL_REFERENCE_REVIEW.md) and [U-F local diagnostics](STAGE_3C_SPONZA_CINEMATIC_TARGETED_CORRECTNESS_QUERY_REVIEW.md). OptiX is confined to offline generation and controls. The rejected real-time Night Cinematic campaign stayed closed.

## G2-A · Resource admission

**Keep the 256 MiB combined cap and the 1024² GERV0004. No policy amendment was needed.** The measured Gameplay layout differs from the older Day estimate. The original explicit side table would have taken 191,509,276 GPU bytes. Adding the 92,274,688-byte GERV would have exceeded 268,435,456 by 15,348,508 bytes.

Every occupied side here has exactly one direct texel. The atlas is 4,096 wide. A 12-bit X coordinate and the Y bits above it encode a row-major ordinal. GELM0009 stores two matching side masks and a tagged running count per 16 triangles. The side's rank within the mask completes the address. This removes 6,694,366 redundant 32-bit words. It changes neither the lightmap texels nor the shadow maps. The [directory builder](../../../tools/sponza_gameplay/g2/topology.py) checks the address order. The [reader](../../../GEngine/src/Renderer/StaticLightingStorage.h) enforces masks, prefix sums, extents and padding before upload. Earlier formats retain explicit indexing. The 832² alternative was unnecessary. There is no assertion of its GPU equivalence.

| Resource | File bytes | Managed GPU bytes |
| --- | ---: | ---: |
| GELM0009, 4096 × 1636, three RGBA16F layers and directory | 164,996,399 | 164,731,812 |
| Existing GERV0004, 14 exterior layers, one local depth and 29 Point depths | 92,275,240 | 92,274,688 |
| Combined legacy charge | | **257,006,500** |
| GEHF0001, three stores | 508,346,460 | 508,346,372 |
| All three resident | | **765,352,872** |

The [actual layout](../../../logs/pre_editor/gameplay-g2/complete/structure.json) leaves **11,428,956 bytes** under the combined cap. GEHF allocates 68,086,484 bytes for geometry, 39,516,552 for panel coefficients and 400,743,336 for detail. The existing device checks, shared accounting, transfer limit, retirement and refusal paths stay in force.

Before the solve, the [Release OpenGL probe](../../../tools/sponza_gameplay/g2/admission.cpp) uploaded exact-length private streams with the real directories, zero coefficients and the installed GERV. [Charges](../../../logs/pre_editor/gameplay-g2/gltest01/charges.csv) went from 257,006,500 to 765,352,872 bytes. A second GELM or GERV could not overlap the first under the cap. Two independent GEHF allocations held 1,273,699,244 bytes. A retiring owner kept the old charge until release. The peak including transfer was **1,274,747,820**. Retirement returned to one field, then GERV only, then zero. [Board telemetry](../../../logs/pre_editor/gameplay-g2/gltest01/cost.json) recorded 7,166 MiB minimum free in that isolated test. The allocations alone do not measure loaded scene performance.

For the textured scene, G1's measured minimum was 2,440 MiB with this same GERV resident. I gave no credit for removing the preview. The larger of two conservative increments, a second complete legacy pair plus the field or two GEHFs and one new GELM, including 2 MiB for transfer in either case, left **1,311.31 MiB** projected free. This exceeds both 1,260 MiB and the absolute 1,024 MiB reserve. The [decision before generation](../../../logs/pre_editor/gameplay-g2/dgeo/admitted.json) pins the layout, trials, sources and segment limits.

### Disk plan

C: had 42.93 GiB free at production admission. The [plan](../../../tools/sponza_gameplay/g2/admit.py) allows 1,789,906,920 bytes of retained float blocks and 7,465,185 bytes of allocation tails. It reserves 200 MiB of retained overhead, 144 MiB for extra samples and checks, and the larger of 208 MiB of solve scratch or 673,342,859 bytes of final streams plus 216 MiB for review. Peak pending writes total **3,057,917,524 bytes**. Projected free was 40.08 GiB. The controls stay above 40 GiB at entry, 35 GiB while running and the 20 GiB absolute floor. Each segment checks its own remaining write needs.

The [runner](../../../tools/sponza_gameplay/g2/batch.py) authenticates ordered blocks, frees disposable OSL and camera data after each successful segment, and resumes from the contiguous verified prefix. [Collection](../../../tools/sponza_gameplay/g2/collect.py) hashes the concatenated bytes in order without creating a second raw file. Panel filtering stays in memory. Installation shares only the two new immutable streams with the generation package on the same volume. The 1,783 Day blocks remain separate. The final [retained allocation](../../../logs/pre_editor/gameplay-g2/retained.json) includes the earlier layout work and review evidence as well as the production solve.

## Connected support and contact checks

The [actual draw map](../../../logs/pre_editor/gameplay-g2/dgeo/meta.json) covers 436 draws and 5,208,620 triangles. There are 349 architectural draws including three ordered dirt layers, and 87 parts on the approved octagonal fixtures. Only 32 zero-area triangles lack support. The base has 5,208,588 front and 1,485,778 reverse addresses. Using all potential occluders in support tests is conservative. Light transport and rasterization still apply material opacity.

* [Domains](../../../logs/pre_editor/gameplay-g2/ddomains/console.log) yielded 299,441 sheets and 890,620 cuts. The Day spacing of six intervals per metre and 8 cm contact spacing is retained. [Plane placement](../../../logs/pre_editor/gameplay-g2/planes/plan.json) gives 28,164 panels, 2,108,025 interpolation triangles and 1,646,523 signed sites. Two failed constrained triangulations route all 16 sides through the alternate geometry path. Blocker trimming and the directed visibility filter keep 11,218,932 panel and 1,392,278 facet links. Both filter checks recorded zero violations.
* [Angular refinement](../../../logs/pre_editor/gameplay-g2/cells/console.log) added 988,829 sites locally. The primary forest uses 10,420,640 sites. Single-leaf answers supply 5,329,011 identical base positions. The remaining 1,365,355 base positions are independent. [Exterior checks](../../../logs/pre_editor/gameplay-g2/outerscan/console.log) identified 123,867 placements behind intersecting solids and moved them before transport.
* The [first independent replay](../../../logs/pre_editor/gameplay-g2/support01/console.log) found **857 blocked segments** at the triangle-wide fallback. The [contact pass](../../../tools/sponza_gameplay/g2/cover.cpp) tests the volume swept from the original oriented face to its tap, splits along blocking geometry and searches locally for clear representatives. Earlier attempts left 11.64, 2.03, 0.0875 and 0.000218 m² unresolved. The [fifth pass](../../../logs/pre_editor/gameplay-g2/cover05/console.log) left zero unresolved area in the construction, kept 978,262 clear placements and produced 387,093 secondary roots, 1,096,280 cuts and 1,483,373 signed sites. Its maximum depth was 28. GEHF retains grid layout 3. The optional version 4 region tree contains this second directory. The shader consults it only after a primary miss.
* The [final independent replay](../../../logs/pre_editor/gameplay-g2/support02/summary.json) tested **542,492 receivers and 1,152,354 positive-weight segments with zero intersections**. It includes floor, walls, columns, arches, fabric, all lanterns and mounts, plus four sample positions at each of the six U-F pixels. Of these observations 1,866 use the new contact lookup. The [test](../../../tools/sponza_gameplay/g2/support.cpp) has a 0.2 µm segment endpoint tolerance. This is finite evidence. Sub-tolerance intersections and grazing floating-point differences remain possible.

## G2-B · What the field contains

The [Gameplay adapter](../../../tools/sponza_gameplay/g2/night.py) uses the [Day solver](../../../tools/cinematic_day/solve.py) and the frozen [G1 fixture functions](../../../tools/sponza_gameplay/cycles.py). It verifies all 29 Point locations, colors, intensities, ranges and fade windows, the single moon, sky, matching geometry counts and inactive pane emission for incident rays. The 349 architectural draws block the paired Points. The housings participate in the sky and moon solve. The first ray sees occluded sky or actual surfaces. The analytic sources contribute at subsequent hits. This includes returned moonlight, returned light from the entire rig, multiple diffuse bounces and supported glossy and transmitted paths.

The [solver setup](../../../logs/pre_editor/gameplay-g2/plane001/lighting.json) disables camera visibility for the moon and Points on the sampling rays. A ray that reaches a surface can return their reflected light. The live renderer owns their direct contribution at the receiver, including shadows. No signed difference of separate noisy solves is used. Milk glass remains visible as authored in the Editor. The offline material has zero powered emission and no emission sampling, so each lantern has only one powered source.

The [installed scene check](../../../tools/sponza_gameplay/g2/bind.py) removes the provider fields in memory, then requires every other scene value to equal G1. It verifies the referenced project files separately. The moon retains intensity 2.6, RGB (0.33, 0.636, 0.98) and a 1.12° disk. The sky retains 1.19 × (0.202, 0.434, 0.933). Signed tangents, normal maps and the order of the three dielectric layers stay intact. Two-sided velvet keeps 0.66 normal strength, 0.39 sheen at 0.55 roughness and 0.16 diffuse transmission. The paving still uses roughness `max(0.211, 0.625G − 0.11)`. These are the [accepted G1 settings](STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G1_REVIEW.md), with no fitting to the new images.

The serialized Point mode is named `Quadratic`. The measured G1 irradiance factor at distance d uses `80 × intensity × color / d` times the square of the clamped linear fade from `range × fadeStartFraction` to range. The offline Point uses energy `4π × 80 × intensity`, the linear falloff socket and that same fade twice. Ranges span 1.83–6.9234 m. The two fade starts are 0.1291228133 and 0.1061979352 of range. The [ten GPU receiver controls](../../../logs/pre_editor/gameplay-g2/unitscpu02/units.json) reached maximum relative error 0.00005873. [Shadow linking](../../../logs/pre_editor/gameplay-g2/unitscpu02/law.json) gave red 0.584392 against 0.584393 expected through the excluded housing and zero behind the wall.

Each oriented site gets 2,048 hemisphere paths. The fixed limits are 10 total, 6 diffuse, 5 glossy, 8 transmission and 48 transparent events, seed 31397. The estimator projects signed RGB SH9 with the geometric normal anchored to the sampled E/π integral. A single geometry-approved filter pass uses all 27 coefficients consistently. GEHF uses Day's normal-weighted opponent fit. GELM retains normal chromaticity and signed directional luminance. The historical Bistro recurrence starts from its outgoing source term and propagates diffuse exchange over stored links for six updates. Cycles samples paths with material lobes, visibility, finite depth and stochastic termination. Six diffuse bounces do not make these estimators mathematically identical.

The [initial full-scene pilot](../../../logs/pre_editor/gameplay-g2/sample01/observation.json) measured open-sky error 1.43 × 10⁻⁷ and maximum normal-anchor error 1.11 × 10⁻¹⁶. All eight opposing cloth pairs differed. A stone sample changed by 0.233 red from G1. [Replaying the near clip](../../../logs/pre_editor/gameplay-g2/proximity01/proximity.json) at 100 µm reproduced all G1 CPU samples exactly. The response stabilized near 0.352 at 10, 2 and 1 µm. Eight matching seeds at 1 µm gave CPU/GPU mean absolute channel difference 0.000306. The production GPU camera uses the established 1 µm clip.

Under three votives, 18 samples required a tighter origin. Together with 6,935 extremely close contact positions they form the CPU batch. After near-offset compensation, [OptiX still missed 43 of 2,048 blocked rays](../../../logs/pre_editor/gameplay-g2/gap02/nanometres.json) at 37 nm. [The CPU control](../../../logs/pre_editor/gameplay-g2/gapcpu03/nanometres.json) with a nominal 1 nm ray offset passed all three blocked distances and the open control. It supplies these 6,953 addresses at the same path count and depth. This targeted control does not establish nanometre accuracy everywhere in the scene.

### Whole-scene generation

The five [admitted jobs](../../../logs/pre_editor/gameplay-g2/dgeo/admitted.json) ran in 12 segments. The [verifier](../../../tools/sponza_gameplay/g2/collect.py) rechecked every digest, contiguous range, seed, source, transport setting and projected normal integral. All **1,823 initial blocks** passed. The maximum absolute disagreement at the normal was 1.91 × 10⁻⁷ or less. The 18,116.63 s total counts block solve time. Startup, closure checks, extra samples, encoding and controls are separate.

| Ordered result and SHA-256 prefix | Sites | Blocks | Initial paths | Solver seconds |
| --- | ---: | ---: | ---: | ---: |
| [Panels and facets · bbaa1a45c23a](../../../logs/pre_editor/gameplay-g2/planes/result.json) | 1,646,523 | 201 | 3,372,079,104 | 2,003.19 |
| [Primary regions · b525c5fcb34f](../../../logs/pre_editor/gameplay-g2/cellplan/result.json) | 10,420,640 | 1,273 | 21,341,470,720 | 12,640.54 |
| [Independent base · 68f909f079d5](../../../logs/pre_editor/gameplay-g2/baseflow/result.json) | 1,365,337 | 167 | 2,796,210,176 | 1,636.26 |
| [Contact regions · 1b1a331ef302](../../../logs/pre_editor/gameplay-g2/coverflow/result.json) | 1,476,438 | 181 | 3,023,745,024 | 1,793.29 |
| [CPU near contacts · 6e70d64c3e16](../../../logs/pre_editor/gameplay-g2/microplan/result.json) | 6,953 | 1 | 14,239,744 | 43.34 |
| **Total** | **14,915,891** | **1,823** | **30,547,744,768** | **18,116.63** |

The [first variance check](../../../logs/pre_editor/gameplay-g2/averages/assessment.json) reused Day's narrow rule. One base site, five panel sites and twelve facet sites qualified. Additional rays reduced mean absolute error against independent normal-luminance estimates from 4.421 to 0.0068, 2.751 to 0.0626 and 1.136 to 0.0069 respectively. Among the next 32 peak controls per group the errors were still 1.240, 1.369 and 0.275. The random controls were around 0.001. These controls motivated a second pass. No control coefficient entered the field.

The [second pass](../../../logs/pre_editor/gameplay-g2/bandmean/assessment.json) used the broader criterion in [the existing sampling study](../static_lighting_visibility/SAMPLING.md). The largest path must exceed the positive 95th percentile of total site luminance in the same population and provide more than half its own site's estimate. The earlier 18 sites were excluded. This found 1,059 other sites. As in Day, the total batch count per selected site was 64 times the ceiling of peak divided by percentile. All original batches retain equal weight. The extra samples included 64 independent check batches per selected site and per comparison point.

| Population | Additional sites | Initial MAE | Revised MAE | Change in sum |
| --- | ---: | ---: | ---: | ---: |
| Base | 64 | 0.7548 | 0.0562 | −0.0478% |
| Primary regions | 652 | 0.6499 | 0.0379 | −0.0881% |
| Contact regions | 247 | 0.5965 | 0.0429 | −0.1997% |
| Panels | 96 | 0.8219 | 0.0531 | −0.0530% |

Strong multi-path fluctuations still appeared at the housings, especially the bronze. As a focused G2 addition, I used the [solver's dispersion column](../../../tools/cinematic_day/solve.py) as a sampling signal. It is the square root of the sum of squared path contributions after subtracting the squared total divided by the path count. It is a proxy for variation. It does not estimate a display error. The [dispersion schedule](../../../logs/pre_editor/gameplay-g2/spread/plan.json) selected **all** 7,354 remaining sites above 0.15 in those units, across the entire scene. I chose that threshold after inspecting the second comparison. It was below the large fixture fluctuations and above the residual dispersion of all previously refined sites. The [fixed allocation](../../../tools/sponza_gameplay/g2/spread.py) gave each 16 times the ceiling of dispersion divided by 0.15, capped at 128 batches including the original. No light value was capped. This does not change the transport model, positions or directional representation. Each of four populations has 128 random selected sites with 64 new check batches apiece. Selection on measured variance can bias the result. It cannot prove global convergence.

| [Dispersion check](../../../logs/pre_editor/gameplay-g2/refined/assessment.json) | Sites | Initial MAE | Revised MAE | Change in sum |
| --- | ---: | ---: | ---: | ---: |
| Base | 314 | 0.2215 | 0.0438 | −0.0205% |
| Primary regions | 4,297 | 0.2053 | 0.0340 | −0.1105% |
| Contact regions | 1,671 | 0.1830 | 0.0404 | −0.2743% |
| Panels and facets | 1,072 | 0.2124 | 0.0411 | −0.0524% |

The three disjoint refinements used seeds 470923, 716537 and 3378629. [First](../../../logs/pre_editor/gameplay-g2/additional/result.json), [second](../../../logs/pre_editor/gameplay-g2/variance/result.json) and [third](../../../logs/pre_editor/gameplay-g2/spread/result.json) contribute 477,281 extra batches, or **977,471,488 additional paths**. This produced the [first complete candidate](../../../logs/pre_editor/gameplay-g2/package01/package.json), with 31,525,216,256 lighting paths. Its 266,993,664 independent assessment paths were excluded from the coefficients.

The first full run and its three refinements took 18,863.29 s of block time. I retained the [measured result](../../../logs/pre_editor/gameplay-g2/post02/integrity.json) before the final refinement.

### Final sampling check

A bright triangular patch on the plaster beside a hanging lantern survived the original variance tests. Its [first Editor image](../../../logs/pre_editor/gameplay-g2/editor02/hanging.png) prompted an inspection of lane 339136. Four native receiver samples, including (1227, 573), resolved to primary cell 251847. One path contributed 0.12347 out of 0.15178 normal luminance. The original dispersion of 0.12345 escaped the earlier 0.15 test. Two adjacent sites were around 0.03. This was an estimator issue on a supported surface.

I chose a [whole-scene threshold](../../../tools/sponza_gameplay/g2/peaks.py) of at least 0.05 for the peak path contribution and over half the current estimate. The selection used all site records without camera masks. The [regular plan](../../../logs/pre_editor/gameplay-g2/priority/plan.json) and [near-contact plan](../../../logs/pre_editor/gameplay-g2/microextra/plan.json) added 63 new batches per selected site, with seeds 3842701 and 3842707. One previously refined site retained all 32 earlier batches, giving it 95 in total. The others now had 64. The [weighted estimates](../../../tools/sponza_gameplay/g2/peaks_result.py) reduced the plaster value to **0.03152**. The holdouts contain 64 independent batches for each checked site.

| [Regular estimates](../../../logs/pre_editor/gameplay-g2/tailscores/priority/assessment.json) and [CPU contacts](../../../logs/pre_editor/gameplay-g2/tailscores/microextra/assessment.json) | Selected | Checked | Earlier MAE | New MAE |
| --- | ---: | ---: | ---: | ---: |
| Independent base | 185 | 128 | 0.07948 | 0.00509 |
| Primary regions | 1,902 | 128 | 0.07832 | 0.00422 |
| Contact regions | 430 | 128 | 0.09127 | 0.01204 |
| Panels and facets | 402 | 128 | 0.07269 | 0.00499 |
| CPU contacts | 2 | 2 | 0.12805 | 0.00093 |

Two of those 2,921 sites still exceeded at least one threshold, on a metal door and on patinated bronze. **A fresh whole-field scan** also found 70 highly variable sites in the earlier dispersion pass. The [last fixed allocation](../../../logs/pre_editor/gameplay-g2/lastpass/plan.json) included all 72. It added 512 batches per site, with 128 held out separately, using seed 4172323. A mistaken script identity in the [first plan](../../../logs/pre_editor/gameplay-g2/remaining/plan.json) stopped that attempt before launch. The corrected plan verified identical sites, weights and split. [Independent MAE](../../../logs/pre_editor/gameplay-g2/lastpass/assessment.json) fell from 0.15714 to 0.07375. Peak dispersion fell from 0.29351 to 0.07258. No site remained over those two selection thresholds. Finite path variance, conditioning on noisy measurements and directional compression still limit the result.

Across the initial field and all refinements, **1,933 resumable blocks** hold 15,786,539 rows of 120 bytes each, or 1,894,384,680 logical bytes. The complete field uses **31,977,592,832 lighting paths** including 698,168 extra batches. Another **353,239,040 paths** in 172,480 holdout batches are excluded. The maximum normal integral discrepancy across all batches was 4.67 × 10⁻⁷ or less. Final results include the [regular](../../../logs/pre_editor/gameplay-g2/priority/result.json), [contact](../../../logs/pre_editor/gameplay-g2/microextra/result.json) and [last six blocks](../../../logs/pre_editor/gameplay-g2/lastpass/result.json). All ordered float digests, seeds and block boundaries are recoverable.

Block time totaled 19,215.36 s. The 18 generation processes ran for 19,556.44 s including setup. The 76,301 board readings reached 80 °C and at least 2,194 MiB free. Peak working set was 6,448,373,760 bytes. Minimum available host memory was 1,276,473,344 bytes, with 43,499,655,168 bytes minimum disk space during these solves. The retained supplementary work, including the unused plan, consumed 149,071,516 logical bytes within the original 150,994,944 allowance.

By the final encode, both Release builds, the scene compatibility checks and the control imagery already existed. The [remaining disk plan](../../../logs/pre_editor/gameplay-g2/lastpass/plan.json) allowed 80 MiB for one final Editor session, proof and review, in addition to the full pair. The two earlier Editor sessions remained available. After archiving the provisional G2 pair and restoring the geometry files, there was also room for the focused Free View correction. [Five exact spans](../../../tools/sponza_gameplay/g2/backing.py) in the first G2 package served as the geometry source while encoding, saving 161,751,048 bytes of duplicate allocation during the overlap. Each span was checked against its original digest.

## Release integration and runtime cost

The [Visual Studio 2022 Release x64 build](../../../logs/pre_editor/gameplay-g2/build03/msbuild.log) used `GEngine.sln /t:GEngineEditor /p:Configuration=Release /p:Platform=x64 /m:2 /nr:false`. It passed with zero warnings and zero errors. The [output inventory](../../../logs/pre_editor/gameplay-g2/build03/products.json) differs from G1 in the Editor executable, engine library and deployed fragment shader. All 313 previously shared products matched. No project startup setting or launch argument selects a special renderer.

| Release product | SHA-256 |
| --- | --- |
| GEngineEditor.exe | `3793d7fdd0e1c476137c1a830543deb88d80fe33df1a88f8704a6c4b04fd24db` |
| GEngine.lib | `bbd617842f703cbef0c3692bef94205921c8de36421b2cba5d25846d7de5b3b5` |
| pbr_cascade_shadow.frag | `9d6af19e9769371b4848c368f2ba014565eb11bc659ea4fb8d6f6f846b65f9db` |

The five production changes relative to G1 are the [storage reader](../../../GEngine/src/Renderer/StaticLightingStorage.h), [GELM integration](../../../GEngine/src/Renderer/DirectionalLightmap.inl), [High Fidelity integration](../../../GEngine/src/Renderer/HighFidelityLighting.inl), [draw submission](../../../GEngine/src/Renderer/FrameSubmission.cpp) and [fragment shader](../../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag). The [local generation and measurement tools](../../../tools/sponza_gameplay/g2/) stay outside the runtime.

The [first complete field](../../../logs/pre_editor/gameplay-g2/editor01/timings.json) missed the target. Moon Court ran at 21.41 FPS with 45.26 ms of mean GPU time in opaque draws. Silk Arcade measured 28.00 stationary and 29.00 moving. I specialized the existing single finite-disk surface path for a qualifying local specular probe and the current per-view Point list. The shader rejects unlit lobes before fetching Point depths and keeps the opposite lobe on thin sheets. It still uses the authored distance and fade terms, linked stationary depths, local capture, finite disk, material response and correlated MSAA samples. No texture level, filter, shadow budget or sample count was reduced.

Selection depends on the actual draw and lighting capabilities. It requires direct side addressing, opponent surface data, mapped response UVs, one finite unlayered directional owner, current reflection geometry, stationary depth pages, the supported Point falloff and a specular-only capture. Unsupported cases, including Spot lights, another shadow owner and alternate diffuse providers, keep their general paths. Authored edits continue to use the renderer's existing input and visibility invalidation. Recompute static transport after changing baked inputs.

With the same complete first pair, [the optimized build](../../../logs/pre_editor/gameplay-g2/editor02/timings.json) reached 38.88 FPS stationary in Moon Court and 49.56 stationary in Silk Arcade. None of 1,949 measured intervals exceeded 33.33 ms. The [six matched profile comparisons](../../../logs/pre_editor/gameplay-g2/compare02/comparison.json) show per-channel mean absolute differences below 0.006 on a 0–255 scale across the viewport crop. Nine pixels in total differed by over eight levels in any channel. The maximum was 15. These are the two builds **before** the last sampling improvements. The [original build archive](../../../logs/pre_editor/gameplay-g2/preprofile/record.json) binds that comparison.

### Final resource identities

The [final package](../../../logs/pre_editor/gameplay-g2/package02/package.json) uses `GELM0009` and `GEHF0001`. The high-fidelity companion authenticates the base digest in its header and its own payload in its trailer. The [installed manifest](../../../logs/pre_editor/gameplay-g2/install02/manifest.json) binds the shared and local project members. The [installation receipt](../../../logs/pre_editor/gameplay-g2/install02/installed.json) records the scene switch. The only scene differences from G1 are removal of `irradianceField` and addition of `directionalLightmap`, `lightingQuality` and `lightingSha256`. The original `GEIRF003` file remains available for recovery. Its diffuse contribution is inactive.

| Member | SHA-256 |
| --- | --- |
| Sponza Night Gameplay.gescene | `521d1e32ca5e3bf9266a050d904be44e56e15102ca9a3b408c31ecee36edb1d9` |
| Sponza Night Gameplay.gelm | `6615ee63a6519ffad37a0c6c7b959344a5eb5ff17ba7189e4c1f2de84c244b34` |
| Sponza Night Gameplay.gehf | `65af1ab6b0a13e6937041829f7a87c3545d3dd86c57b054095d9dd941ab3de59` |
| GEHF payload | `a9f9f3f2e9b3e27bd1622d7cf70818494e6fd2badbd6153a9305938272429a4c` |
| GERV0004 unchanged | `40eea1da1274c160bd65b3c4707f3acf93b844f4dd9f0dc042015b785f580c23` |
| GEIRF003 retained | `00108f84afc889086997256e8abe150754f7f68086ffe06cdbdf8833643a09b0` |
| Geometry layout | `66d87c99c585dc794bd72c43cdf0084ba3556c289a5588f863adb8fa61bc7c85` |
| Production admission | `6d089c73f0928af360c4975850be4a685938b7cce94192761a0fd8cbc82076e3` |
| Final package record | `efbc8fd299c5112bb728cfc789eaec73d0076972770baa6b91c553ff5395b053` |

The [full-data OpenGL replay](../../../logs/pre_editor/gameplay-g2/gltest03/charges.csv) on the final Release library reproduced the provisional allocation, refusal, replacement and retirement results exactly. Minimum free GPU memory in this isolated run was [7,157 MiB](../../../logs/pre_editor/gameplay-g2/gltest03/cost.json). This is a resource-lifetime test. The textured Editor numbers follow separately.

## Inspect the final scene

[Open the six-camera comparison gallery](STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G2_COMPARE.html) · [Full Editor window](../../../logs/pre_editor/gameplay-g2/editor03/edit.png) · [Piloted frame measurements](../../../logs/pre_editor/gameplay-g2/editor03/timings.json) · [Matched image measurements](../../../logs/pre_editor/gameplay-g2/compare03/comparison.json) · [Free View measurements](../../../logs/pre_editor/gameplay-g2/editor04/timings.json)

1. Launch [Open-GEngine-Showcase.cmd](../../../Open-GEngine-Showcase.cmd) from the worktree, or start **GEngineEditor** in Visual Studio 2022 **Release x64** with `--project "C:\dev\GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject"`. Keep other GPU workloads closed. The launcher checks for 7,300 MiB free on this machine.
2. Start in [Untitled Sandbox](../../../logs/pre_editor/gameplay-g2/editor03/sandbox.png). Open the **Showcase** folder of the Content Browser. Double-click the [Sponza Night Gameplay tile](../../../logs/pre_editor/gameplay-g2/editor03/scene-select.png). Use its name or tooltip to identify it. A browser thumbnail can predate the lighting change. Allow time for Full textures and shader loading.
3. Select a saved camera in the Hierarchy. Maximize Scene View and use **Free View → Pilot Camera**. Esc returns to free navigation. Keep the six saved poses unchanged for comparison. Right mouse and W provide the free-camera check. The [start](../../../logs/pre_editor/gameplay-g2/editor04/free-start.png) and [end](../../../logs/pre_editor/gameplay-g2/editor04/forward-end.png) images show the measured route.
4. For matching performance use a fixed native 1920 × 1080 render, Full textures, 16× anisotropy, High shadows and 4× MSAA. Set VSync off and FPS limit off for timing. Keep the authored cameras at AgX +1.43 EV. The session restored your preferences, so the next startup can have a different display limit.
5. In normal Edit mode search for `27`. The [votive parent](../../../logs/pre_editor/gameplay-g2/editor03/votive.png) and [Point child](../../../logs/pre_editor/gameplay-g2/editor03/point27.png) are separately selectable. The inspector shows the original 2.25 m range, Quadratic curve and 10.62% fade start. The ordinary Cast Shadow toggle is off for the paired Point. Stationary architectural visibility comes from GERV0004.

![Final Moon Court in the ordinary Release Editor](../../../logs/pre_editor/gameplay-g2/editor03/court.png)

### Packed signal and support

The [final decode](../../../logs/pre_editor/gameplay-g2/decode02/signal.json) read the installed payload identities, replayed the checked geometry and decoded 542,492 signed receivers. The address mix was 12,094 direct, 223,595 primary cells, 304,937 panel interpolations and 1,866 contact cells. All positive taps had valid indices and normalized nonnegative weights. Across the 441,741 visible camera samples no propagated pre-filter dispersion proxy stayed over 0.15. The targeted lantern and mount sets went from 11 and 2 to zero in the last refinement. This check cannot detect every possible blocker at arbitrary subpixel positions.

| [Encoded population](../../../logs/pre_editor/gameplay-g2/package02/package.json) | Normal luminance MAE | Peak error | Angular RGB RMS |
| --- | ---: | ---: | ---: |
| Base | 0.00000381 | 0.000532 | 0.003674 |
| Panels and facets | 0.00005579 | 0.002537 | 0.000702 |
| Primary regions | 0.00002324 | 0.008238 | 0.000524 |
| Contact regions | 0.00002616 | 0.003258 | 0.000525 |

These are packing errors against the corresponding full coefficient estimates. The [two-way replay of the final stores](../../../logs/pre_editor/gameplay-g2/decode02/zeros.json) found no zero reference signal lifted above 0.00001 and no positive reference above that threshold packed to zero. In total, 15,211 very small positive estimates rounded to zero. The largest such loss was 0.000000361. The [local replay](../../../logs/pre_editor/gameplay-g2/decode02/local.json) puts the lantern plaster at 0.03149 with adjacent values 0.03076 and 0.02769. At window (1580, 738) the 3 × 3 display-luma mean fell from 151.11 to 126.71. The bright triangle visible in the [prior window](../../../logs/pre_editor/gameplay-g2/editor02/hanging.png) is gone in the [final window](../../../logs/pre_editor/gameplay-g2/editor03/hanging.png).

The velvet checks project front and reverse signals at the respective geometric normals. Every pair differed in linear RGB by more than 0.000001. The reverse set includes surfaces reached directly by the review rays and explicit opposing queries.

| Velvet | Pairs | Reverse visible | Front median | Reverse median |
| --- | ---: | ---: | ---: | ---: |
| Red | 40,541 | 21,075 | 0.007294 | 0.016161 |
| Green | 2,400 | 270 | 0.023476 | 0.002922 |
| Blue | 26,332 | 4,264 | 0.015215 | 0.000760 |

### Matched visual comparisons

Use keys **1–6** in the [gallery](STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G2_COMPARE.html). Choose G1 or Cycles and drag the divider. The two detail buttons for each view enlarge both sources at the same position. The links below also open the original windows and display-transformed controls.

The [comparison](../../../tools/sponza_gameplay/g2/compare.py) checks pose, projection, vertical shift, exposure and scene-linear input hashes. The two G1 full-rig Cycles controls are 1920 × 1080. The four [additional offline controls](../../../logs/pre_editor/gameplay-g2/controls01/cost.json) are 960 × 540 to limit storage and time. All six use CPU Cycles, 96 samples per pixel, seed 31397, no texture limit and the same 10/6/5 depth settings. The offline transform is AgX Base at +1.43 EV. The sampled difference from the runtime lookup stayed below 0.0035 display levels. All Editor captures are from 2560 × 1360 windows with the native image fitted to 2176 × 1224 at (192, 91). The comparison bins each image to 240 × 135 and excludes the top 28 rows and one bin at each other edge. That leaves 25,228 bins per view. This intentionally reduces sensitivity to the toolbar and unequal sample resolutions.

| Camera and final window | [G1](STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G1_REVIEW.md) luma MAE | G2 luma MAE | G2 p95 absolute error | Offline mean | G2 mean |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Moon Court](../../../logs/pre_editor/gameplay-g2/editor03/court.png) | [5.92](../../../logs/pre_editor/gameplay-g1/finalEditor/court.png) | 3.27 | 12.48 | [43.88](../../../logs/pre_editor/gameplay-g2/compare01/court-control.png) | 43.66 |
| [Silk Arcade](../../../logs/pre_editor/gameplay-g2/editor03/silk.png) | [4.95](../../../logs/pre_editor/gameplay-g1/finalEditor/silk.png) | 3.45 | 13.33 | [37.50](../../../logs/pre_editor/gameplay-g2/compare01/silk-control.png) | 35.20 |
| [Lion relief](../../../logs/pre_editor/gameplay-g2/editor03/lion.png) | [3.96](../../../logs/pre_editor/gameplay-g1/finalEditor/lion.png) | 2.47 | 6.39 | [52.91](../../../logs/pre_editor/gameplay-g2/compare01/lion-control.png) | 53.29 |
| [Floor lanterns](../../../logs/pre_editor/gameplay-g2/editor03/floor.png) | [5.32](../../../logs/pre_editor/gameplay-g1/finalEditor/floor.png) | 3.60 | 10.04 | [49.01](../../../logs/pre_editor/gameplay-g2/compare01/floor-control.png) | 49.53 |
| [Hanging lanterns](../../../logs/pre_editor/gameplay-g2/editor03/hanging.png) | [6.50](../../../logs/pre_editor/gameplay-g1/finalEditor/hanging.png) | 2.65 | 5.62 | [117.84](../../../logs/pre_editor/gameplay-g2/compare01/hanging-control.png) | 116.00 |
| [Grazing paving](../../../logs/pre_editor/gameplay-g2/editor03/grazing.png) | [4.91](../../../logs/pre_editor/gameplay-g1/finalEditor/grazing.png) | 3.94 | 12.76 | [47.13](../../../logs/pre_editor/gameplay-g2/compare01/grazing-control.png) | 45.59 |

### What changed in the images

Values below use Rec. 709 luma weights after display transfer, on a 0–255 scale. The [region masks](../../../tools/sponza_gameplay/g2/compare.py) use actual ray hits and material IDs. One bin can contain more than one type of surface, so the groups overlap.

- **Deep shadows** improved without changing exposure, ambient color or roughness. In the darkest tenth of Moon Court as selected by Cycles, mean luma went from 8.46 to 2.47 against 2.22. Silk Arcade went from 8.57 to 4.03 against 3.92. The dark rectangular paving stone across the moonlit strip also appears in the control. The deepest part of the Lion relief is slightly dark, averaging 16.68 against 19.40.
- **Upper arches and lion** improved. Upper vault MAE went from 6.59 to 2.09 in Moon Court, 6.09 to 2.21 in Silk Arcade and 4.19 to 1.19 in Hanging lanterns. The carved lion in the close view went from 4.26 to 2.13.
- **Folds and two-sided velvet** improved. Front and reverse MAE in Moon Court went from 6.24 and 6.40 to 1.67 and 1.78. In Silk Arcade they went from 4.16 and 4.84 to 1.38 and 1.48. These are rendered comparisons including the existing sheen and thin-sheet response. They cannot isolate a physical transmission coefficient.
- **Lantern contacts** improved most in the close floor view. The 2,161 floor bins within 0.45 m horizontally of a votive went from 4.28 to 3.29. In Moon Court the change was 9.02 to 8.69. The smaller 47-bin Silk Arcade contact set changed from 6.71 to 6.76.
- **Paving and fixtures** remain mixed. Grazing paving's floor subset barely changed, from 4.55 to 4.54. The Moon Court floor changed from 7.24 to 7.49, and Silk Arcade from 8.65 to 10.51. Hanging fixture bins still show MAE 18.03 and p95 73.77, with saturated panes and differences around the opaque frame. I left the approved pane emission, bronze and paving response intact.

The [registered U-F locations](../../../logs/pre_editor/gameplay-g2/compare03/comparison.json) give an additional local check. The screen columns are 3 × 3-bin means. The last column is the mean linear indirect signal at four geometric samples. It uses different units.

| Native point | Receiver | G1 | G2 | Cycles | Packed E/π luma |
| --- | --- | ---: | ---: | ---: | ---: |
| Silk (1540, 910) | Door frame | 22.73 | 18.72 | 18.22 | 0.01708 |
| Silk (1348, 878) | Door frame | 30.18 | 18.94 | 20.36 | 0.01372 |
| Silk (1044, 26) | Plaster behind toolbar | — | — | — | 0.03157 |
| Silk (1044, 111) | Plaster | 168.14 | 170.33 | 170.78 | 0.03541 |
| Court (825, 833) | Paving | 39.64 | 38.30 | 36.24 | 0.02726 |
| Court (904, 135) | Ordered dirt decal | 27.66 | 17.24 | 14.15 | 0.00752 |

### Reflection evidence and G3

The G1 local specular capture and exterior reflection visibility remain active. The local capture excludes the powered panes. G2 adds no emitter replica, second diffuse provider, new reflection pass, dynamic GI or runtime OptiX. The result keeps the existing moving highlights but cannot reproduce the full reflected octagonal outline, frame or emitting area.

I investigated the largest paving discrepancy with one [256-sample, full-scene crop](../../../logs/pre_editor/gameplay-g2/arcade01/crop.json) in Silk Arcade running from (1120, 880) to (1280, 1000), upper limits exclusive. All [520 checked floor hits](../../../logs/pre_editor/gameplay-g2/arcade01/packed.json) used connected panels and 197 distinct positive taps. Their Z range was 4.69–5.74 m, outside the local specular box ending at 3.45 m. The [final replay](../../../logs/pre_editor/gameplay-g2/decode02/local.json) confirms all those taps were unchanged. The final 182 × 136 window crop also matched the earlier measured one byte for byte.

The packed normal response averaged 0.03957 against **0.03914** in the Cycles diffuse-indirect pass before multiplication by albedo. After material weighting, the [pass breakdown](../../../logs/pre_editor/gameplay-g2/arcade01/measurement.json) attributes **68.08%** of total linear luma in this crop to glossy indirect light. Full display luma was 44.82 in the crop and 45.47 in the original control. Diffuse plus direct gloss gave 18.82. The Editor produced 24.50 in G1 and 20.15 in G2. This identifies a substantial missing reflected contribution in this area. It does not attribute the entire difference to the lanterns.

G3 should address view-dependent reflected fixture silhouettes, the warm off-probe response, masking at contacts and energy ownership relative to the existing capture and direct specular terms. Check motion, returned poses, grazing angles and the GPU reserve again before accepting any change. No G3 work has started.

## Performance and stability

The [ordinary Editor session](../../../logs/pre_editor/gameplay-g2/audit03/editor03.json) ran on the 8,192 MiB RTX 3070 Laptop GPU with driver 610.88. It started in Untitled Sandbox, presented 176 entities, bound all 436 static draws and returned to [Sandbox](../../../logs/pre_editor/gameplay-g2/editor03/empty.png) before a clean exit. The [launch record](../../../logs/pre_editor/gameplay-g2/editor03/plan.json) shows the stock executable, project path and timing outputs. No alternate host or render path was used. The module samples showed no OptiX or CUDA runtime. Profile and log checks found no warning, error or critical entry.

At first presentation the Editor charged 6,195,303,585 GPU bytes, including 4,675,250,789 for textures and 335,544,320 for shadows. Its managed peak was 6,222,976,261 bytes. The [board trace](../../../logs/pre_editor/gameplay-g2/editor03/gpu.csv) measured 6,321 MiB used at peak, at least **1,697 MiB free** and up to 87 °C. Device readings include non-engine allocations. This clears the 1,260 MiB study guard by 437 MiB. The [legacy and field charge](../../../logs/pre_editor/gameplay-g2/gltest03/charges.csv) is already included in the managed totals. The Editor reported zero allocation refusals, 174,193,028 bytes after returning to Sandbox, then zero live managed bytes at exit.

The [load measurement](../../../logs/pre_editor/gameplay-g2/audit03/editor03.json) was 26.41 s click to response for this run. The earlier [optimized run](../../../logs/pre_editor/gameplay-g2/audit02/editor02.json) took 60.12 s. Caches and the initial loading path matter. Loading, screenshots, UI transitions and shader preparation are separate from the steady frame intervals. The isolated replacement test applies only to that memory budget. At the observed low of 1,697 MiB, another full 508,346,372-byte companion plus 2 MiB of transfer would leave about 1,210 MiB. The installation was performed with the Editor closed. Use Sandbox retirement or close the Editor before replacing large resources.

The [presentation clocks](../../../logs/pre_editor/gameplay-g2/editor03/timings.json) use differences between consecutive CPU frame starts with completed presents, aligned to QPC input windows. GPU columns sum timed passes for those frames and exclude the Editor UI and presentation. The six saved views were piloted at the authored poses. Their movement windows used a right-mouse look and return. All figures are at 1920 × 1080, Full, 16× AF, High shadows, 4× MSAA, swap interval zero and no cap.

| Window | Intervals | FPS | Mean ms | p95 ms | p99 ms | Worst ms | GPU ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Moon Court still | 156 | 39.16 | 25.53 | 26.92 | 27.46 | 27.79 | 25.30 |
| Moon Court turn | 157 | 39.45 | 25.35 | 26.49 | 27.22 | 27.80 | 25.09 |
| Silk Arcade still | 199 | 49.76 | 20.10 | 21.48 | 22.24 | 22.64 | 19.84 |
| Silk Arcade turn | 203 | 51.05 | 19.59 | 20.71 | 21.45 | 22.14 | 19.33 |
| Lion relief | 230 | 57.68 | 17.34 | 19.17 | 20.19 | 20.49 | 17.09 |
| Floor lanterns | 252 | 63.01 | 15.87 | 16.90 | 17.59 | 17.78 | 15.61 |
| Hanging lanterns | 291 | 72.65 | 13.76 | 15.00 | 15.46 | 16.11 | 13.50 |
| Grazing paving | 177 | 44.57 | 22.44 | 23.84 | 24.25 | 24.37 | 22.18 |

The table covers **1,665 intervals** at the six piloted views. Each frame had GPU query results. The longest CPU interval was 27.8023 ms. All stayed below 33.33 ms. Opaque draws dominate, at 24.02 ms in stationary Moon Court. The [G1 preview](../../../logs/pre_editor/gameplay-g1/finalEditor/timings.json) measured 51.48 FPS there and 75.50 in Silk Arcade. The complete field costs performance. Floor and Hanging lanterns reached the preferred 60 FPS on average. Only Hanging lanterns stayed within 16.67 ms throughout its window.

**Free View measurement correction.** The raw `editor03` report additionally contains 156 still intervals and 156 intervals labelled `travel-moving`. Input events alone could not demonstrate travel. Start and end images matched exactly and submitted surface counts were constant. I excluded that movement result and the analogous provisional free-flight claims. The raw records remain unchanged. The corrected measurement uses the same executable, project, resources and viewport in one focused session.

### Verified Free View

The [second flight](../../../logs/pre_editor/gameplay-g2/editor04/forward.json) began with an actual right-button drag. I used 180 mouse movements and three W presses over five seconds to approach the lion and cloth, then held the new pose and looked around. Compare the [starting view](../../../logs/pre_editor/gameplay-g2/editor04/free-start.png) with the [end of the route](../../../logs/pre_editor/gameplay-g2/editor04/forward-end.png). Mean absolute channel change in the central image was 43.52 levels.

| [Free View window](../../../logs/pre_editor/gameplay-g2/editor04/timings.json) | Intervals | FPS | Mean ms | p95 ms | p99 ms | Worst ms | GPU ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Starting pose | 159 | 39.87 | 25.08 | 26.33 | 26.67 | 26.99 | 24.84 |
| Forward and look | 239 | 47.88 | 20.89 | 25.25 | 25.99 | 26.97 | 20.60 |
| At the arch | 225 | 56.61 | 17.67 | 18.74 | 19.22 | 19.42 | 17.40 |
| Turn at the arch | 227 | 56.74 | 17.62 | 18.87 | 19.28 | 19.54 | 17.37 |

The [frame cross-check](../../../logs/pre_editor/gameplay-g2/audit04/flight.json) used the whole-session pass counters. A first attempt to use the scene-local trace found no matching timestamps after switching scenes. Frame IDs from the continuous Editor clock match all 850 intervals. Opaque submissions changed from 470 items in 234 draws to 176 in 91, with 49 distinct combinations and five directional-shadow updates during travel. The arch turn reached 164 items in 83 draws. Each stationary window had a single combination. During this session the visible Point count changed from 24 to 15. Across both final runs, all 34 reported Point remaps matched every visible source against the 29 stored records.

**All 2,515 reported intervals completed within 33.33 ms**, with all timed GPU results present. This meets the 30 FPS target in these focused windows. It does not establish sustained 60 FPS, arbitrary-view rates or load-time pacing. The Free View session took 25.66 s to present Gameplay, with 1,717 MiB minimum free on the board.

### Reflection stability

During the [Floor lanterns camera turn](../../../logs/pre_editor/gameplay-g2/editor03/glint.json) I tracked a bright band in the bottom 90 rows of a 700 × 174 paving region. Its weighted horizontal center moved from 1,276.67 to 1,229.79 pixels and back to 1,279.41. Equal and opposite mouse inputs did not reproduce the exact initial pose. The two samples at each of three held poses matched byte for byte. At [saved camera recall](../../../logs/pre_editor/gameplay-g2/editor03/recall.png), the reflection and the inspected 2,174 × 1,124 image region matched the original frame exactly. This supports stable highlights over the short test. The missing fixture outline and off-probe energy remain visible limitations.

## Compatibility and retirement

I used the final Release build for each check. The [scene sequence](../../../logs/pre_editor/gameplay-g2/audit04/flight.json) returned to Untitled Sandbox between Gameplay, Day Cinematic and Bistro Day. Each Sandbox presentation returned to 174,193,028 managed bytes. All scenes reported zero refusals. The Editor exited cleanly with zero managed bytes, and the [original five preferences](../../../logs/pre_editor/gameplay-g2/editor04-profile/restored.json) matched their preflight hashes.

| Scene | Check | Static draws | GELM GPU bytes | GEHF GPU bytes | Managed bytes at presentation | Minimum free MiB |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| [Sponza Day Cinematic](../../../logs/pre_editor/gameplay-g2/editor04/compat.png) | Editor, GELM0005 | 415 | 195,234,416 | 445,268,900 | 6,090,180,581 | 1,815 |
| [Bistro Day](../../../logs/pre_editor/gameplay-g2/editor04/bistroday.png) | Editor, GELM0003 | 322 | 18,456,944 | 419,045,136 | 5,281,860,774 | 2,518 |
| [Bistro Night](../../../logs/pre_editor/gameplay-g2/bistro01/console.log) | Isolated GL pair, GELM0005 | 1,591 | 89,509,000 | 2,073,651,532 | Pair only, 2,163,160,532 | 5,896 |

I compared both daytime images with the earlier G2 build, before the Point specialization. All 1,022,400 central RGB pixels matched for [Day Cinematic](../../../logs/pre_editor/gameplay-g2/editor01/compat.png). In [Bistro Day](../../../logs/pre_editor/gameplay-g2/editor01/bistroday.png) the only difference was a 110 × 45 area covered by a “Hide geometry” hierarchy tooltip in the final window.

**Bistro Night coverage is limited to the complete lighting pair.** Applying the [earlier switch trace](../../../logs/pre_editor/unified-showcase/normal-editor/switch1/board.csv) of 6,339 MiB over Sandbox to the [observed 7,481 MiB](../../../logs/pre_editor/gameplay-g2/editor04/bday-budget.json) left a projected 1,142 MiB. That misses the 1,260 MiB study guard. I kept the full scene closed. The [Release library check](../../../logs/pre_editor/gameplay-g2/bistro01/job.json) loaded both existing streams, verified 3,119,314 indexed entries, reached 2,164,209,108 managed bytes including transfer, retained valid ownership during release and returned to zero with no refusal. This leaves full Bistro Night rendering and frame time unmeasured here.

## Disk Cleanup

The [file allocation ledger](../../../logs/pre_editor/gameplay-g2/cleanup.json) counts each of 6,685 distinct file identities once, including files that were compressed before retirement. Total measured reductions were **7,105,286,160 bytes**. I charged back 23,138,304 bytes for the placement archive, 815,576 for the provisional pair archive, and the full 187,043,848 bytes for the five restored geometry files before their final lossless compression. Net measured reclamation was **6,894,288,432 bytes (6.42 GiB)**.

| C: measurement | Available bytes | GiB |
| --- | ---: | ---: |
| [Task entry](../../../logs/pre_editor/gameplay-g2/entry.json) | 47,167,504,384 | 43.93 |
| [Cleanup close](../../../logs/pre_editor/gameplay-g2/cleanup.json) | 43,508,711,424 | 40.52 |
| [After the final integrity check](../../../logs/pre_editor/gameplay-g2/post03/integrity.json) | 43,506,745,344 | 40.52 |

Free space fell 3.41 GiB from task entry to cleanup close, including new work and other volume activity. That volume change is separate from the measured reclamation. The [retained G2 directory](../../../logs/pre_editor/gameplay-g2/retained.json) occupies **3.497 GiB** at closeout. Its 1,933 blocks occupy 1,843,908,608 allocated bytes. The two production streams occupy 673,349,632 bytes across two file identities, each linked once into the project. Each stream is counted once. The remaining 1,237,385,144 bytes include placement, measurements, diagnostics and recovery data.

- Reclaimed completed receiver intermediates, redundant topology and query data, the zero-coefficient GL allocation test, private compiler cache, OSL objects, disposable Cycles tables and final render scratch. Removed one verified regenerable Editor IntelliSense AutoPCH with the IDE closed.
- Used lossless NTFS compression on selected single-link intermediates, retained blocks, local build data and telemetry after verifying byte identity. I kept all review captures and controls.
- The [placement archive](../../../logs/pre_editor/gameplay-g2/placement-deltas/proof.json) and [provisional streams](../../../logs/pre_editor/gameplay-g2/provisional/index.json) reproduce the 16 earlier G2 placement files and the first G2 pair. I verified the reconstructed bytes after cleanup using [drafts.py](../../../tools/sponza_gameplay/g2/drafts.py) and [pair_archive.py](../../../tools/sponza_gameplay/g2/pair_archive.py) in `verify` mode. Both have a `restore` mode for a fresh output directory. Keep the retained reference spans and final pair with these deltas.
- The [post-cleanup verification](../../../tools/sponza_gameplay/g2/postflight.py) rechecked the 188 installed members, 214 shared inputs, 157 protected paths, 337 current Release files, 337 G1 recovery products, the 186-member G1 archive, original preview and unchanged visibility resource. It also rehashed all 1,783 Day blocks and all 1,933 G2 blocks, including the independent holdouts. It verified the complete 12,355-file Showcase membership, original preferences and neutral Sandbox startup.

The four persistent worktrees remain `C:/dev/GEngine` (`2829cfa`), `C:/dev/GEngine-physics` (`8903028`), `C:/dev/GEngine-pre-editor` (`c964bbc`) and `C:/dev/GEngine-rendering` (`9995074`). No worktree was removed. No salvage was needed (0 bytes). I preserved the earlier uncommitted work, Day Cinematic, both Bistros, Sponza Q6, Night Cinematic, Emerald R4A and their recovery and research data. The external SSD was untouched.

There is about 0.52 GiB above the study entry guard. Future large writes need a fresh capacity check. Never overwrite either hard link to the installed streams in place.

## Owner review

Start with Moon Court and Silk Arcade, then inspect the floor contacts, the hanging lantern plaster and velvet from both sides. Judge the indirect response separately from the remaining reflection limitations. Only G1's visual design has Owner acceptance. G2 is ready for manual review. Stage 3C stays **OPEN AND UNPUBLISHED**. No G3, Night Cinematic production, Emerald R4B, numbered phase, staging, commit, tag, push or publication followed.
