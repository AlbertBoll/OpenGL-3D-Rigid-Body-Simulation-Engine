# Stage 3C · Sponza Night Gameplay G1

**Owner review · Open and unpublished**

**[Open the six-camera gallery and fixture comparison](STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G1_COMPARE.html)** · [Launch Showcase](../../../Open-GEngine-Showcase.cmd) · [Measured frames](../../../logs/pre_editor/gameplay-g1/finalEditor/timings.json) · [G2 budget](../../../logs/pre_editor/gameplay-g1/audit/budget.json)

The editable scene is installed in **GEngine Showcase**. I selected the octagonal lantern with an ordinary Point child and depth-tested architectural shadows. It keeps all 29 locations. The Release Editor sustained **51.5–51.8 FPS in Moon Court and 75.5–78.0 FPS in Silk Arcade** across the four short uncapped observations. The longest of 1,025 intervals was 21.27 ms. Moon Court misses the preferred 60 FPS.

This is **live lighting with a coarse, rig-specific indirect preview**. The visual decision is whether the broader warm vaults, narrow bronze frame, light on the lion and paving streaks are the right basis for G2. Look especially at the brighter deep shadows, very bright pane faces and the light falling away from the floor lanterns. The complete High Fidelity field is outstanding. Its combined resource budget and working space need settling before generation.

![Moon Court in the ordinary Release Editor](../../../logs/pre_editor/gameplay-g1/finalEditor/court.png)

## Open and inspect

1. Run `C:\dev\GEngine-pre-editor\Open-GEngine-Showcase.cmd` or launch the ordinary **GEngineEditor** target in Visual Studio **Release x64** with `--project "C:\dev\GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject"`. The project opens in [Sandbox](../../../logs/pre_editor/gameplay-g1/finalEditor/sandbox.png).
2. In the Content Browser open [Showcase](../../../logs/pre_editor/gameplay-g1/finalEditor/scene-select.png) and double-click **Sponza Night Gameplay**. [Moon Court is primary](../../../logs/pre_editor/gameplay-g1/finalEditor/edit.png). Allow for the first Full-texture load. Select a camera in the Hierarchy, maximize Scene View, then use **Free View → Pilot Camera**. Esc leaves the authored camera unchanged.
3. Use fixed **1920 × 1080**, Full textures, **16× AF**, High shadows and **4× MSAA**. Cameras use AgX at +1.43 EV. For a speed comparison switch off VSync and the FPS limit. The measurement session restored the pre-existing user settings on exit.
4. [Select Votive lantern 27](../../../logs/pre_editor/gameplay-g1/finalEditor/authoring.png) to inspect the model. Search for `27` and select [Point 27](../../../logs/pre_editor/gameplay-g1/finalEditor/point27.png) for color, intensity, range and attenuation. Its **Cast Shadows** switch controls a live shadow map. The shipped stationary depth support is separate. Moving lights or geometry requires the refresh described below.

| Silk Arcade · red cloth and warm vaults | Lion relief · contrast under the arch |
| --- | --- |
| [![Silk Arcade](../../../logs/pre_editor/gameplay-g1/finalEditor/silk.png)](../../../logs/pre_editor/gameplay-g1/finalEditor/silk.png) | [![Lion relief](../../../logs/pre_editor/gameplay-g1/finalEditor/lion.png)](../../../logs/pre_editor/gameplay-g1/finalEditor/lion.png) |
| **Floor lanterns · metal foot and contact** | **Hanging lanterns · suspension and panes** |
| [![Floor lanterns](../../../logs/pre_editor/gameplay-g1/finalEditor/floor.png)](../../../logs/pre_editor/gameplay-g1/finalEditor/floor.png) | [![Hanging lanterns](../../../logs/pre_editor/gameplay-g1/finalEditor/hanging.png)](../../../logs/pre_editor/gameplay-g1/finalEditor/hanging.png) |
| **Grazing paving · broken-up warm highlights** | **Moon Court · directional strip and curtains** |
| [![Grazing paving](../../../logs/pre_editor/gameplay-g1/finalEditor/grazing.png)](../../../logs/pre_editor/gameplay-g1/finalEditor/grazing.png) | [![Moon Court](../../../logs/pre_editor/gameplay-g1/finalEditor/court.png)](../../../logs/pre_editor/gameplay-g1/finalEditor/court.png) |

These PNGs show the actual 2560 × 1360 Editor client. The [runtime log](../../../logs/pre_editor/gameplay-g1/finalEditor/after/GEngine.log) records native 1920 × 1080 rendering. The viewport presents that image in a 2176 × 1224 rectangle. The gallery crops the surrounding UI in CSS and opens each original on click.

## Source boundary

I used the [real-time objectives](OBJECTIVES.md), [Bistro objectives](../bistro_night/OBJECTIVES.md) and [Bistro acceptance](../BISTRO_NIGHT_OWNER_VISUAL_ACCEPTANCE.md), [Day integration](STAGE_3C_SPONZA_CINEMATIC_DAY_INTEGRATION_REVIEW.md) and [standard Release](STAGE_3C_SPONZA_CINEMATIC_DAY_STANDARD_RELEASE_INTEGRATION.md), [Night Q6](STAGE_3C_SPONZA_NIGHT_HIGH_FIDELITY_REFERENCE_REVIEW.md), [R3C-R](STAGE_3C_SPONZA_NIGHT_FINAL_REFERENCE_REVIEW.md), [U-R](STAGE_3C_SPONZA_CINEMATIC_RESIDENT_LIGHTING_ADAPTIVE_RECONSTRUCTION_REVIEW.md) and [U-F](STAGE_3C_SPONZA_CINEMATIC_TARGETED_CORRECTNESS_QUERY_REVIEW.md). Day supplies placement and implementation precedent. Night supplies composition, material settings, the control fixtures and cameras. Bistro supplies the local radiance and fixture comparison precedents. G1 uses fresh lighting throughout.

- Project member `Assets/Scenes/Showcase/Sponza Night Gameplay.gescene` has ID `96dcf5ea39ca73fb`. Its 176 entities comprise eight cameras, 108 architectural instances, the moon and sky, 29 fixture parents and 29 Point children. Gate and PhysCamera003 remain available alongside the six review cameras.
- [Installed manifest](../../../logs/pre_editor/gameplay-g1/package3/manifest.json) lists **186** independent files plus **214** shared source identities (107 models, 77 textures, 30 source materials). Gameplay owns the 29 models, 90 material records including 30 architecture copies, 29 pane materials, two finishes and 29 fallbacks, two HDR environments with previews, the field, visibility data and scene. The 349 architectural material overrides retain the Night settings.
- Shared dependencies were read only. The [baseline](../../../logs/pre_editor/gameplay-g1/baseline.json) records 12,167 existing project paths and 157 protected identities. The [entry copy](../../../logs/pre_editor/gameplay-g1/entry/entry.json) preserves 341 files including the prior Release and the four pre-edit source files. The [G1 archive](../../../logs/pre_editor/gameplay-g1/Gameplay-G1-Showcase.zip) contains only the new project members with [verification data](../../../logs/pre_editor/gameplay-g1/recovery.json). It depends on the installed shared assets and the matching Release. Preserve subsequent owner edits when recovering.
- Original [Sponza 2022 credits for Frank Meinl and Anton Kaplanyan](../../../logs/pre_editor/sponza-cinematic/sources/intel/credits_license.txt) and `Licenses/RenderingShowcase/Amazon Lumberyard Bistro.txt` in Showcase remain in force. Configuration B studies the local Amazon Lumberyard Bistro asset (ORCA, CC BY 4.0). C uses original generated metalwork and panes. No external model was acquired.

## Bistro fixture inventory

The [local geometry and material survey](../../../logs/pre_editor/gameplay-g1/inventory/bistro.json) resolves 160 connected emissive pieces to 132 lighting regions in the 2,832,120-triangle Bistro Night mesh. All ten emitting material records are single-sided Standard materials. I checked the emissive textures, face winding, first visible surfaces, occluding parts and [actual metal mounts](../../../logs/pre_editor/gameplay-g1/mounts/supports.json). For each region, 256 equal-area directions at four bounding radii sample the center and four offset rays. A direction counts when any ray first hits an emitting face on its supported side. The bands give percentages for below, lateral and above, split at vertical direction ±0.5. This is geometric visibility. Masks count as opaque and the test does not weight texel brightness.

| Family | Count | Geometry and enclosure | Visible directions / 256 | Below / side / above % |
| --- | ---: | --- | ---: | ---: |
| StringLight_Wind | 64 | 230 triangles each, median 0.126 × 0.133 × 0.127 m. Socket and cable above a continuous bulb | 247–252 | 100 / 100 / 89.9 |
| StreetLight 01B wall | 16 | 48 + 24 glass faces, 76-triangle bulb, 3,623-triangle metal support spanning 1.872 m. Building and bracket obstruct the rear | 134–188 | 62.8 / 70.3 / 50.0 |
| StreetLight 01a post | 12 | Same glass and bulb, chains, 10,654–10,662 metal triangles spanning 7.337 m | 221–223 | 80.1 / 100 / 66.1 |
| Lantern_Wind_21–25 | 5 | 736-triangle globes, 0.475 × 0.418 × 0.475 m. The surrounding masked, double-sided `LanternEmissive` material itself emits zero | 187–254 | 97.2 / 84.8 / 80.6 |
| Building panels | 4 | Two warm triangles facing down, roughly 0.33 m square, wood and concrete enclosure | 74–89 | 74.2 / 27.5 / 0 |
| Recessed and sign faces | 27 | Two white triangles each, partly obscured by the building | 84–119 | 65.6 / 40.4 / 19.2 |
| Shop signs | 4 | 40 triangles each, patterned pharmacy and book graphics | 71–110 | 37.9 / 33.4 / 30.9 |

The 64 string bulbs split into 10 orange, 10 blue, 12 white, 8 pink, 11 red and 13 green. The roughly 0.51 × 0.58 × 0.51 m street glass and wind lanterns use warm RGB8 (255, 145, 71). The white string bulb gave the simplest continuous surface to resize and tint. The signs have unsuitable emission patterns and the street assemblies would import Parisian supports and their occlusion.

## Two fixtures, three treatments

The hanging control is `lamps_1stfloor_09.001` at (−1.8530, 4.1517, 4.7394) m. The floor control is `Votive 04 | opal` at (0.5420, 0.30975, 2.1300) m. They become Lower lantern 08 and Votive lantern 27. The six images change just this pair in the control scene. Cameras, architecture, cloth, other lighting, materials, full textures, seed and display stay fixed within each view. Cycles CPU, 672 × 378, 32 spp, seven bounces, OpenImageDenoise, AgX Medium High Contrast, +1.43 EV. C uses provisional unshadowed Points **only in this comparison**. The final scene and its two references include architectural occlusion.

| Treatment | Hanging | Floor |
| --- | --- | --- |
| **A** · retained Cinematic control | [![Control hanging](../../../logs/pre_editor/gameplay-g1/paired/A%20Hanging%20lanterns.png)](../../../logs/pre_editor/gameplay-g1/paired/A%20Hanging%20lanterns.png) | [![Control floor](../../../logs/pre_editor/gameplay-g1/paired/A%20Floor%20lanterns.png)](../../../logs/pre_editor/gameplay-g1/paired/A%20Floor%20lanterns.png) |
| **B** · resized Bistro white globe, warm continuous finite emission, simple collars | [![Globe hanging](../../../logs/pre_editor/gameplay-g1/paired/B%20Hanging%20lanterns.png)](../../../logs/pre_editor/gameplay-g1/paired/B%20Hanging%20lanterns.png) | [![Globe floor](../../../logs/pre_editor/gameplay-g1/paired/B%20Floor%20lanterns.png)](../../../logs/pre_editor/gameplay-g1/paired/B%20Floor%20lanterns.png) |
| **C** · octagonal luminous shell and analytic Point | [![Selected hanging](../../../logs/pre_editor/gameplay-g1/paired/C%20Hanging%20lanterns.png)](../../../logs/pre_editor/gameplay-g1/paired/C%20Hanging%20lanterns.png) | [![Selected floor](../../../logs/pre_editor/gameplay-g1/paired/C%20Floor%20lanterns.png)](../../../logs/pre_editor/gameplay-g1/paired/C%20Floor%20lanterns.png) |

[First-hit results](../../../logs/pre_editor/gameplay-g1/comparison/comparison.json) use 192 directions and 2,048 rays per direction over the emitter's enclosing cone at 2 m, with the actual surrounding frame. The three projected areas are mean solid angle × distance squared, in m². “Center blocked” counts rays from inside the fixture that hit its own geometry. CPU time covers a single visibility batch. Render time is the whole matched offline frame. Neither measures incremental GPU cost. Only the selected treatment went through Editor timing.

| View | Triangles (emitting) | Visible / center blocked of 192 | Below / side / above m² | Pane red radiance | CPU ms / render s |
| --- | ---: | ---: | --- | ---: | ---: |
| Hanging A | 7,050 (8) | 182 / 176 | .02990 / .03028 / .00855 | 81.740 | 71 / 22.89 |
| Hanging B | 302 (230) | 192 / 190 | .04767 / .04728 / .04005 | 52.343 | 84 / 22.30 |
| Hanging C | 768 (60) | 190 / 192 | .02652 / .04924 / .02573 | 50.261 | 89 / 24.01 |
| Floor A | 3,292 (16) | 187 / 192 | .02769 / .06300 / .02735 | 4.250 | 94 / 17.88 |
| Floor B | 334 (230) | 192 / 191 | .05455 / .07953 / .06821 | 3.367 | 83 / 18.13 |
| Floor C | 740 (60) | 189 / 192 | .04895 / .09123 / .04829 | 2.935 | 85 / 20.47 |

**Decision.** A has the most intricate shadowing and a dark cap that cuts off much of the upward light. B has the fewest faces and the smoothest angular support. Its globe looks contemporary, opens up the vault and spreads a much brighter pool under the votive. C keeps a period silhouette with eight bronze stiles, a tapered roof, brass edges, a carry hoop and a pedestal or suspension. The narrow bright brass foot and broken paving highlight read clearly at floor level. The [fixed vault / paving crop means](../../../logs/pre_editor/gameplay-g1/audit/display.json) in 8-bit display luma are 115.44 / 78.72 for A, 163.64 / 94.36 for B and 166.27 / 81.77 for C. C keeps the floor closer to A and deliberately brightens the vault. Its direct light omits the frame's detailed lobes and shadows.

I matched lateral projected radiance and the original color ratios, then fitted intensity, range and fade to each replacement's finite surface at 16,384 rays per receiver. Seven side positions plus six paving positions test the pendant, six plus six test the votive. Against their own finite reference the fitted Point relative L1 errors are **17.68% hanging and 35.77% floor** for C and 18.22% and 11.26% for B. B is the better floor fit on this measure. C earns the choice through its architecture, controlled pool and ability to use one ordinary editable light per lantern. The close-range error is material to the Owner decision.

## The installed rig

All **23 hanging and six standing centers** and their mounting reaches match the source. The [replacement ledger](../../../logs/pre_editor/gameplay-g1/audit/contact.json) gives every old object, new number, world anchor, material contact, radiance, Point and triangle count. The ceiling fittings engage their supports by approximately 0.44–19.34 mm. The feet meet the paving to within 0.01 mm. The [complete geometry and parameters](../../../logs/pre_editor/gameplay-g1/rig/fixtures.json) reduce fixture triangles from 187,856 to 22,104. Bronze uses metallic .84 and roughness .37, gilt .92 and .272. The convex milk-glass skin is opaque and one-sided.

| Point IDs | Linear RGB ratio | Intensity | Range m | Fade starts at | Visible red |
| --- | --- | ---: | ---: | ---: | ---: |
| 01 gate | 1 / .470 / .210 | .0599678 | 6.92337 | 12.9123% | 64 |
| 02–13 lower | 1 / .497 / .205 | .0344938 | 5.40889 | 12.9123% | 50.261 |
| 14–21 upper | 1 / .500 / .217 | .0211082 | 5.40889 | 12.9123% | 30.757 |
| 22 lion | 1 / .519 / .218 | .0388184 | 5.40889 | 12.9123% | 56.562 |
| 23 lion | 1 / .519 / .218 | .0669284 | 5.40889 | 12.9123% | 64 |
| 24–29 votives | 1 / .448 / .125 | .0053676–.0065995 | 1.83–2.25 | 10.6198% | 2.935 |

The visible red channel caps at 64 for 01 and 23. The lamp color ratio is preserved. A uniform size change scales both intensity and reach. The [runtime shader](../../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag) evaluates the Point factor before BRDF as `80 × I × RGB / d × clamp((1 − d/R)/(1 − f), 0, 1)²` inside range R, with f the fade start fraction. “Quadratic” describes the window. The distance term is 1/d. The [Cycles adapter](../../../tools/sponza_gameplay/cycles.py) uses a linear falloff, two window factors and 4π × 80 × I. [Ten unit Lambertian measurements](../../../logs/pre_editor/gameplay-g1/units/units.json), including both cutoffs, agree with the runtime equation to within 0.0059% relative error. This verifies the light law separately from the finite-to-Point approximation.

One live Directional points from the moon toward the scene, with receiver-to-source direction normalize(.446, 1, .178), intensity 2.6, RGB (.33, .636, .98), 1.12° contact hardening and High shadows. The sky uses 1.19 × (.202, .434, .933). The original signed mesh tangent basis and texture channels remain. Double-sided velvet keeps .66 normal strength, .78 metallic thread scale, .47 roughness floor, .39 sheen at .55 roughness, .16 diffuse transmission and separate red, green and blue gains. The pavement keeps gain 1.31, ceiling .83 and roughness max(.211, .625G − .11). The lion keeps gain 1.78.

### Who supplies each lighting term

| Term | Owner and boundary |
| --- | --- |
| Camera-visible light | The pane material supplies emission on visible fragments. The housing occludes the pane. No second bulb or independent mesh light. |
| Direct diffuse and direct specular | The live moon and 29 live finite-range Points evaluate the current material and visibility. G1 enables the existing height-correlated GGX option for grazing response. |
| Occluded sky and indirect diffuse | A new `GEIRF003` field supplies directional incident E/π, including visible sky and returned light. It replaces the global diffuse contribution. Local capture diffuse is off. No ambient lift. |
| Reflected surfaces | A specular-only, box-projected Moon Court capture supplies returned radiance with GERV depth and sky visibility. Its origin is (0, 1.56, 0) m, box (−14.55, −1.1, −3.45) to (14.15, 13, 3.45), blend 1.05 m. Off-origin detail and reflections beyond the court are approximate. |
| Reflected emitters | The same direct specular calculation supplies the current-frame glint, including visibility. The capture excludes luminous pane radiance. It cannot reproduce a resolved reflection of the pane outline. |
| Offline separation | Cameras tracing incident light see neither analytic lamps nor bright pane emission at first hit. Lights still illuminate subsequent surfaces. Camera references show the panes. No signed subtraction or duplicate analytic and finite energy. |

Bistro's finite treatment is useful for the solid-angle comparison. Its independent emitter payload cannot be represented by the Day provider's zero-independent-source contract. The paired design keeps that count at zero. G1 takes the complementary ownership rule from R3C-R. Rough normal-mapped stones have many local reflection directions. A single plane would misplace some highlights, so the existing planar capability remains available and inactive here. No OptiX replay, approximation experiments, acceleration structures, CUDA context or temporal history are needed for this scene.

### Visibility and edit limits

The only G1 production changes are in [ReflectionVisibility.h](../../../GEngine/src/Renderer/ReflectionVisibility.h), [ReflectionVisibility.inl](../../../GEngine/src/Renderer/ReflectionVisibility.inl), [FrameSubmission.cpp](../../../GEngine/src/Renderer/FrameSubmission.cpp) and the PBR shader linked above. [Generation, calibration and checks](../../../tools/sponza_gameplay/) are separate. `GERV0004` extends keyed exterior visibility with 1–32 normalized R16 octahedral Point depths. It checks dimensions, digest, budget and unique finite origin/range records. The [installed atlas](../../../logs/pre_editor/gameplay-g1/depth/depth.json) uses 14 exterior layers, one radial capture layer and 29 stationary layers, **44 × 1024² = 88 MiB** plus file metadata.

- The geometry key covers all 433 opaque draws (5,200,482 triangles). Point depths trace 346 architectural draws including the curtains. The 87 new fixture parts are excluded from Point blockers because the paired origins are inside the shells. That also omits inter-fixture Point shadows. Three ordered decals are outside the opaque depth set. Housings remain visible to the camera, moon and reflection geometry.
- After view culling, a current geometry key and an exact float position and range select a page for each eligible Point. All 19 observed binding changes matched every visible Point (10–28 per view). The shader compares four gathered samples with slope and depth bias before interpolation. Live shadow owners retain priority. Existing Directional, Point and Spot shadow handling remains available.
- **Authoring limitation.** These depths describe stationary blockers. Moving geometry invalidates their match. A moved or re-ranged Point without a live shadow owner falls back to ordinary unshadowed direct light. Enable live shadows within the normal slot budget for moving sources. Refresh keyed depths, captures and incident transport after layout changes. Intensity and color edits update direct light immediately and leave the indirect preview stale.

[Independent geometric checks](../../../logs/pre_editor/gameplay-g1/finalPCF/visibility.json) trace 192 × 108 camera rays per view and compare the Point depth filter with exact receiver-to-source intersections. Percentages use the unoccluded red direct-light estimate as denominator. They are aggregate energy errors, so small local misses at ornament and cloth edges remain possible.

| Camera | Would leak without occlusion | Admitted in error | Lost in error |
| --- | ---: | ---: | ---: |
| Moon Court | 14.897% | .435% | .481% |
| Silk Arcade | 3.950% | .220% | .406% |
| Lion relief | 2.958% | .254% | .396% |
| Floor lanterns | 5.180% | .088% | .668% |
| Hanging lanterns | .846% | .041% | .269% |
| Grazing paving | 14.790% | .302% | .433% |

## What the preview and references establish

[Whole-scene capture](../../../logs/pre_editor/gameplay-g1/roomlight/rooms.json) used 142 CPU Cycles observations at 64 × 32 × 8 and one 1024 × 512 × 24 panorama, 14,909,440 initial paths in [40.67 s](../../../logs/pre_editor/gameplay-g1/roomlight/cost.json). [The installed preview](../../../logs/pre_editor/gameplay-g1/preview/capture.json) retains 114 reachable observations, 9 SH coefficients per channel, six 8 × 8 visibility faces and 0.5 m lookup cells. Twenty-nine tighter lower-level entries reuse existing samples with a 3.31 m radius. They add no new transport. The lookup tests the receiver side, distance and visibility, then uses fallback entries when the first set has no support.

[At 320 × 180 per camera](../../../logs/pre_editor/gameplay-g1/lastCheck/sampling.json), every sampled pavement hit had support in all six views. Some other surfaces still lack it, including 356 of 56,949 hits in Moon Court and 757 of 57,239 in Silk Arcade. Exact segment tests find 8.64% and 6.16% of the blended weight behind blockers respectively. These figures describe interpolation in the coarse indirect preview, separate from direct-light depth errors. Four of the 64 signed surface checks lacked support and the preview's mean absolute E/π difference was .0401. Cloth folds, recesses and small contacts need the connected surface solve.

**Two new full-size offline controls** use the selected rig, architectural Point blockers, full textures, 96 spp, ten bounces and the original cameras. [CPU elapsed time](../../../logs/pre_editor/gameplay-g1/reference/cost.json) was 968 s. The display PNGs preserve Blender AgX Medium High Contrast. GEngine uses AgX Base. The [matched comparison](../../../logs/pre_editor/gameplay-g1/matched.json) therefore transforms the same linear EXRs in memory to Base at +1.43 EV. The staged display equation agrees with the OCIO Base transform within .0034 display levels. The gallery deliberately shows the unmodified captures, including the display difference.

| 1920 × 1080 reference | Editor / Base reference mean Y | Mean absolute / p95 error | Dark decile, Editor / Base |
| --- | ---: | ---: | ---: |
| [Moon Court PNG](../../../logs/pre_editor/gameplay-g1/reference/Moon%20Court.png) · [EXR](../../../logs/pre_editor/gameplay-g1/reference/Moon%20Court.exr) | 45.90 / 43.88 | 5.92 / 15.97 | 9.61 / 4.03 |
| [Silk Arcade PNG](../../../logs/pre_editor/gameplay-g1/reference/Silk%20Arcade.png) · [EXR](../../../logs/pre_editor/gameplay-g1/reference/Silk%20Arcade.exr) | 36.54 / 37.50 | 4.95 / 12.98 | 10.39 / 6.71 |

Luma is in 8-bit display levels. Both views use 240 × 135 bins with 28 top rows and one bin on each other edge excluded to avoid Editor controls, leaving 25,228 comparisons each. Brightness agrees better over large areas than in shadow. The preview lifts the darkest recesses. A global exposure adjustment would also change the cloth, moon strip and warm vaults.

## Release measurements and compatibility

[VS 2022 MSBuild](../../../logs/pre_editor/gameplay-g1/build3/msbuild.log) built `GEngine.sln /t:GEngineEditor /p:Configuration=Release /p:Platform=x64` with zero errors and warnings. [Inputs](../../../logs/pre_editor/gameplay-g1/build3/input.json) and [337 products](../../../logs/pre_editor/gameplay-g1/build3/products.json) identify the ordinary installed build. The [launch record](../../../logs/pre_editor/gameplay-g1/finalEditor/plan.json) has the executable, project, measurement flags and RTX 3070 Laptop GPU (8,192 MiB, driver 610.88). No alternate viewer or capped presentation was used.

I used two Editor sessions. The [first pass](../../../logs/pre_editor/gameplay-g1/editor/timings.json) missed 30 FPS at 26.36 / 26.42 in Court and 26.36 / 28.00 in Arcade, stationary / moving. Opaque shading alone took 36.54 ms in stationary Court. Camera selection could prevent the existing depth prepass and batching even with zero stencil work. The new guard allows that optimization for stationary-depth scenes when selection, secondary, hover and pending mask work are absent. Real selections retain the outline guards. The final candidate also updated the preview and enabled correlated specular. The difference measures the combined changes.

[Final measurements](../../../logs/pre_editor/gameplay-g1/finalEditor/timings.json) use adjacent [frame starts](../../../logs/pre_editor/gameplay-g1/finalEditor/passes-1.csv.clock.csv) including presentation and [GPU pass queries](../../../logs/pre_editor/gameplay-g1/finalEditor/passes-1.csv). Each [Court](../../../logs/pre_editor/gameplay-g1/finalEditor/court.json) and [Arcade](../../../logs/pre_editor/gameplay-g1/finalEditor/silk.json) observation uses about four seconds stationary and four seconds of mouse yaw, 72 small steps out and 72 back. The intervals are complete within each window, with no internal outlier removal and no missing GPU samples. Load time is reported separately.

| Camera | Intervals | FPS | Mean ms | p95 | p99 | Max | GPU mean | Opaque mean |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Court stationary | 205 | 51.48 | 19.43 | 20.46 | 20.86 | 21.27 | 19.19 | 18.07 |
| Court moving | 206 | 51.80 | 19.31 | 20.25 | 20.51 | 20.83 | 19.06 | 17.91 |
| Arcade stationary | 302 | 75.50 | 13.25 | 14.12 | 14.33 | 14.47 | 13.00 | 12.21 |
| Arcade moving | 312 | 78.01 | 12.82 | 13.75 | 14.26 | 15.20 | 12.57 | 11.58 |

**0 / 1,025** intervals exceeded 33.33 ms. All 411 Court intervals exceeded 16.67 ms. The [additional UI observations](../../../logs/pre_editor/gameplay-g1/audit/frame_observations.json) averaged 48.36 FPS with the lantern selected and 49.59 FPS on its Point. The scene is GPU-bound in Court. The worst observed interval leaves about 12.1 ms to 30 FPS before adding the final surface provider. These short views cannot establish sustained thermal performance, all-camera minima or future G2 frame time.

- [Opening trace](../../../logs/pre_editor/gameplay-g1/finalEditor/opening.csv) records **51.79 s** to present Gameplay including initial setup. [Managed accounting](../../../logs/pre_editor/gameplay-g1/finalEditor/gpu-memory.csv) shows 5,525,254,625 live bytes there, including 4,675,250,789 texture bytes, and a high-water mark of 5,552,927,301 by the return to Sandbox.
- [Board telemetry](../../../logs/pre_editor/gameplay-g1/finalEditor/gpu.csv) sampled about every 75 ms. Gameplay's 2,761 samples reached 5,578 MiB used, **2,440 MiB minimum free**, 87 °C peak, and at least 2,522 MiB free during the four timed windows. Device counters include other processes. Admission required 7,300 MiB free and over 40 GiB on C. Running guards were 1,260 MiB and over 35 GiB, above the absolute 1,024 MiB and 20 GiB floors.
- The same process returned to [Sandbox](../../../logs/pre_editor/gameplay-g1/finalEditor/empty.png) at 174,193,028 managed bytes, then loaded [Day Cinematic](../../../logs/pre_editor/gameplay-g1/finalEditor/compat.png) with its original keyed GERV, 415 static draws, 195,234,416 GELM bytes and 445,268,900 GEHF bytes. Day reached 6,090,180,581 live bytes and 1,915 MiB minimum board free. Session peak was 6,107,087,693 managed bytes. No refusals, no live charges at exit, exit code 0, prior preferences restored. Module snapshots found no CUDA or OptiX provider.
- Compatibility scope was the shared depth reader, shader, selection and scene transitions. The earlier GERV formats retain their handling and the stationary path requires matching extra layers. The session did not requalify every historical provider, AA mode or dynamic light permutation. Existing scenes, presets and their resources stay unchanged.

## Bounded transport and G2 decision

The [placement check](../../../logs/pre_editor/gameplay-g1/sites3/sites.json) sampled 517,375 Day base, cell, contact and outer records against the Gameplay mesh. Of these, 277,143 were in the specific 0.75 mm receiver-offset population verified by round trip and normal. Seven of those had a blocker within the outward millimeter and were vetoed. The other offset populations were outside this selection. The U-F lesson is to check the actual segment on each signed side, including the reverse of the cloth, before accepting a receiver.

The [Day hemisphere solver observation](../../../logs/pre_editor/gameplay-g1/transport/observation.json) used **64 signed sites plus one sky control**, 2,048 initial paths per site and ten bounces on CPU. Eight each sampled paving, lion, door stone and trim, eight red/green cloth pairs covered opposing sides, and 16 sampled tight and outer placements. All eight pairs had distinct incident responses. Maximum sky error was 1.43 × 10⁻⁷ and the projected SH normal anchor agreed with the sampled E/π integral to 1.11 × 10⁻¹⁶. [This batch](../../../logs/pre_editor/gameplay-g1/transport/cost.json) took 10.70 s including setup. It verifies the routing and projection only. There are no production Gameplay coefficients.

### Proposed method after Owner review

1. Freeze the chosen source law, transforms, materials and architecture. Rebuild the Day placement associations for this geometry. Keep connected surface support, fine cells around folds and trims, contact refinement and independent outward and reverse sites. Validate the actual launch offset against nearby occluders. Preserve signed tangent frames, sheen and thin-sheet transmission during reconstruction.
2. Trace fresh incident hemispheres through the whole scene with the measured Point window and blocker contract. Keep occluded sky, returned moon and lantern energy, with direct analytic owners omitted on the primary segment. Project directional RGB in the established basis, preserve normal anchors and rebuild the base and High Fidelity companion under the new identities. Replace the coarse preview. No Day, Q6 or rejected Night coefficients carry over.
3. Recheck the combined resource layout, transfer and replacement peaks **before** production work. Compare folds, lion, contact and grazing values to the retained controls and remeasure native Editor movement with the final field. No budget change is assumed.

[Day scale](STAGE_3C_SPONZA_CINEMATIC_DAY_INTERIM_PROGRESS.md) was 13,620,604 sites × 2,048 paths = 27,894,996,992 initial paths. The historical solve took 15,982.7 s (4.44 h). At 120 bytes/site the raw streams alone are about 1.52 GiB. Night's additional light sampling, revised placements and staging make that a planning comparison only. G1 did not benchmark a full production solve.

| [Layout estimate](../../../logs/pre_editor/gameplay-g1/audit/budget.json) | GERV bytes | With Day-sized GELM | Spare under 256 MiB | With GEHF too |
| --- | ---: | ---: | ---: | ---: |
| Installed 1024² depths plus projected G2 | 92,274,688 | 287,509,104 | **−19,073,648** | 732,778,004 |
| CPU trial 832² depths plus projected G2 | 60,915,712 | 256,150,128 | **12,285,328** | 701,419,028 |

**G2 is conditional.** The [existing policy](../../../GEngine/src/Renderer/StaticLightingPolicy.h) limits the legacy combination on this adapter to 256 MiB. A Day-sized `GELM0005` base of 195,234,416 bytes plus the installed 1024² atlas would exceed it even with ample board memory. Automatic `GEHF0001` layout 3 surface admission separately checks device pressure. The 445,268,900-byte Day companion is an estimate. G1 itself uses the small preview and fits.

- The [832² depth test](../../../logs/pre_editor/gameplay-g1/budgetCheck/visibility.json) kept maximum aggregate leakage at .525% and loss at .690% across the six views. It supplies an option for G2 within the existing cap. Only CPU geometry was tested at this size. The installed G1 remains 1024². With the preview replaced, the smaller layout would add about 604,804,396 bytes, leaving roughly 1,863 MiB from the observed 2,440 MiB minimum. Concurrent replacement, transient staging and the real layout still need admission. Treat 30 FPS as credible for further review. A sustained 60 FPS in Court remains unproven.
- The retained `logs/pre_editor/cinematic-day` tree alone measured 10,923,781,912 allocated bytes (10.174 GiB, 3,286 unique files). Repeating that footprint from about 43.90 GiB free would leave around 33.73 GiB, below the 35 GiB running guard even before extra temporary files. Plan local staging and verified retention first. Keep the stricter guards, the 20 GiB absolute disk floor and the 1,024 MiB GPU reserve.

## Disk Cleanup

C: had 45.36 GiB free at task entry, **43.66 GiB before closeout**, 43.62 GiB immediately before removal and **43.90 GiB after**. The [allocation ledger](../../../logs/pre_editor/gameplay-g1/cleanup-plan.json) and [measured result](../../../logs/pre_editor/gameplay-g1/cleanup.json) cover 562 distinct, single-link, untracked G1 files. The existing Day closeout checks verified paths, identities, link counts, hashes and retained copies before removal.

| Category | Allocated bytes released |
| --- | ---: |
| Superseded, identical and archived staging copies | 294,971,352 |
| Duplicate preview backups | 4,104,192 |
| G1 compiler intermediates and bytecode | 364,544 |
| **Gross** | **299,440,088** |
| Less new compressed recovery allocation | −51,888,128 |
| **Net** | **247,551,960 (236.08 MiB)** |

The volume gained 252,506,112 bytes (240.81 MiB) between the pre-archive and post-removal readings. That includes concurrent filesystem changes. The allocation-based net above counts only verified G1 items. Five distinct earlier staging versions, the Release rollback copy, installed files, [recovery ZIP](../../../logs/pre_editor/gameplay-g1/Gameplay-G1-Showcase.zip), accepted projects, source materials, lighting, references, diagnostic evidence and earlier recovery packages were retained. The external SSD was untouched.

[Post-cleanup checks](../../../logs/pre_editor/gameplay-g1/post/checksums.json) matched the pre-cleanup hashes for the scene, Editor, shader, visibility and preview, verified protected and shared inputs and confirmed the exact project membership. [Contacts](../../../logs/pre_editor/gameplay-g1/post/contact.json), [image measurements](../../../logs/pre_editor/gameplay-g1/post/display.json), [frame results](../../../logs/pre_editor/gameplay-g1/post/frame_observations.json) and [resource arithmetic](../../../logs/pre_editor/gameplay-g1/post/budget.json) matched the earlier audit. The installed scene resolves 433 opaque draws and 29 Point associations. All five user preference files match their pre-launch bytes.

The final worktree list under `C:/dev` is `GEngine` (2829cfa), `GEngine-physics` (8903028), `GEngine-pre-editor` (c964bbc) and `GEngine-rendering` (9995074). No worktree was removed and no salvage was necessary (0 bytes). The outstanding storage concern is G2 staging described above.

**Stop for Owner review.** The decision is whether to keep C's silhouette and light distribution, including its brighter vault, approximate close-range response and stationary shadow limits, as the basis of G2. No G2 generation, Night Cinematic production, Emerald R4B, later phase, commit, push or publication was initiated. Stage 3C remains **OPEN AND UNPUBLISHED**.
