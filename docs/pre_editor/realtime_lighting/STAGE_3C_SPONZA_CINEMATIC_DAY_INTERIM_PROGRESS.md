# Stage 3C LookDev-2B | Day Cinematic interim progress

**25 December 2026, 18:21 UTC. OPEN and UNPUBLISHED.** The initial transport solve finished at 18:20:54 UTC. All 13,620,604 sites have results. The complete lighting package has yet to be assembled, loaded and inspected. The latest pictures below are **live-only diagnostics**. The ordinary Release Editor already builds and the isolated scene exists. Final fidelity, memory residency and 60 FPS remain unproven.

This is a snapshot before the next computation. No process was interrupted for it. [Entry inventory](../../../logs/pre_editor/cinematic-day/entry.json) was recorded at 12:45:33 UTC, 5 h 35 min before this cutoff. Evidence paths below use [the Day work directory](../../../logs/pre_editor/cinematic-day/) as their base unless specified. Some local assets and measurements are outside Git.

## Implementation status

| Requirement | Status | Evidence and outstanding work |
|---|---|---|
| Sponza Day Cinematic scene integration | IN PROGRESS | [Editable project](../../../runtime/DayCinematic/Sponza%20Day%20Cinematic.geproject) opens through Editor code. 415 draws, 130 instances, 123 wrappers, 5,323,634 triangles, 37 visible curtain primitives, open 03 and 07 bays, original fitting, oak backing and all nine cameras. Final static lighting integration remains. |
| Geometry and texture reuse | COMPLETED | 182 NTFS hard links, 2,291,561,767 logical bytes. All 77 original 4096² images retained. [Storage study](../../../logs/pre_editor/cinematic-day/storage01/storage.json) found half precision position drift up to 7.8 mm and UV drift. Kept native precision. |
| Material translation | COMPLETED | 32 bound materials. Opt-in linear gain and ceiling, roughness scale, bias and floor, dielectric masonry, metallic thread and ordered blended dielectric dirt implemented. Final GPU readback remains a verification step. |
| Fabric sheen | COMPLETED | Tinted Charlie and Neubelt real-time approximation, weight 0.27 and roughness 0.55 on velvet. Cloth roughness floor 0.47, thread metal factor 0.78 from blue. Appearance against full lighting still needs inspection. |
| Thin-sheet transmission | IN PROGRESS | 0.17 diffuse mixture shares energy between hemispheres in direct and indirect transport. A correction to the shadow lookup on the far side needs rebuilding and verification. |
| Two-sided normal correction | COMPLETED | Opt-in signed source bitangent and split-frame handling. 15,755,859 signed corners checked, 499 deviations above 0.01, 388 invalid and 218 reversed cases identified. No global normal convention change. |
| Directional sunlight and Contact Hardening | COMPLETED | One finite sun, High stable cascades and Contact Hardening in the live run. [White receiver calibration](../../../logs/pre_editor/cinematic-day/units01/units.json) used four 512-sample cases, maximum ratio error 4.69e-6. Half-angle tangent 0.0047124237. |
| Compact directional lightmap | IN PROGRESS | Initial transport complete. Nine outliers isolated for additional sampling and controls. GELM v5 encoding, packaging, binding and runtime verification remain. |
| GEHF angular and contact refinement | IN PROGRESS | Day layout 3 support and samples computed. First panel encode complete. Final packing and visibility-aware lookup inspection remain. |
| GERV reflection visibility | COMPLETED | [New depth data](../../../logs/pre_editor/cinematic-day/reflection/depth.gerv), 14 × 1024² rays, 412 opaque draws and 5,315,496 triangles. Runtime key and binding check pending. |
| Visibility-first rendering | IN PROGRESS | Existing compatible path retained. Live-only run had no prepass. Need to establish actual eligibility and coverage with the installed field. |
| GPU memory admission | IN PROGRESS | Live footprint admitted, no refusals. [Structure](../../../logs/pre_editor/cinematic-day/allshape2/structure.json) estimates 186.35 + 432.31 + 28 MiB, conservative upload headroom 1,566.99 MiB including double base and GERV plus 2 MiB transfer. Actual peak with full field pending. |
| Ordinary Release x64 Editor compilation | COMPLETED | Three successful builds through release03. [Executable](../../../bin/DayCinematic/Release/GEngineEditor/GEngineEditor.exe) SHA-256 d72621e99ccd45e7a88ed9b5f1858cfd235dcf6706f760c1d343229f8a68d0d4. Rebuild and shader staging due after the latest correction and shifted camera thumbnail change. |

The live scene identity was 5d6e962f1a164b045c3a08bd84da632ff8bf58fd1a0e604acf64d2ce74fac1a3. See [conversion and transport sources](../../../tools/cinematic_day/), [shader](../../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag) and [Editor source](../../../GEngineEditor/src/). The selected recipe remains normalized (0.684, 1, 0.153) toward the sun, diameter 0.54°, (1, 0.758, 0.488) × 26.4 and sky (0.417, 0.632, 1) × 7 under the reference convention, AgX Base +1.142 EV, zero powered locals. No change to the approved target or quality settings.

## Lighting generation

The OptiX Day diffuse transport solver traces the complete admitted scene for the connected directional field, its smaller support regions and fallback surface centroids. Each initial site received 2,048 paths. Results are directional transport coefficients, still awaiting conversion to the runtime format. No old field or Night Q6 data was used.

| Completed work | Sites completed / planned | Blocks complete / planned | Process seconds |
|---|---:|---:|---:|
| [Panels](../../../logs/pre_editor/cinematic-day/planehf/result.json), plane001–002 | 1,627,980 / 1,627,980 | 199 / 199 | 1,951.83 |
| [Regions](../../../logs/pre_editor/cinematic-day/cellhf/result.json), cell001–007 | 10,612,170 / 10,612,170 | 1,296 / 1,296 | 12,395.32 |
| [Centroids](../../../logs/pre_editor/cinematic-day/basehf/result.json), base001 | 1,380,454 / 1,380,454 | 169 / 169 | 1,635.55 |
| Total | 13,620,604 / 13,620,604 | 1,664 / 1,664 | 15,982.70 |

27,894,996,992 initial paths, 852.21 sites/s including process startup. The ten production processes occupied 4 h 26 min 23 s over a 4 h 29 min 33 s window from 13:51:21 to 18:20:54. No production restart, no repeated initial batches. The first 32,768 sites count once. Each job retains timing.csv, done.json and hashed float blocks, 30 floats per site. Recovery can reuse verified contiguous blocks up to the last 8,192-site boundary or completed final tail with matching inputs. See [first timing log](../../../logs/pre_editor/cinematic-day/plane001/timing.csv) and [last timing log](../../../logs/pre_editor/cinematic-day/base001/timing.csv).

At cutoff no solver remains running. [Existing variance plan](../../../logs/pre_editor/cinematic-day/variance01/plan.json) isolated three panel, five region and one centroid outliers under the [sampling rules](../static_lighting_visibility/SAMPLING.md). The remaining targeted computation is 3,575 extra equal-weight training units and 12,864 independent controls, all 2,048 paths each. Zero of these 16,439 units completed at cutoff. 33,667,072 paths would take about 19 seconds at the measured average before overhead. This is an estimate, with no measured completion time yet. No complete second solve is planned. First panel encode took 26.4 seconds and needs refreshing after supplementation. Final encode, package and runtime checks have no measured duration yet.

## Existing visual evidence

These are native 1920 × 1080 viewport captures with 4× MSAA, 16× anisotropy and High shadows from the ordinary Release Editor rendering code through the [capture host](../../../tools/cinematic_day/observe.py). They precede the latest source correction. They show live lighting with unoccluded environment diffuse. They do not show the solved field, and are separate from an uninstrumented executable launch. Click either image to inspect the original.

| View | Actual GEngine live only | Approved offline Day |
|---|---|---|
| Upper Gallery | [![Upper Gallery live](../../../logs/pre_editor/cinematic-day/baseline/Upper%20Gallery.png)](../../../logs/pre_editor/cinematic-day/baseline/Upper%20Gallery.png) | [![Upper Gallery reference](../../../logs/pre_editor/sponza-cinematic/jobs/native-day/Upper%20Gallery.png)](../../../logs/pre_editor/sponza-cinematic/jobs/native-day/Upper%20Gallery.png) |
| Fountain | [![Fountain live](../../../logs/pre_editor/cinematic-day/baseline/Fountain.png)](../../../logs/pre_editor/cinematic-day/baseline/Fountain.png) | [![Fountain reference](../../../logs/pre_editor/sponza-cinematic/jobs/native-day/PhysCamera003.png)](../../../logs/pre_editor/sponza-cinematic/jobs/native-day/PhysCamera003.png) |
| Sun Court | [![Sun Court live](../../../logs/pre_editor/cinematic-day/baseline/Sun%20Court.png)](../../../logs/pre_editor/cinematic-day/baseline/Sun%20Court.png) | [![Sun Court reference](../../../logs/pre_editor/sponza-cinematic/jobs/native-day/Moon%20Court.png)](../../../logs/pre_editor/sponza-cinematic/jobs/native-day/Moon%20Court.png) |

Framing and architecture correspond. Upper Gallery has the sun footprint, pale columns and washed curtains with weak side shadows. Fountain loses lion relief, floor contacts, fold depth and warm/cool separation. Sun Court shows bright foreground piers and flat left cloth around the sun patch. Full lighting is needed to judge contacts, thin edges, penumbrae, sheen, embroidery, transmission and reflection. No new render was launched for this report.

## Performance and resources

[Diagnostic results](../../../logs/pre_editor/cinematic-day/baseline/results.json) on RTX 3070 Laptop 8 GiB, driver 610.88, 4096 High shadows, five layers, uncapped, VSync off. Each row has 35 QPC intervals across 36 frames. Motion sampled local X from −0.14 to +0.14 m. P99 is the maximum for these short samples. GPU columns are mean milliseconds from [pass queries](../../../logs/pre_editor/cinematic-day/live03/passes-1.csv). No separate steady shadow timing was available. Masked, sky and debug cost about 0.001 ms each.

| View | FPS | Mean ms | p50 | p95 | p99 | Opaque | Blended | Picking | Resolve |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Upper still | 55.10 | 18.15 | 18.07 | 19.22 | 19.22 | 17.112 | 0.722 | — | 0.183 |
| Upper moving | 52.30 | 19.12 | 18.91 | 20.30 | 20.88 | 17.065 | 0.732 | 1.065 | 0.184 |
| Fountain still | 84.96 | 11.77 | 11.74 | 12.51 | 12.65 | 11.022 | 0.458 | — | 0.186 |
| Fountain moving | 80.43 | 12.43 | 12.68 | 13.19 | 13.26 | 11.025 | 0.459 | 0.645 | 0.190 |
| Sun Court still | 63.85 | 15.66 | 15.84 | 17.64 | 17.91 | 14.888 | 0.501 | — | 0.192 |
| Sun Court moving | 60.57 | 16.51 | 16.65 | 17.43 | 18.53 | 14.910 | 0.500 | 0.813 | 0.191 |

**Upper Gallery misses 60 FPS already.** Opaque shading dominates. Full-lighting frame times remain unmeasured. [GPU allocations](../../../logs/pre_editor/cinematic-day/live03/gpu-memory.csv) peaked at 5,426,542,017 managed bytes with zero refusals. The simultaneous charges in bytes at that peak were 4,675,250,789 textures, 231,986,376 meshes, 335,544,320 shadows, 176,404,720 viewport, 130,492 submission, 2,621,440 transfer and 4,603,880 environment. [Board telemetry](../../../logs/pre_editor/cinematic-day/live03/gpu.csv) reached 5,588 MiB used and 2,430 MiB minimum free, 71°C and 89.92 W. [System minimums](../../../logs/pre_editor/cinematic-day/live03/room.csv) were 5,885,145,088 bytes available physical and 23,975,481,344 commit headroom.

Solver minima were 2,138 MiB GPU free, 1,364,439,040 physical and 16,372,113,408 commit bytes. Near 18:21 the board had 7,811 MiB free and 207 MiB used, physical available 7,891,685,376 bytes. [Last gather](../../../logs/pre_editor/cinematic-day/basehf/cost.json) recorded minimum 31,272,472,576 bytes commit headroom. No GPU admission failure. Keep the 1,024 MiB reserve, stricter 1,260 MiB running guard and job-specific admission checks.

## Time accounting and failed attempts

- From entry through 13:19, source integration, translation, calibration, first Editor builds, diagnostic capture and scene checks overlapped. Release01–03 took 186.10, 130.89 and 85.49 seconds. Observer builds took 51.14 and 49.92 seconds. [Release log](../../../logs/pre_editor/cinematic-day/release03.log).
- First conversion stopped after 14.97 s on unreferenced split vertices. The second took 31.05 s and retained all 14,103 original unused vertices explicitly. The first live load stopped in 2.36 s at the existing IBL limit of 8. The intermediate run took 69.02 s. The calibrated unit-white source with linear RGB gain and sky and IBL strength 7 took 42.39 s. [Scene log](../../../logs/pre_editor/cinematic-day/live03/scene.log). These are process durations, including startup and loading.
- From 13:19 through 13:51, work covered scene extraction, connected support, storage, visibility, resource admission and solver preparation. The transport pilot took 30.08 s, unit checks 2.06 s and geometry extraction 9.31 s. An incomplete stencil fragment failed in 18.14 s and was corrected by including its panel base. A blocked centroid lane at 768090 stopped in 3.72 s and a bounded alternative completed in 24.86 s. A working-directory assertion failed in 0.30 s and the corrected structure check took 4.75 s.
- From 13:51 through 18:21 the production solve dominated elapsed time. Implementation, debugging, inspection, recovery tooling and first panel encoding continued during that run. Other guarded nonproduction jobs excluding Editor runs sum to about 1,813 s and overlap wall time. No separate source-authoring stopwatch exists. There is no evidence of a repeated production failure loop.

## Disk Cleanup

C: had 75,418,079,232 bytes free at entry, 61,844,975,616 at 18:20:36 and 61,738,803,200 near 18:21. The interim NTFS allocation scan, taken just before the final blocks and gather, measured **13,151,437,648 exclusive new bytes** (12.25 GiB). Work outputs accounted for 12,380,511,424, project 161,919,536, intermediates 435,676,800, Release outputs 173,124,496, tools 197,200 and comparison folder 8,192. Shared allocations of 2,291,920,896 and 495,854,584 bytes were excluded by file identity. Drive free-space change includes other activity. No cleanup during the solve, zero reclaimed so far. All four persistent worktrees and accepted assets retained. The absolute 20 GiB floor and stricter 40 GiB launch and 35 GiB running guards remain. Scoped cleanup is due at delivery.

## Shortest remaining path

No current solver or storage blocker. Complete only the nine-site check, encode the existing results, package and validate the new field and reflection key, then bind to the isolated project. Rebuild and stage the ordinary Release Editor. Check full residency, diffuse ownership and visibility-first execution. Inspect the three matched views and gather focused stationary and moving measurements. Address demonstrated shading cost without reducing the approved settings. Smoke-check the existing scenes, verify the direct launch, write the integration review and perform scoped safe cleanup. Stop for manual inspection.

No further reference campaign, full transport rerun, denser representation, broad UI automation or whole-solution rebuild is planned. No Night generation, Emerald R4B, publication or later stage work.
