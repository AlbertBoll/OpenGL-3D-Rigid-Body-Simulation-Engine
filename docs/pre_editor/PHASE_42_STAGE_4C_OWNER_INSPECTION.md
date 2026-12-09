# Stage 4C · Spatial diffuse irradiance

**Ordinary Release x64 is ready for Owner inspection.** Local diffuse lighting improved the shaded courtyard paving and vault in Sponza and the near floor in Bistro. The Stage 4C source and installation are isolated so the reviewed Stage 4B candidate remains available for its pending publication decision. [Stage 4B publication findings](PHASE_42_STAGE_4B_PUBLICATION_REVIEW.md) · [Stage 4A reference audit](PHASE_42_STAGE_4A_OWNER_REVIEW.md)

Open **Inspect Sponza.cmd** or **Inspect Bistro.cmd**. In **World Settings → Environment → Local Lighting Probe**, toggle **Local diffuse irradiance** and press **Apply probe**. The specular switch is independent. In Sponza, open **Secondary diffuse sample** and toggle **Use baked irradiance** to inspect the vault separately. The projects retain their original IBL scenes. Bistro also retains its Stage 4B specular-only scene. [Launch Sponza](<../../bin/Release/Stage4C-Inspect/Inspect Sponza.cmd>) · [Launch Bistro](<../../bin/Release/Stage4C-Inspect/Inspect Bistro.cmd>) · [Executable and package identities](../../logs/pre_editor/phase-42/stage-4c/package.json)

## Matched reference views

Mean absolute RGB error uses the Stage 4A rectangles and six-bounce Cycles images on the 0–255 display scale. Sponza uses global specular in both columns. Bistro keeps its Stage 4B box-projected specular enabled in both columns. Direct lights, materials, exposure, shadows, AA and anisotropy retain their authored settings. [Matched regions](stage_4c/diffuse-comparison.png) · [Full region measurements](../../logs/pre_editor/phase-42/stage-4c/view-results.json)

| Region | Local diffuse off | Local diffuse on |
| --- | ---: | ---: |
| Sponza shaded paving | 35.69 | 12.74 |
| Sponza right vault | 7.20 | 5.53 |
| Sponza sunlit paving | 17.14 | 17.15 |
| Sponza full comparison crop | 10.31 | 9.99 |
| Bistro near floor | 37.15 | 9.54 |
| Bistro far left floor | 45.63 | 44.56 |
| Bistro bar bowl | 50.08 | 50.08 |
| Bistro full comparison crop | 20.98 | 18.56 |

In Bistro, setting local specular off and leaving local diffuse on gives **20.80** near-floor error, versus **47.96** with both lobes global. The bowl and ice bucket receive no benefit at these bounds. Sponza’s left column and rear gallery retain their global values. An initial paving volume extended into the adjacent bay and raised full-crop error to **10.49**. Tightening the two bounds preserved both named improvements and lowered full-crop error to **9.99**. [Initial bounds and results](../../logs/pre_editor/phase-42/stage-4c/initial-bounds/view-results.json) · [Stage 4B specular evidence](PHASE_42_STAGE_4B_OWNER_INSPECTION.md)

## Representation and coverage

Sponza uses the existing cosine-convolved **diffuse cubemap** above the paving. A second static **SH9** sample covers the underside of the vault. Within their respective volumes, the cubemap fades from global irradiance and then the more local vault sample fades over that result. Both weights use a smooth 0.38 m edge. The shader uses the unperturbed surface normal to reject a Sponza sample on the reverse side of a surface. Bistro reuses its existing room cubemap and 0.50 m fade. Every source stores or reconstructs scene-linear irradiance divided by π. The authored capture gains are 1.0 in Sponza and 0.16 in Bistro. [Sampling and bake recipe](stage_4c/REPRODUCE.md) · [Source changes](stage_4c/spatial-diffuse.patch)

| Held-out linear RGB error across 162 normals | Cubemap or full cosine integral | SH9 |
| --- | ---: | ---: |
| Sponza paving, 0.28 m from the capture | 0.00311, GPU cubemap | 0.00316 |
| Sponza vault, 0.28 m from the capture | 0.00609, full integral | 0.00607 |
| Bistro room, 0.75 m from the capture | 0.02516, GPU cubemap | 0.02617 |

Substituting the other Sponza sample raised held-out error to **0.0553** at the paving and **0.0580** at the vault. The 256-direction geometry survey measured **8.94%** cosine-weighted sky visibility at the paving capture and **0%** at the vault. The run independently checked panorama orientation against the rendered world-position pass. The compact vault sample adds 108 bytes of RGB coefficients and uses the ordinary local receiver. [Geometry survey](../../logs/pre_editor/phase-42/stage-4c/radiance/coverage.json) · [Held-out measurements](../../logs/pre_editor/phase-42/stage-4c/radiance/representation.json)

On a four-pixel sampling grid, all **13,840** interior points outside the Sponza volumes and all **12,137** outside the Bistro room retained their global-control pixels. For Sponza, the four increasing coverage bands changed by **1.14 / 3.50 / 5.92 / 17.16** codes on average. The saved view supplied no surface samples with both local weights positive. **24** Sponza surface samples with local coverage had an occluded geometric sightline to their contributing capture. Error at those samples rose from **9.17 to 12.06**. This is a measured leakage limitation of the static bounds and surface-facing check. Three sampled Bistro sightlines were occluded. Its room sample and bounds remain static when lights, furnishings or geometry move. [Coverage, interpolation and leakage measurements](../../logs/pre_editor/phase-42/stage-4c/coverage-results.json)

## Controls and cost

At the second camera position, 0.75 m along world X, toggling local diffuse changed 18,905 pixels in Sponza and 19,290 in Bistro within the 253,840-pixel crop. The diffuse-only paving cubemap left the vault at **7.20** error. Enabling its separate SH sample brought that to **5.53**. In the ordinary World Settings panel, switching the secondary sample off, applying and saving persisted the edit. Undo and Save restored the checkbox and its coefficients. This interaction used the original bounds. The subsequent scene edit changed only the two boxes. [Editor interaction](../../logs/pre_editor/phase-42/stage-4c/authoring/result.json) · [Two-pose comparisons](../../logs/pre_editor/phase-42/stage-4c/view-results.json)

The global shader body matches Stage 4B with local probes compiled out. Bistro reproduced the Stage 4B specular-only crop exactly. Sponza’s stale capture showed **Using global lighting** in the Editor. In one process, saving the master switch off changed six of 253,840 pixels by one display code. Two unedited stale frames differed at four pixels by one code. Separate Sponza launches differed at ten pixels in the stale/off comparison and fourteen against Stage 4A. Exact image equality across those launches remains unverified. The first fallback interaction left a draft unapplied. The focused visit verified the saved switch and Undo. [Fallback visit](../../logs/pre_editor/phase-42/stage-4c/fallback-confirm/result.json) · [Verified handoff](../../logs/pre_editor/phase-42/stage-4c/integrity.json)

| Second camera, local diffuse off → on | Median scene GPU ms | P95 scene GPU ms | Complete sampled frames |
| --- | ---: | ---: | ---: |
| Sponza | 7.049 → 7.046 | 7.186 → 7.221 | 522 / 521 |
| Bistro | 2.590 → 2.599 | 2.608 → 2.627 | 405 / 318 |

The measurements use ordinary delayed GPU pass queries at physical 1920 × 1080, 4× MSAA, 16× AF and High shadows. The retained absolute targets are ≥60 FPS, P95 ≤16.67 ms and P99 ≤20 ms. The separate whole-frame relative limits remain 5% average FPS and P95/P99 increases of max(5%, 0.2/0.5 ms) against the immediate and fixed baselines. Full cost and physical temporal qualification remain open. Stage 3E’s parked Bistro exception, the three open absolute stress states, residency and opening tails, dirty-shadow budgets, D0, PERF65-04, OD-11 and Milestone D exit retain their recorded dispositions. [Stage 3E checkpoint](../../pre-editor-checkpoints/phase-42-remediation-stage-3e.json) · [Performance residuals](PERFORMANCE_RESIDUALS.md)

The final ordinary Release engine, Editor core and Editor builds succeeded with zero warnings and errors. The first isolated build resolved nested observation headers from two source directories. Supplying its existing RBS include closure fixed the build. The Owner projects carry both published sky thumbnails and both local HDR thumbnails. The executable SHA-256 is `1accb7d6808240f2d8ff3ca0e7d70afd8e45eba4ca7379fe22cd0d1c60fd516b`. [Release build](../../logs/pre_editor/phase-42/stage-4c/release-closure-GEngineEditor.log) · [Installation](../../bin/Release/Stage4C-Inspect/GEngineEditor/GEngineEditor.exe)

**Owner inspection is pending.** Stage 4D and Phase 43 requalification remain ahead. Animation System + Animation Editor remains the next major campaign after the necessary visual improvements and Phase 43 requalification.
