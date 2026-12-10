# GI-1 · Offline irradiance field | Owner review

**Ready for GI-1 Owner review.** One baker read the three ordinary GEngine Showcase scenes, derived world bounds from their geometry, placed the probes and solved six-bounce transport. All three used the same settings and a 4,096-probe ceiling. Artist probe placements and scene-specific bounds edits were zero. The outputs are standalone offline assets. Runtime and full-scene visual acceptance belong to GI-2 and GI-4. [Stage decisions](SCALABLE_INDIRECT_LIGHTING_STAGES.md) · [Pilot closure](PHASE_42_ROOM_IRRADIANCE_PILOT_CLOSURE.md)

| Native scene | Static triangles | Base → total probes | Full bake | Field file | Peak baker working set |
| --- | ---: | ---: | ---: | ---: | ---: |
| Sponza Atrium | 3,747,018 | 255 → 4,096 | 101.05 s | 722.8 KiB | 6.95 GiB |
| Bistro Exterior | 2,832,120 | 216 → 4,096 | 102.61 s | 721.8 KiB | 5.64 GiB |
| Industrial Warehouse | 436,671 | 126 → 3,978 | 43.31 s | 701.2 KiB | 0.59 GiB |

Each number is one full bake in a fresh Blender 4.5.17 CPU process with 12 threads and the existing filesystem cache. Bake time includes reading the project, placement, tracing, links and distance moments. The separately timed receiver and input checks follow the bake. Working set includes the scene, textures, BVH, Cycles and verification. Field bytes include the hierarchy and neighbour data. The separate input manifests occupy 80.9, 653.8 and 19.9 KiB respectively. GPU residency, frame time and dirty-bake latency await their stages. [Sponza measurements](gi_1/sponza/report.json) · [Bistro measurements](gi_1/bistro/report.json) · [Warehouse measurements](gi_1/warehouse/report.json)

![Top-down projection of the automatic probes in Sponza, Bistro and Industrial Warehouse](gi_1/placement.png)

## Placement and transport

The snapshot follows project asset IDs and content hashes through model nodes, instances, transforms, procedural boxes and planes, material overrides, textures, lights and the lighting environment. Movable bodies and their descendants, and skinned geometry, are excluded from static transport. The three input manifests bind 392, 3,029 and 90 files. All six Sponza cameras, both Bistro views and the Warehouse camera were held out of placement. [Snapshot reader](../../tools/irradiance_bake/snapshot.py) · [Sponza inputs](gi_1/sponza/inputs.json) · [Bistro inputs](gi_1/bistro/inputs.json) · [Warehouse inputs](gi_1/warehouse/inputs.json)

The exercised import path covers glTF/GLB triangle models, UV-mapped project materials, boxes, planes and default punctual-light falloff. Other procedural shapes, project model node edits, installed visuals and custom distance curves require further translation before baking those contributors. The baker reports these unsupported inputs.

A coarse field covers the scene bounds. Trial probes measure directional lighting error and test whether geometry separates them from their parent. Subdivision ranks those errors under a shared budget. A second pass samples both sides of surfaces, including small instanced meshes. It measures the local transport, checks the available probes and adds samples where support is missing or reconstructed irradiance is inaccurate. Relocations stop before the first triangle. Cameras and named acceptance points have no role in these decisions. [Placement and reconstruction](../../tools/irradiance_bake/field.py) · [Visibility and sampling](../../tools/irradiance_bake/geometry.py)

Cycles traces visible sky and reflected or emitted surface radiance. Analytic lights illuminate the scene while remaining invisible to the probe camera. The final bake traces 24 × 12 directions at 16 samples per pixel per probe. It projects scene-linear radiance into the established nine real SH coefficients per RGB channel, with cosine-band factors 1, 2/3 and 1/4. Evaluating at a unit normal yields irradiance divided by π. The baker batches probes using a custom Cycles camera. Independent checks use its built-in panorama camera and direct cosine integration. [Transport implementation](../../tools/irradiance_bake/transport.py) · [Existing GEngine SH convention](stage_4c/bake_irradiance.py) · [Blender custom camera](https://docs.blender.org/manual/en/4.5/render/cycles/osl/camera.html)

## Receiver checks

| Held-out receiver population | Sponza supported | Bistro supported | Warehouse supported |
| --- | ---: | ---: | ---: |
| Camera surface hits | 2,012 / 2,012 | 670 / 672 | 307 / 307 |
| Scene-wide surface points | 492 / 512 | 413 / 512 | 503 / 512 |
| Free-space points | 105 / 108 | 179 / 182 | 186 / 187 |

Across all 5,004 witnesses the exact offline gather accepted 35,344 receiver-to-probe segments. **Zero accepted segments crossed a triangle.** The 137 unsupported witnesses have positions, normals and reasons in the scene reports. Two were in the Bistro terrace camera. Opaque two-sided triangles make connectivity conservative at masked foliage and glass, while Cycles uses material opacity and sidedness for transport. Unseen receivers and sub-cell leaks require the runtime visual checks. [Sponza coverage](gi_1/sponza/report.json) · [Bistro coverage](gi_1/bistro/report.json) · [Warehouse coverage](gi_1/warehouse/report.json)

The table reports the mean of the three scene-linear RGB irradiance/π channels at each surface. The Sponza and Bistro reference column comes from fresh reads of the separately authored, hash-verified daylight Blender files and their 73 and 204 linked images. Rebuilding those same inputs from the GEngine project agreed within 0.00286 mean absolute RGB per checked receiver. Warehouse uses two deterministic camera hits and independent Cycles panoramas from its authored GEngine geometry, 15 lights and materials. Its earlier unit-white-sky study remains a separate experiment. [Independent Blender results](gi_1/matched-blends.json) · [Held-out receiver locations](gi_1/inspection-receivers.json) · [Warehouse measurements](gi_1/warehouse/report.json)

| Receiver | Initial 1,024-probe field | Delivered field | Six-bounce Cycles |
| --- | ---: | ---: | ---: |
| Sponza rear gallery | 0.1411 | 0.0791 | 0.0750 |
| Sponza shaded paving | 0.3744 | 0.3126 | 0.3054 |
| Bistro red awning underside | 0.7164 | 0.0567 | 0.0478 |
| Bistro tabletop | 0.8950 | 0.2868 | 0.3380 |
| Warehouse camera witness 102 | 0.1591 | 0.1320 | 0.1479 |
| Warehouse camera witness 204 | 0.0986 | 0.0718 | 0.1100 |

The initial placement relied on error at cell centres and repaired missing sightlines. A distant, visible sample overlit the awning. The shared revision measures error at surface sides and raises the common capacity to 4,096. Both changes contribute to the comparison. The tabletop remains dark, and both Warehouse readings moved farther from Cycles. Sponza and Bistro exhausted the ceiling with outstanding surface requests. These remain GI-1 review findings. Exact visibility alone cannot guarantee accurate interpolated energy. [Initial bake records](../../logs/pre_editor/phase-42/gi-1/first-placement) · [Final split decisions and outstanding requests](gi_1/bistro/report.json)

The oblique thin-wall fixture lit the two faces red and blue. On four probes the atlas SH evaluation agreed within 0.0034 per channel with independent panoramas. A tangent-facing receiver admitted exactly the two probes on its own side. A black world containing only an analytic sun produced zero baked energy within 0.000001. All three field files round-tripped, with finite half-float coefficients and moments, valid cell addresses and in-range neighbour indices. [Fixture](../../logs/pre_editor/phase-42/gi-1/atlas_check.py) · [Observed results](../../logs/pre_editor/phase-42/gi-1/thin-wall-check.log)

## Assets and replay

Each generation consists of a versioned report, its source manifest and a NumPy archive readable with `allow_pickle=False`. The report binds both files by SHA-256. The archive stores native XYZ positions, level and integer cell coordinates, split parents, placement role, RGB SH9 in binary16, up to eight clear neighbour indices and a 4 × 4 octahedral tile of normalized first and second distance moments. It also stores world origin, cell size, dimensions and distance scale. The offline gather can query the full triangle BVH. GI-2 must qualify the bounded runtime visibility approximation and conservative fallback separately. [Sponza field](gi_1/sponza/irradiance.npz) · [Bistro field](gi_1/bistro/irradiance.npz) · [Warehouse field](gi_1/warehouse/irradiance.npz)

From the worktree root, this PowerShell command reproduces the three bakes into fresh output directories. The optional `--receivers` file is read after placement and transport finish. The baker refuses an occupied destination and removes transient panoramas after use.

```powershell
$blender = 'C:/dev/GEngineAssetLibrary/Dependencies/Blender/blender-4.5.17/blender-4.5.17-windows-x64/blender.exe'
$catalog = 'C:/dev/GEngine-LocalProjects/GEngineShowcase'
$scenes = [ordered]@{
    sponza = 'Sponza/Atrium - Daylight'
    bistro = 'Bistro/Shaded Terrace - Daylight'
    warehouse = 'Environments/Industrial Warehouse'
}
foreach ($site in $scenes.Keys) {
    $scene = Join-Path "$catalog/Assets/Scenes" ($scenes[$site] + '.gescene')
    & $blender -b -noaudio --factory-startup --disable-autoexec -t 12 --python-exit-code 1 `
        -P tools/irradiance_bake/bake.py -- --project "$catalog/GEngine Showcase.geproject" `
        --scene $scene --out "logs/pre_editor/phase-42/gi-1-replay/$site" `
        --receivers docs/pre_editor/gi_1/inspection-receivers.json
    if ($LASTEXITCODE) { throw "Bake failed for $site" }
}
```

The standard Release x64 Editor, protected predecessor installation, pilot source, canonical project and four frozen workload pairs matched their recorded identities after GI-1. The pilot branch and annotated tag were verified on origin at `d567bfaec3339839b6326ca247db116dc1619527`. GI-1 remains local for Owner review. The next authorized decision is the GI-1 disposition. [Publication receipt](../../logs/pre_editor/phase-42/visibility-publication-01/publication-receipt.json) · [Campaign and full-scene visual gates](SCALABLE_INDIRECT_LIGHTING_STAGES.md)
