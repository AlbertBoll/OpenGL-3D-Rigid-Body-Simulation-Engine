# Reproducing the Stage 4A references

The two references reconstruct the authored RenderingShowcase scenes directly in Blender. The recipe reads the same GLB primitives, project material overrides, texture files and HDR panoramas as the published Editor. It runs with factory settings and requires no add-on, downloaded asset or saved Blender preference. Use the retained EXRs to inspect another region or display the passes without rendering again. [Owner review](../PHASE_42_STAGE_4A_OWNER_REVIEW.md) · [Asset identities and camera snapshots](reference-inputs.json.gz)

## Retained evidence

| Camera | Native combined | Native controls | Scene-linear Cycles | Scene and tool record |
| --- | --- | --- | --- | --- |
| Sponza Day | [Editor PNG](../../../logs/pre_editor/phase-42/stage-4a/editor/sponza-editor.png) | [Direct](../../../logs/pre_editor/phase-42/stage-4a/lighting/sponza-direct-editor.png) · [Environment](../../../logs/pre_editor/phase-42/stage-4a/environment-desktop/sponza-environment-editor.png) | [Zero bounces, 11.0 MiB](../../../logs/pre_editor/phase-42/stage-4a/sponza/zero.exr) · [Six bounces, 16.1 MiB](../../../logs/pre_editor/phase-42/stage-4a/sponza/full.exr) | [Recipe and EXR hashes](../../../logs/pre_editor/phase-42/stage-4a/sponza/recipe.json) |
| Bistro Interior | [Editor PNG](../../../logs/pre_editor/phase-42/stage-4a/editor/bistro-editor.png) | [Direct](../../../logs/pre_editor/phase-42/stage-4a/lighting-continuation/bistro-direct-editor.png) · [Environment](../../../logs/pre_editor/phase-42/stage-4a/environment-desktop/bistro-environment-editor.png) | [Zero bounces, 10.3 MiB](../../../logs/pre_editor/phase-42/stage-4a/bistro/zero.exr) · [Six bounces, 14.6 MiB](../../../logs/pre_editor/phase-42/stage-4a/bistro/full.exr) | [Recipe and EXR hashes](../../../logs/pre_editor/phase-42/stage-4a/bistro/recipe.json) |

Each native PNG has a sibling JSON with the executable, scene, descriptor, camera, preferences, draw size and image digest. These raw files live in the worktree’s local evidence directory. The review folder holds the plates, measured regions, scripts and compact input manifest. Original raw file digests identify this audit run. A future Blender run may differ in metadata or floating-point results across builds, CPUs and denoisers. [Measurements and capture identities](measurements.json)

For this handoff, extraction from the four retained EXRs reproduced all eight pass PNGs and fourteen linear luminance arrays exactly. Replay also reproduced the three comparison PNGs and the measurements JSON byte for byte. The EXR digests matched their render records, and the six installed receiver, sky and environment-processing shaders checked against the published Stage 3E checkpoint. The private capture profiles’ reproducible texture caches were released after verification. [Replay result](../../../logs/pre_editor/phase-42/stage-4a/raw-replay/result.json) · [Published shader identities](../../../pre-editor-checkpoints/phase-42-remediation-stage-3e.json)

## How the images were made

1. Use Blender **4.5.17 LTS**, build `2f5ec98689b8`. The scene keeps the Editor's metre units, Y-up world, hierarchical transforms, primary camera quaternion, perspective fit, clipping and material assignments. The importer checks every input against the manifest. Both the retained project copy and the canonical RenderingShowcase assets resolve all listed paths and hashes.
2. Preserve the project’s UV orientation, authored tangent handedness, green-channel convention, normal strength, material factors, opacity/masking, sidedness and emission. The Cycles approximation uses Principled BSDF with IOR 1.5 for dielectric F0 of 0.04. A zero-angle sun represents the authored directionals. A zero-radius point uses power `4π × 80 × authored intensity`, Cycles' linear light falloff and the native smooth cutoff between half range and range. Preserve each caster flag. The tables compare surfaces away from point-source singularities. [Material and light translation](cycles_reference.py) · [Published light attenuation](../../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag#L697)
3. Sample the project’s linear Radiance HDRI using its Y-up lat-long orientation and yaw. Use the authored IBL gain on surface rays, the independent sky gain on visible camera rays, and the separate camera background when sky is hidden. The native IBL receiver convolves irradiance and specular mips. Cycles samples the HDRI through scene visibility. Both retain the prescribed analytic rig. [Native panorama projection](../../../GEngine/include/GEngine/Assets/Shaders/environment_cube.frag#L43) · [Native sky](../../../GEngine/include/GEngine/Assets/Shaders/skybox_environment.frag)
4. Render **768 × 432**, ten CPU threads, seed 42, adaptive sampling off, no light clamping and up to 16 transparent bounces. The first integration uses 64 samples and zero scattering bounces. Subtract its world light group from linear Combined to obtain the analytic/emissive control. The world light group supplies the environment control. The second uses 96 samples, up to six scattering bounces and Open Image Denoise for presentation. Its multilayer half-float EXR retains the noisy image and indirect passes. Multiply DiffInd by DiffCol and GlossInd by GlossCol for the reported scene-linear lobe contributions. Compute luminance with Rec.709 weights 0.2126, 0.7152 and 0.0722. Direct/zero/full are distinct comparisons. Zero-bounce sampling omits BSDF continuation, including paths to offscreen reflectors. [Pass extraction](extract_passes.py)
5. In the ordinary published Editor, open the same authored camera in a private project copy. For direct, keep IBL active and set both surface and sky gains to zero. The off switch selects legacy ambient. For environment, preserve authored light enable/intensity and set their RGB to zero. Disabling all light components invited the Editor inspection light in a trial. Those two trial images are excluded. Separate foreground-capture failures yielded no screenshots. Both final black-radiance controls captured successfully and each process closed normally. Native emissive geometry retains its emission in both switches. [Capture driver](capture_editor.py) · [Inspection-light selection](../../../GEngine/src/Renderer/RenderExtraction.cpp#L258)
6. The published Editor target was 1920 × 1080 at 4× MSAA. Its 1920 × 1080 physical client at 144 DPI contained a 1130 × 705 fitted viewport. On that client the scene field was `(356, 124.6875, 1486, 760.3125)`. Resample that field once to 768 × 432 with Lanczos. Crop `(5, 48, 673, 428)` in both sources to remove the toolbar and axis gizmo. Region rectangles in the JSON address the 768 × 432 grid with exclusive upper bounds. Six edge checks searched ±4 pixels without image warping. The close-up outlines are purely graphic and do not enter the measurements. All displayed passes use the published analytic PBR Neutral transform at 0 EV followed once by sRGB encoding. The native screenshots already contain this transform. [Plate and measurement code](make_plates.py)

## Replay on this worktree

From the repository root in PowerShell, use a fresh output name for a replay. Point `$assets` at another copy of the project if its files match the supplied manifest. Run Cycles independently of the Editor.

```powershell
$blender = 'C:/dev/GEngineAssetLibrary/Dependencies/Blender/blender-4.5.17/blender-4.5.17-windows-x64/blender.exe'
$assets = 'C:/dev/GEngine-LocalProjects/RenderingShowcase'
$recipes = 'docs/pre_editor/stage_4a'
$evidence = 'logs/pre_editor/phase-42/stage-4a-replay'
foreach ($scene in 'sponza', 'bistro') {
    & $blender -b -noaudio --factory-startup --disable-autoexec -t 10 --python-exit-code 1 -P "$recipes/cycles_reference.py" -- $scene "$evidence/$scene" --project $assets
    if ($LASTEXITCODE) { throw "Blender failed on $scene" }
}
& $blender -b -noaudio --factory-startup --disable-autoexec --python-exit-code 1 -P "$recipes/extract_passes.py" -- "$evidence/sponza" "$evidence/bistro"
if ($LASTEXITCODE) { throw 'Pass extraction failed' }
```

For a fresh native comparison, use the Stage 3E executable with its published DLLs and shaders. The capture needs an interactive Windows desktop and the recorded physical client size, DPI and dock layout. The driver verifies the executable hash and creates a private project, profile, cache and lighting variants. Immutable media are hardlinked on the same volume. The source descriptors and preferences are read from the manifest. An existing local Phase 43 archive supplies the historical Bistro images for the third plate.

```powershell
python -B "$recipes/capture_editor.py" "$evidence/editor" 'runtime/tmp/stage-4a-replay' --project $assets
if ($LASTEXITCODE) { throw 'Editor capture failed' }
python -B "$recipes/make_plates.py" $evidence "$evidence/plates"
if ($LASTEXITCODE) { throw 'Plate generation failed' }
```

For display-only replay of the retained evidence, the following command reads existing files. The plate script uses Pillow and NumPy, including the versions already installed with the local asset tools.

```powershell
python -B docs/pre_editor/stage_4a/make_plates.py logs/pre_editor/phase-42/stage-4a logs/pre_editor/phase-42/stage-4a/replayed-plates
```

**Asset credits.** Sponza 2022, Intel Sample Library, Frank Meinl and Anton Kaplanyan. Amazon Lumberyard Bistro, Open Research Content Archive, 2017. The project uses Poly Haven’s Sunny Country Road and Studio Small 03 HDRIs. The comparison plates show rendered views of the project’s imported assets. Original assets and license files remain with the local source projects. [Intel Sponza](https://www.intel.com/content/www/us/en/developer/topic-technology/graphics-research/samples.html) · [ORCA Bistro](https://developer.nvidia.com/orca/amazon-lumberyard-bistro) · [Sunny Country Road](https://polyhaven.com/a/sunny_country_road) · [Studio Small 03](https://polyhaven.com/a/studio_small_03)
