# Reproducing the Stage 4C inspection

The two launchers beside the ordinary Release installation open separate, editable projects. The original IBL scenes are present in both projects. Bistro also contains the Stage 4B specular-only scene. [Sponza launcher](<../../../bin/Release/Stage4C-Inspect/Inspect Sponza.cmd>) · [Bistro launcher](<../../../bin/Release/Stage4C-Inspect/Inspect Bistro.cmd>)

## Sources and units

The Sponza recipe reuses the Stage 4A camera, meshes, materials, analytic lights and sky rotation. It verifies all 391 source files, then traces the saved camera to the shaded paving and vault. Capture origins sit 0.40 m in front of each surface. The two held-out origins sit 0.12 m from the same surfaces. Each 256 × 128 equirectangular capture uses 32 Cycles samples and five reflection bounces. A camera miss sees the authored lighting sky at 0.36 gain. The position pass checks the panorama directions against actual intersections. The stored paving panorama is scene-linear, with capture gain 1.0. [Capture recipe](capture_sponza.py) · [Reference inputs](../stage_4a/reference-inputs.json.gz)

The second sample stores nine world-space RGB coefficients, 108 bytes of float32 values. Project the measured incident radiance onto orthonormal real spherical harmonics using texel solid angle. Apply cosine-band multipliers 1, 2/3 and 1/4 to store irradiance divided by π. The shader evaluates the coefficients at the material normal, then clamps negative reconstructed irradiance. The room gain applies once. Global sky gain and yaw continue to affect the global contribution. [Projection recipe](bake_irradiance.py) · [Sponza capture and bounds](sponza-irradiance.json)

Bistro retains the Stage 4B Y-up room panorama, bounds, 0.50 m fade, 0.16 calibration and box-projected specular controls. Its Stage 4C scene enables the existing local diffuse cubemap. The independently recorded second Bistro capture 0.75 m away supplies the held-out directional comparison. [Stage 4B report](../PHASE_42_STAGE_4B_OWNER_INSPECTION.md)

## Reconstruction

From the repository root, these commands regenerate the Sponza measurements and independent projects. Use fresh output destinations. The inspection directory already contains the prepared projects. Blender 4.5.17 and the Stage 4A project assets are the inputs for the offline capture. The baked panorama and SH values are included here for rebuilding the projects without a new render. [Sponza panorama](sponza-paving.hdr) · [Project recipe](prepare_showcases.py)

```powershell
$blender = 'C:/dev/GEngineAssetLibrary/Dependencies/Blender/blender-4.5.17/blender-4.5.17-windows-x64/blender.exe'
& $blender -b --python-exit-code 2 --python docs/pre_editor/stage_4c/capture_sponza.py -- sponza runtime/tmp/stage4c-fresh-captures
python -B docs/pre_editor/stage_4c/prepare_showcases.py sponza --destination runtime/tmp/stage4c-fresh-sponza
python -B docs/pre_editor/stage_4c/prepare_showcases.py bistro --destination runtime/tmp/stage4c-fresh-bistro
```

To regenerate the delivered coefficients and RGBE file separately, call the projection recipe's `bake(capture_directory, output_directory)` with an empty output directory. The derived RGBE digest links the secondary sample to its paving capture. Selecting another capture clears that link in the editing draft. Changing geometry or lighting requires a new bake. [Recorded representation errors](../../../logs/pre_editor/phase-42/stage-4c/radiance/representation.json)

The source patch applies to the frozen Stage 4B source. The separate build tree contains the ordinary Release engine, Editor core and Editor projects, the scoped source changes, and the original compiler settings. Only packaging and output locations are private. [Source patch](spatial-diffuse.patch) · [Build recipe](../../../logs/pre_editor/phase-42/stage-4c/private_build.py) · [Package and source identities](../../../logs/pre_editor/phase-42/stage-4c/package.json)
