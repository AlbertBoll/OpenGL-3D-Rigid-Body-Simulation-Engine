# Bistro Night · Owner visual review

[Compare GEngine, NVIDIA and Cycles](bistro_night/gallery.html) · [Open the Release Editor](bistro_night/Open-Review.cmd) · [Research and controls](bistro_night/RESEARCH.md) · [Cost and trials](bistro_night/PERFORMANCE.md) · [Showcase MP4](<../../ShowcaseVideos/Final 60 Hz/Bistro_Night_High_Fidelity.mp4>)

**INCOMPLETE under termination condition 3.** The six-pass scene is preserved for visual review. The corrected RTX 3070 Laptop build measured **3.799 FPS stationary** and **3.602 FPS moving**. Both are below the mandatory 30 FPS. The visual implementation remains a research reference. A different real-time lighting and reflection architecture is needed to close the gap. No successor work has started. Phase 43 remains rejected and unpublished.

[The full solution build](../../logs/pre_editor/bistro-night/buildResident.log) completed all 12 Release x64 projects with **zero warnings and zero errors**. [The combined checkpoint](bistro_night/INTEGRATION.md) preserves the lighting, renderer, lossless residency and Release changes, scene recipe and reports under the non-approval tag `pre-editor-bistro-night-integrated-checkpoint`. Visual acceptance and earlier qualification requirements remain open.

## Final performance

| Uncapped workload | Forward → corrected FPS | Mean ms | P95 / P99 ms | GPU opaque / masked ms | Shortfall |
| --- | ---: | ---: | ---: | ---: | ---: |
| Two stationary views, 40 intervals | 1.497 → **3.799** | 263.26 | 336.00 / 336.26 | 231.85 / 32.16 | 26.20 FPS |
| Four free-camera paths, 80 intervals | 1.422 → **3.602** | 277.62 | 384.43 / 406.68 | 243.77 / 32.89 | 26.40 FPS |

The [matched route](../../logs/pre_editor/bistro-night/assessResident/result.json) ran uncapped without a bake, recording or image readback. It used a Release host probe that changes the camera before each moving frame. The [separate installed Editor control](../../logs/pre_editor/bistro-night/measureResident/report.json) reached 2.981 FPS at the café. Both used the optimized sample path. Peak managed memory was 6,334.90 MiB. The board had at least **1,093 MiB** free on the route and **1,091 MiB** in the ordinary control, with zero refusals and zero managed bytes at exit.

**Why stop here?** Exact sample ownership and separating surface work from transport already yielded about 2.53×. The two groups need a further **7.90× and 8.33×**. Even the fastest measured moving frame took 144.81 ms. On the smaller field, [isolated GPU measurements](bistro_night/PERFORMANCE.md#separating-rasterization-and-transport) put the café lighting pass at 75.47 ms against 5.99 ms with only indirect light. Glossy reflection took 78.74 ms at the café and 910.47 ms for close metal. Traversal alone was very expensive. The only omission control above 30 FPS removed both direct light and reflections. This violates the visual contract. [The next campaign requirements](bistro_night/PERFORMANCE.md#requirements-for-a-separate-real-time-lighting-and-reflection-campaign) specify finite-source visibility, efficient off-screen geometric queries, safe reuse, frame and memory budgets, and matched quality tests.

**Recording.** [The maximized Editor showcase](<../../ShowcaseVideos/Final 60 Hz/Bistro_Night_High_Fidelity.mp4>) contains a 48.401-second load and 5.001 seconds of camera input. NVENC H.264 captured 3,227 frames at 1080p60 with VSync and a 60 FPS cap. The renderer used its full High Fidelity forward evaluator because the window and recorder left too little room for the optional 253.125 MiB acceleration. It kept 1,137 MiB free. [Actual application motion](../../logs/pre_editor/bistro-night/recording/final/verify.json) was **1.84 FPS**, visibly uneven. The video preserves real elapsed time and holds displayed frames until new output arrives. The prior five clips were absent from the output folder before this capture. The [recording notes](bistro_night/PERFORMANCE.md#showcase-and-actual-render-path) identify the earlier results separately.

Start with the café, then move away from it. All 21 authored cameras and the 14 earlier test poses use one lighting solution, one exposure and one display response.

## Final bake and visual comparison

The [original six-pass solve](../../logs/pre_editor/bistro-night/buildCost/report.json) finished in **47,477.69 seconds** (13 h 11 min 18 s). It evaluated 27,514,010 surface sites, including 6,939,189 finer sites on 85,669 tiles. The direct stage took 26,500.19 seconds. Five 512-ray updates and a final 2,048-ray update traced **126,784,558,080** diffuse hemisphere rays. The [lossless visibility check](../../logs/pre_editor/bistro-night/rigged/packed/codec.json) verified all 658,693,413 light links, including 93,354,425 angular offsets and 10,091,120 color records. The delivered field also includes the [reflection hierarchy and outgoing radiance](../../logs/pre_editor/bistro-night/rigged/delivery/record.json). Nothing remains to bake for this reference.

[The image report](../../logs/pre_editor/bistro-night/referenceFull/report.json) compares 25 **matched 1920 × 1080** renders from [Blender 4.5.17 LTS Cycles](../../logs/pre_editor/bistro-night/cyclesD/run.json) using OptiX, 256 samples per pixel, six path bounces and denoising. [Camera and scene correspondence](../../logs/pre_editor/bistro-night/checkedReference/result.json) binds the geometry, transforms, materials and EXRs. Camera motion adds four reference poses to the 21 authored cameras. The six diffuse updates and six path bounces describe different estimators.

| Metric, lower is closer | Three-pass pilot | Full field |
| --- | ---: | ---: |
| NVIDIA café, mean absolute RGB error | 9.507 | **8.650** |
| Cycles, mean absolute RGB error | 5.038 | **3.533** |
| Cycles, mean of view RGB root-mean-square errors | 9.435 | **6.956** |
| Cycles, mean absolute high-frequency luma error | 1.802 | **1.582** |
| Cycles, mean absolute log-luminance error | 0.07854 | **0.05543** |

Display errors use the 0–255 scale. Cycles uses the same exposure and filmic response as GEngine. Pilot readbacks were redisplayed from linear data. The corrected build uses native displayed bytes. The last row uses log₂(1 + 4096 Y) on linear luminance. For the [Owner's NVIDIA image](file:///C:/dev/GEngineAssetLibrary/References/Bistro/Bistro_Night.png) only, the comparison downsamples the rendered café to 1200 × 675. No image registration correction affects scene rendering. The [matched Cycles café](../../logs/pre_editor/bistro-night/referenceFull/registration.json) itself differs from NVIDIA by 9.00 codes. That difference limits what a direct ranking can say about lighting accuracy.

**NVIDIA.** The camera, lamps, two bulb strings, colored spill, balcony shadow, warm storefront, side streets and right arch read similarly. The reference shows more relief between stones, stronger fine contrast on the right awning and a brighter step at the entrance. The reconstructed scooter has brighter chrome edges, and the green wash under the balcony and some window light are weaker. The supplied frame contains fine noise and has a different display pipeline. Its single view cannot establish quality elsewhere.

**Cycles.** The registered café views agree more closely with each other. The diffuse pools and occlusion under tables, doorway recesses and the progression from the warm foreground to the dark arch survive changes of view. At the [scooter](bistro_night/gallery.html#bookmarks-metal), compare the chrome rack joins, handgrip and rail over the front wheel. The real-time solution loses secondary reflection detail and shows some dark facets. In [flowers](bistro_night/gallery.html#bookmarks-flowers), petal boundaries, self-shadowing and the planter rim differ. In [glazing](bistro_night/gallery.html#bookmarks-glazing), the reflected bulbs and chair silhouettes are present, but fine glints are sharper and the light on the painted frames is harder. These differences remain visible at close range.

Across the 25 views the mean display luma bias was **−1.91 levels** relative to Cycles. The café error was 3.57 levels, stones 2.70, close metal 4.36 and flowers 4.89. On [five matched positions](../../logs/pre_editor/bistro-night/movement/report.json) of the window track, mean inter-view change was 16.87 levels against 17.78 in Cycles. Mean error in those changes was 2.98 levels. Three exact camera returns matched in [the 54-view check](../../logs/pre_editor/bistro-night/checkedDelivery/result.json). This checks spatial consistency along the sampled route. Frame rate still precludes smooth motion.

[All 108 production-comparison buffers](../../logs/pre_editor/bistro-night/checkedResident/result.json) matched the optimized reference after the admission change. Against the earlier forward implementation, [four display pixels](../../logs/pre_editor/bistro-night/pairedVisual/result.json) differed by one level across the 54 images. A separate [CPU reconstruction of the tone curve](../../logs/pre_editor/bistro-night/displayCheck/audit.json) found six courtyard pixels with differences above one level, maximum 14, in a very dark region. The cause of those six differences is unresolved. They occur in both optimized builds.

## Existing scenes

[The last ordinary Release pairs](../../logs/pre_editor/bistro-night/legacyFinal/report.json) used the preserved pre-Night installation and the corrected executable. Each arrow means pre-Night → corrected. Two 1,256 × 707 displayed-image comparisons followed the 600 measured intervals for each run.

| Scene | FPS | Board peak MiB | Managed peak MiB | Displayed region |
| --- | ---: | ---: | ---: | --- |
| Sponza | 93.58 → 93.67 | 5,942 → 5,853 | 5,252.25 → 5,178.42 | Eleven and one pixels changed, maximum one level |
| Bistro Day | 67.95 → 68.40 | 5,743 → 5,736 | 5,042.23 → 5,041.98 | Exact in both |
| Sun Temple | 155.02 → 157.85 | 3,459 → 3,445 | 2,774.84 → 2,774.84 | Exact in both |

There was no material sustained regression in these pairs. Draws and lossless texture charges matched. No legacy scene activated Night replay. [The investigation](bistro_night/PERFORMANCE.md#existing-scene-comparisons) includes a 4.26% Day loss during baking and a later 145.40 FPS Temple run after private cache turnover. Neither slowdown recurred in the final matched pairs. The original cause is uncertain. Pre-existing environment preview-card errors remain on both builds in Sponza and Day.

The earlier same-shader HDR comparison matched **14/14 Day** hashes. **Sponza failed exact historical equality on 3/9 views.** A repeat of the original observer reproduced only 5/9 of its own historical hashes. The [fresh paired comparison](../../logs/pre_editor/bistro-night/pairedReadbackS/comparison.json) differed at 6,830 of 18,662,400 HDR pixels. After AgX rounding, 313 pixels differed by one level and none by more. Temple has displayed-image evidence only.

## Remaining differences and dependencies

* The supplied frame is a single 1200 × 675 image. Its exact camera, source revision and color pipeline are unavailable. There are residual shifts around bulbs, cables and narrow edges. The brightest surfaces retain limited SDR color and detail.
* The exterior has curtains, reflective glazing and lit trim. It has no complete illuminated interior behind each window. The sky is black and parts of the distant perimeter receive little light. Adding plausible interiors or sky illumination requires a separate art and lighting decision.
* The brick, plaster, stone, wood and metal use existing PBR textures and surface normals. Normal mapping cannot change silhouettes or create true displacement. Thin cutouts and open, single-sided shells remain possible sources of leakage and light loss. Surface charts can leave visible boundaries.
* The solution is static, finite and primarily diffuse after the first hit. An equal-area aperture cannot recover every occluded shape. The reflection hierarchy uses a coarse opacity representation for secondary cutouts and cannot reflect another reflection. Caustics, glossy-to-diffuse paths, dynamic transport and live rebaking remain separate dependencies.
* The successor remains unstarted. Frame time, storage, interactive resource transitions, large-scene generalization and motion across additional content still require qualification after visual review.

## Look around

1. Run [Open-Review.cmd](bistro_night/Open-Review.cmd) on the review machine. It loads [Bistro Night.geproject](<../../runtime/LocalRelease/GEngine Showcase/Bistro Night.geproject>) with the ordinary [Release x64 Editor](../../bin/Development/Release/GEngineEditor/GEngineEditor.exe). The launcher uses a private workspace. Wait for the full scene and input to become available. A cached card or partial loading view is unsuitable for judging lighting.
2. Inspect the scene at **High Fidelity**, 1920 × 1080 physical pixels, 4× MSAA, 16× anisotropic filtering, Full textures, full exterior geometry and High shadows with the Contact Hardening filter. Check the individual settings if the profile reads Custom. The calibrated view uses **Filmic** at +8 EV, shown as 25,600% exposure. Keep the optional inspection light off. The initial workspace sets a fixed scene resolution. The Editor can scale that image to the available panel.
3. In Edit mode, search the Hierarchy for **Night |**. Select a camera and use the viewport camera menu → **Camera Actions → Pilot Camera**. Escape cancels the pilot and leaves the camera alone. Stop Piloting keeps a changed pose. **Night | Cafe** returns to the reference composition after free navigation.
4. Open [the gallery](bistro_night/gallery.html) locally in a browser. Drag the divider or choose side by side. Use the arrow keys for adjacent views and F for full screen. Full-size PNGs and linear EXRs are linked. The gallery reads local files. Keep the review workspace and the supplied reference in place.

| Where to look | What to check |
| --- | --- |
| [Café](bistro_night/gallery.html#bookmarks-cafe) | Compare the registered NVIDIA view, the color and positions of the strings, the balcony light, storefront, arch, shadows and paving. Switch the reference to Cycles without moving the camera. |
| [Upper masonry](bistro_night/gallery.html#bookmarks-masonry), [apartments](bistro_night/gallery.html#bookmarks-facade), [arch](bistro_night/gallery.html#bookmarks-arch) | Check the brick courses, recesses, curtains and shaded floors. The apertures in this exterior have the original materials. |
| [Café windows](bistro_night/gallery.html#bookmarks-glazing), [under the awning](bistro_night/gallery.html#bookmarks-canopy), [window track](bistro_night/gallery.html#track-pan08) | Check placement, width and motion of reflected lights across the panes. The 36 cm track has 17 positions including the center and five matched offline views. |
| [Scooter](bistro_night/gallery.html#bookmarks-scooter), [chrome](bistro_night/gallery.html#bookmarks-metal), [oblique paving](bistro_night/gallery.html#bookmarks-paving) | Inspect the rear tire, stand, shadows under chairs, rough highlights and the change in surface detail at grazing angles. |
| [Bookshop](bistro_night/gallery.html#bookmarks-bookshop), [pharmacy](bistro_night/gallery.html#bookmarks-pharmacy), [earlier route](bistro_night/gallery.html#legacy-legacyshow) | Look at the signs, color cast, dark areas, off-axis façades and transitions away from the showcase. |
| [Experiments](bistro_night/gallery.html#studies-terrace) | Inspect the controls for direct light, diffuse bounces, reflections, normals, individual fixtures, contact detail and stale edits. |

## What changed

[The editable scene](<../../runtime/LocalRelease/GEngine Showcase/Assets/Scenes/Bistro/Bistro Night.gescene>) contains 1,296 exterior instances and 21 scene cameras. It shares the original 3,025 geometry, texture and material inputs. [Two complete strings and five slot assignments](../../logs/pre_editor/bistro-night/rigged/layout.json) were adjusted in scene space to match the Owner frame. These placements and the camera are reconstructions.

The new [GELM](<../../runtime/LocalRelease/GEngine Showcase/Assets/Directional Lightmaps/Bistro Night.gelm>) and [GEHF](<../../runtime/LocalRelease/GEngine Showcase/Assets/Directional Lightmaps/Bistro Night.gehf>) belong together. The 132 emitting regions come from the scene's 160 connected luminous components. All regions participate in visibility and transport. No daytime data, analytical fill, environment map or per-camera adjustment contributes. The black world follows the [Bistro distribution's night guidance](https://github.com/mmp/pbrt-v4-scenes/tree/master/bistro). Highlights on unlit window materials come from scene lights and reflections.

The renderer gained a versioned emissive-surface lighting layout, validated per-side addressing, finite-aperture GGX shading, directional diffuse bounce response and off-screen reflection queries. The Editor gained Filmic in its existing tone-mapping controls and a neutral diagnostic for edits that invalidate a bake. [Source and artifact identities](../../logs/pre_editor/bistro-night/candidate.json) include the full change list. The [research note](bistro_night/RESEARCH.md) explains the tradeoffs and measured controls.

## Editing without disturbing the comparison

Use the commands below in [the review tools folder](bistro_night/). They use the installed local Python environment. To revisit a draft, use **File → Project Browser → Open Project** and select its descriptor. Keep the original scene and its lighting together if you want to reproduce the comparison.

1. Close the Editor, then run `Open-Review.cmd edit Terrace`. This creates a new **Bistro Draft Terrace** project and scene. They initially reference the reviewed lighting and the original assets. Choose a fresh short alphanumeric label for each draft. The command opens the new project in the same Release x64 Editor.
2. Camera changes leave the static solution valid. To edit a lamp, move a complete fixture or string instance. Its emissive geometry moves with it. A placement or surface change invalidates the lighting. Undo restores it when the inputs match again. The neutral unlit diagnostic uses 0 EV while the authored camera retains +8 EV.
3. To **save a changed layout**, set **World Settings → Rendering → Lighting Quality → Standard** in the draft. Save and close. This permits saving the unlit edit. It does not recover quality or supply new lighting. Run `Rebake-Edit.cmd "Bistro Draft Terrace" Terrace02 check` to validate the saved exterior without baking. Remove `check` for a new offline solve. The resulting **Bistro Night - Terrace02** project uses its own lighting files. This is a long offline job. It checks for at least 32 GiB free on C before starting and maintains the 20 GiB floor.
4. `Open-Review.cmd check` verifies the original recorded installation, reviewed scene and payload, shared assets, evidence and source files. It reports later changes and leaves them in place.

The [rebake recipe](bistro_night/rebake.py) accepts existing model instance transforms, the original hierarchy and layer visibility, existing Bistro material assignments and cameras. It expects the black Night world, original detail and shadow settings, and one primary camera. Arbitrary scene imports, new emitters, animation and incremental relighting need further work.

[Saved draft evidence](../../logs/pre_editor/bistro-night/savedTrialB/results.json) covers moving a whole string, the stale High Fidelity save guard, saving the unlit edit and the corrected exposure. A geometry export of the edit moved eight lamps by about 0.512 m and left the other 124 fixed. The full review solve used the reconstructed Night scene. The present drive has less than the 32 GiB needed to start a new solve. A second full bake of a user edit has not been run.

## Release identity and scope

The [Visual Studio 2022 solution log](../../logs/pre_editor/bistro-night/buildResident.log) records an ordinary Build with dependency reuse. The corrected Editor SHA-256 is `64a15ed035a1b6774f361b57311601b9d3ad29880bf151234915a1cc40b5d690`. The [intake](../../logs/pre_editor/bistro-night/entry/record.json) distinguishes the executable present before Night from the earlier historical receipt. The checks bind all 304 installed assets to the current source manifest. [The review manifest](../../logs/pre_editor/bistro-night/candidate.json) records the installed files, baked product, source and local evidence. [The publication record](../../pre-editor-checkpoints/bistro-night-integrated-checkpoint.json) identifies the source and report snapshot separately. Generated scenes and lighting, licensed assets, local screenshots and video remain on the review machine.

The work stops at the research checkpoint. The [Bistro qualification supplement](gpu_residency/BISTRO_QUALIFICATION.md), [residency requirements](GPU_MEMORY_ARCHITECTURE_OWNER_REVIEW.md), previous performance and scalability targets, responsiveness and scene transition checks remain in force. The [interim progress report](bistro_night/PROGRESS_REPORT.md) is a historical snapshot. No graphics API change or Phase 43 approval is part of this delivery.
