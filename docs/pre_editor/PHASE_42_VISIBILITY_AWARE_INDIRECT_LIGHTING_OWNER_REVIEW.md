# Visibility-aware indirect lighting pilot

**Pending Owner visual acceptance.** One additional baked diffuse sample per scene darkened Sponza’s rear gallery and Bistro’s red awning fabric. Sponza’s shaded paving and vault retained their daylight readings. Bistro’s tabletop, shop window and street façade also retained theirs. Both target surfaces still read brighter than Cycles. [Sponza comparison](stage_4d/visibility/atrium-comparison.jpg) · [Bistro comparison](stage_4d/visibility/terrace-comparison.jpg)

## Inspect in the standard Editor

Open **GEngine Showcase** in the Visual Studio **Release | x64** GEngineEditor. From Work Lamp, search the Content Browser for **Visibility Pilot**. Open **Atrium - Visibility Pilot**, **Shaded Terrace - Visibility Pilot** or **Cafe Frontage - Visibility Pilot**. Their **Daylight** siblings are the diagnostic controls. The project is `C:\dev\GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject`. [Standard Editor and project instructions](CANONICAL_SHOWCASE_CONSOLIDATION.md)

For an in-place comparison, open **World Settings → Environment → Local Lighting Probe → Room diffuse sample**, toggle **Use baked irradiance**, then choose **Apply probe**. In the ordinary Editor the Sponza gallery measured 62.98 with the sample enabled, 82.33 after switching it off and 62.98 after **Edit → Undo**. The scene file matched its installed hash after the Editor closed. [Enabled](../../logs/pre_editor/phase-42/visibility-pilot/inspection/room-fields.png) · [Applied off](../../logs/pre_editor/phase-42/visibility-pilot/inspection/applied-off.png) · [Undo](../../logs/pre_editor/phase-42/visibility-pilot/inspection/menu-undo.png)

## Matched images

Values are mean display luminance in 0–255 codes. The native Editor rendered at 1920 × 1080 with 4× MSAA. The reference uses the same authored camera, materials, sun and sky in Blender Cycles at 768 × 432, 96 samples and six bounces. Measurements use the Stage 4D registration and 0 EV PBR Neutral display transform. [Measurements, registration and image identities](stage_4d/visibility/measurements.json)

| Surface | GEngine daylight | GEngine pilot | Cycles |
| --- | ---: | ---: | ---: |
| Sponza rear gallery | 82.33 | **62.98** | 12.63 |
| Sponza shaded paving | 86.84 | 86.84 | 24.79 |
| Sponza right vault, preservation patch | 92.34 | 92.34 | 12.47 |
| Bistro red awning fabric, underside | 55.02 | **36.62** | 9.83 |
| Bistro Stage 4D “under awning” patch | 148.66 | **92.33** | 43.66 |
| Bistro tabletop | 21.35 | 21.35 | 20.59 |
| Bistro shop window | 54.37 | 54.37 | 82.59 |

The Sponza paving-to-gallery luminance difference grew from 4.51 to 23.86 codes. Intel’s daylight image reads 90.95 on the paving and 36.55 in the gallery. Bistro’s historical “under awning” rectangle crosses the awning edge and the opposite building. Its separate sky-ray witness hits painted shop trim. The red-fabric row uses a patch on the identified awning mesh in both engine views. ORCA’s terrace camera displaces the fabric at that location. [Daylight review and official images](PHASE_42_STAGE_4D_DAYLIGHT_OWNER_REVIEW.md) · [Bistro surface intersections](../../logs/pre_editor/phase-42/visibility-pilot/bistro-surfaces.json)

Whole-crop RGB mean absolute error against Cycles moved from **63.15 to 62.72** at the atrium and **33.60 to 31.96** at the terrace. The frontage comparison against its retained daylight frame moved from **30.32 to 30.30**. Its street shadows and sun-facing awning patch retained their readings. The shop window still lacks the opposite façade detail. [Final frontage render](../../logs/pre_editor/phase-42/visibility-pilot/frontage-final/field.png) · [Frontage Cycles reference](../../logs/pre_editor/phase-42/daylight/bistro/frontage-cycles.png)

## Choice of architecture

| Option evaluated | Evidence and decision |
| --- | --- |
| Reject a probe when masonry blocks the receiver-to-probe ray | Masonry blocked 56 of 72 sampled gallery sightlines to the original paving capture. Rejecting those contributions alone returned the brighter outdoor sky. Offline quadrature raised mean incident RGB from (0.28, 0.34, 0.40) to (0.74, 0.99, 1.19). Most Bistro fabric witnesses already lay outside the original terrace probe. A ray veto alone missed that defect. |
| Bake sky visibility | At the gallery sample, 0.41% of the cosine-weighted hemisphere saw sky. The awning sample saw 0% in the tested downward-facing lobe, yet Cycles measured scene-linear irradiance divided by π of approximately (0.048, 0.046, 0.049). Light reflected from other surfaces matters in both rooms. Applying the visibility fraction to this captured energy would occlude it twice. |
| Reuse the existing secondary sample | The ordinary Editor trial improved the gallery, but displaced the vault capture and brightened its patch from 92.34 to 116.23. At the terrace, enabling that slot also changed the tabletop from 21.35 to 25.73. The trial scenes and renders are archived. [Trial archive](../../logs/pre_editor/phase-42/visibility-pilot/single-slot-trial.zip) |
| **One independent room sample** | The selected pilot stores nine RGB spherical harmonic coefficients from a 256 × 128, 32-sample Cycles panorama. A smooth world-space box fade and geometric surface-facing test blend this irradiance into the diffuse term. Existing paving, vault and reflection captures keep their bounds and settings. The receiver applies material occlusion once and uses the existing render passes, textures and samplers. |

The Sponza sample covers the rear upper gallery with a 0.38 m fade. Bistro uses a 0.30 m fade under the near awning. Clipping its box at Z = 3.05 m excluded four obstructed trim witnesses across the terrace and frontage cameras. At effective weight above 0.1, the new sample had **0/27** blocked contributions on the atrium grid, **0/55** on the terrace and **0/2** on the frontage. The original and new contributions together still had **74**, **138** and **3** blocked sightlines respectively. These sparse opaque-triangle checks cover static geometry and do not establish visibility everywhere. [Ray comparisons and coverage](../../logs/pre_editor/phase-42/visibility-pilot/alternatives.json) · [Bake recipe](stage_4d/visibility/bake_rooms.py)

## Motion, GPU time and memory

The Sponza camera pan displaced the eye 0.201 m and changed its orientation by 0.69°. In a fresh Cycles render matched to the Editor’s saved pose, reprojected gallery witnesses read **85.49 / 65.88 / 13.10** for daylight, pilot and Cycles. The shaded paving read **85.62 / 85.62 / 24.20**. During the separate yaw sweeps, the largest adjacent change in tracked patch mean luminance was **0.24 codes** in 25 gallery images and **0.36 codes** in 27 fabric images. This covers gross movement. Fine shimmer and physical scanout remain open. [Translated GEngine](../../logs/pre_editor/phase-42/visibility-pilot/atrium-final/translated-field.png) · [Translated Cycles](../../logs/pre_editor/phase-42/visibility-pilot/translated-cycles.png) · [Gallery motion](../../logs/pre_editor/phase-42/visibility-pilot/atrium-final/motion.webp) · [Awning motion](../../logs/pre_editor/phase-42/visibility-pilot/terrace-final/motion.webp)

Each pair below is daylight → pilot on the **same standard Release x64 build**, using completed scene-pass GPU queries on the RTX 3070 Laptop 8 GiB. VRAM is the Editor process’s peak WDDM local residency in that window. Cycles rendered the references on the CPU. [Timing windows, sample counts and memory measurements](stage_4d/visibility/measurements.json)

| View | GPU median, ms | GPU P95, ms | GPU P99, ms | VRAM, MiB |
| --- | ---: | ---: | ---: | ---: |
| Sponza parked | 4.745 → 4.874 | 4.874 → 5.050 | 5.140 → 5.326 | 6458.78 → 6458.78 |
| Sponza moving | 4.577 → 4.744 | 4.836 → 4.994 | 5.062 → 5.251 | 6458.78 → 6458.78 |
| Bistro terrace parked | 3.718 → 3.711 | 3.850 → 3.885 | 4.088 → 4.093 | 5060.91 → 5060.91 |
| Bistro terrace moving | 3.551 → 3.617 | 3.940 → 4.003 | 4.287 → 4.312 | 5060.91 → 5060.91 |

Whole-frame qualification remains open. The four frozen workloads retain the targets of ≥60 average FPS, P95 ≤16.67 ms and P99 ≤20 ms, the predecessor and fixed Stage 3A relative limits, and their existing dispositions. [Controlling roadmap](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md) · [Published exception scope](PHASE_42_STAGE_4D_BISTRO_BOUNDS_CLOSURE.md)

## Preservation and replay

The standard Visual Studio Release Editor target built with zero warnings and errors. The published checkpoint remains `60622cb`. Verification matched the 20 original project and scene files, including all four frozen workload pairs, the two daylight Blender files, the editable daylight archive, the published Editor and its 12 DLLs and 39 shaders. The pilot leaves the shader source outside the local-probe conditional identical to the checkpoint. Three installed pilot scenes differ from their pinned canonical daylight controls only by scene ID and the new diffuse record. Cleanup removed the three superseded trial scenes after archival and the 5.12 GiB disposable Editor profile. [Source, project, build and preservation identities](stage_4d/visibility/delivery.json)

To recreate the three pilot scenes from the installed daylight controls and retained coefficients, run `python -B docs/pre_editor/stage_4d/visibility/prepare.py`. The installer checks the daylight hashes and refuses to overwrite edited pilot scenes. The original daylight archive and restore recipe remain available for replaying the diagnostics. [Pilot installer](stage_4d/visibility/prepare.py) · [Daylight archive and restoration](PHASE_42_STAGE_4D_DAYLIGHT_OWNER_REVIEW.md)
