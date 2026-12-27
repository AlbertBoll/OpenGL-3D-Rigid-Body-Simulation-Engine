# Stage 3C-R3C · Sponza Night High Fidelity reference

**Stage 3C is OPEN and UNPUBLISHED.** The research bake and the complete-field Editor run succeeded. The final 60 FPS objective and production acceptance remain open. Only Sponza Night was generated. The canonical Showcase project retains its original lighting.

[Open the local comparison viewer](stage3c/sponza-night/index.html) · [Original entry](stage3c/sponza-night/entry-A.png) · [Q6 hybrid entry](stage3c/sponza-night/entry-B.png) · [Q6 forward exact entry](stage3c/sponza-night/entry-F.png)

**Visual result.** Against three source-matched Cycles images, Q6 lowered mean absolute RGB error by **58.1% on the common display transform** and **52.1% in scene-linear space**. It was closer at 90.76% of pixels. These numbers describe these three views and renderer conventions only.

**What changes.** Light returned from the stone and tile is warmer. The fountain recess, columns and floor are easier to separate in the entrance. Upper masonry loses much of its cool ambient lift. Some very dark grilles and trim lose separation. There is a thin bright mark on the upper wall in the hybrid view that disappears in forward exact.

**What it costs.** The complete field ran at 69.09 FPS on the 45-frame route and 48.42 FPS at the west window. In the broader matched workload, 233 of 605 Q6 frames exceeded 16.67 ms. The first active hybrid observation was 20.16 s after the scene request. These are uncapped measurements from one laptop.

## Inspect in the ordinary Editor

From `C:\dev\GEngine-pre-editor`, run the [launcher](../../../Open-Sponza-Night-Reference.cmd) once.

```powershell
.\Open-Sponza-Night-Reference.cmd
```

1. In the Sponza folder of the startup sandbox, open **Sponza Night** for the authored scene. Use **Sponza Night Q6** for the complete field. Switch between those two cards in the same Editor. Leave the project unsaved to preserve the comparison.
2. In Q6 wait for **Hybrid reflections active** in Lighting. During preparation the scene can be visible with only live lighting. The log must say `Mixed surface active. 23708569 measured sites of 23708569. Complete` and `Mixed radiance active, 224 probes`. A preparing state, a fallback or an exact provider does not establish that the hybrid is active.
3. Pilot `PhysCamera003` for entry, `PhysCamera001` for courtyard and `PhysCamera005` for the low arcade. Compare at EV 0. The [viewer](stage3c/sponza-night/index.html) also supplies fixed camera pairs, a movable split, native pixels and direct PNG links. Use **Q6 / Exact** to isolate the P3 approximation on the same field.

The launcher selects the retained R3B-P3 ordinary Release x64 Editor and sets `GENGINE_MIXED_GLOSS=hybrid` locally. It checks the Editor, both scene and lighting files, process conflicts, free disk, host memory, commit and device headroom. Its `--verify` option stops before launch. Editor admission still applies. The saved 30 FPS cap remains in place. Forward exact remains available with the existing `GENGINE_MIXED_GLOSS=0` selection. Unset or `queue` selects queued exact. The [isolated project](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/Review/) has its own ID. The original Night document is byte-identical to Showcase. Q6 adds three view keys, `directionalLightmap`, `lightingQuality` and `lightingSha256`. The entity IDs, transforms and other settings match.

**Actual provider and generation** · R3B-P3 hybrid, non-diagnostic GELM0008 + GEHF0002, Q6 `5062652ca77cd2b6c6a3f658819eb3ae38f915bea19a492da54583659ead5466`. [Project and Release hashes](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/inspection.json) · [Active scene log](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/editor-4b8bktta/series1/scene.log)

## Images and visual findings

**A** is the original Sponza Night lighting, **B** is complete Q6 with hybrid reflections, **F** is complete Q6 with forward exact reflections and **C** is an independent Cycles render. The Editor panels use actual RGB readbacks including the construction grid where visible. The Cycles comparison pairs use the two renderers' scene-linear outputs before the Editor grid, through the same PBR Neutral and sRGB transfer at EV 0. No exposure fit, grading, crop or geometric warp was applied.

| Matched view | Authored A | Q6 hybrid B | Q6 exact F | Independent C |
| --- | --- | --- | --- | --- |
| Entry | [A](stage3c/sponza-night/entry-A.png) | [B](stage3c/sponza-night/entry-B.png) | [F](stage3c/sponza-night/entry-F.png) | [C](stage3c/sponza-night/entry-C.png) |
| Courtyard | [A](stage3c/sponza-night/courtyard-A.png) | [B](stage3c/sponza-night/courtyard-B.png) | [F](stage3c/sponza-night/courtyard-F.png) | [C](stage3c/sponza-night/courtyard-C.png) |
| Low arcade | [A](stage3c/sponza-night/arcade-A.png) | [B](stage3c/sponza-night/arcade-B.png) | [F](stage3c/sponza-night/arcade-F.png) | [C](stage3c/sponza-night/arcade-C.png) |
| Upper gallery | [A](stage3c/sponza-night/gallery-A.png) | [B](stage3c/sponza-night/gallery-B.png) | [F](stage3c/sponza-night/gallery-F.png) | — |
| Roof and floor | [A](stage3c/sponza-night/atrium-A.png) | [B](stage3c/sponza-night/atrium-B.png) | [F](stage3c/sponza-night/atrium-F.png) | — |
| West window | [A](stage3c/sponza-night/west-A.png) | [B](stage3c/sponza-night/west-B.png) | [F](stage3c/sponza-night/west-F.png) | — |
| Second window | [A](stage3c/sponza-night/second-A.png) | [B](stage3c/sponza-night/second-B.png) | [F](stage3c/sponza-night/second-F.png) | — |
| Angled grille | [A](stage3c/sponza-night/oblique-A.png) | [B](stage3c/sponza-night/oblique-B.png) | [F](stage3c/sponza-night/oblique-F.png) | — |
| Standing lantern | [A](stage3c/sponza-night/lantern-A.png) | [B](stage3c/sponza-night/lantern-B.png) | [F](stage3c/sponza-night/lantern-F.png) | — |
| Floor and drain | [A](stage3c/sponza-night/floor-A.png) | [B](stage3c/sponza-night/floor-B.png) | [F](stage3c/sponza-night/floor-F.png) | — |

### What the Editor images show

* **Architecture and indirect light.** At entry the relief, the left side of the near pier and the floor receive a pronounced amber tint. The deep window recess stays dark. Across the full entry view mean linear luminance Y rises from 0.3295 to 0.3573. The courtyard rises from 0.3677 to 0.3989. In the roof view Y falls from 0.2127 to 0.1971. The different signs are consistent with replacing diffuse environment fill by local sky visibility and bounced light. A/B changes diffuse lighting and spatial reflections together, so these are combined effects.
* **Arches, shadows and contacts.** The upper arcade faces and the sides of the capitals become darker and less gray. The soffits and joints near lamps show more color from the adjacent stone. In the low arcade the red door remains distinct, though the plaster and neighboring stone are closer in hue. The original and Q6 keep the bright areas characteristic of these authored unshadowed points. Inspect the feet of the entry columns and the tile seams at native size. The numerical contact tests below address continuity. They cannot establish that every contact shadow is physically correct.
* **Reflection depth.** The reflected opposite arches are legible through the west grille in both views. Metal highlights change from speckled cool flecks to warmer bands. The second window retains the small bright reflection at right. In its originally dark pixels (Y < 0.01) the mean drops from 0.0040 to 0.0032. Some of the dark bars merge into their backing. The angled view retains reflected masonry behind the bars. The floor shows broad, warmer variations over the rough tiles and joints, with less blue-gray fill. Its full-frame mean rises from 0.1759 to 0.2101. There is little sharp mirror detail on that floor.
* **Visible fixtures.** The standing lamp keeps its bright lower face and dark frame. Its gray side panes turn amber. The light and the smaller lamps remain in the arcade. On the standing view, originally low pixels (0.01 ≤ Y < 0.05) rise from 0.0176 to 0.0345. This matters locally even though the mean of the whole view falls slightly.

### Hybrid versus forward exact

Across the ten native stills the A/B mean absolute RGB difference ranges from **6.24 to 14.29** display codes on a 0–255 scale. B/F ranges from **0.00093 to 0.03359**. The small means hide localized defects. At **(1395, 42)** from the top left in [roof B](stage3c/sponza-night/atrium-B.png), a thin bright streak descends from the upper moulding. It is absent in [roof F](stage3c/sponza-night/atrium-F.png). This view has 534 pixels above 20 codes of absolute difference in any channel, 21 above 80 and a maximum of 164. Entry peaks at 11, the floor at 5 and the lantern at 19. This comparison isolates the reflection path with an identical packet. It does not identify the individual shader operation responsible.

Open [the roof comparison](stage3c/sponza-night/index.html#atrium/BF), select **Locate peak** and press Space to alternate providers. The ring is a viewer overlay. The PNGs are unchanged.

Reflected-eye alpha coverage matched for the three grille views. Relative RGB L1 on covered linear pixels was 0.00705% at west, 0.00903% at the second and 0.00394% at the angled window. The second window's 1,629 partially covered pixels reached 0.07764% aggregate error. In two successive movement intervals the change in signed B minus F display residual exceeded 20 codes at 50 and 46 pixels at west, and 0 and 1 at the lantern. These short glides cannot rule out longer-term flicker. [All per-frame differences, dark bins and repeats](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/editor-4b8bktta/images.json) · [Camera registrations](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/views.json)

### Independent Cycles comparison

This limited check uses entry, courtyard and low arcade from the original Showcase project. The [source check](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/cycles-yth0x9ca/source.json) covers all 392 input hashes, all 405 material assignments, world transforms and local triangle position digests, UV and authored tangent use through the existing [snapshot translator](../../../tools/irradiance_bake/snapshot.py), the 24 active lights and the Night Bridge panorama. The [reference driver](../../../tools/sponza_reference/cycles_native.py) consumes no packet, probe or Editor radiance. Each camera uses the original transform, vertical field of view, clipping planes and EV 0. Linear 32-bit ZIP EXRs are kept alongside the matched PNGs.

**Conventions and limits.** Blender 4.5.17 CPU Cycles uses 256 fixed samples per pixel at 1,920 × 1,080, six total path bounces, diffuse and glossy limits of six, up to 64 transparency events, a box filter, no direct or indirect clamping and Open Image Denoise. The latter may smooth fine texture and noise. These path bounces are different from six diffuse field updates. The comparison uses the native albedo, metal, roughness, normal and transparency inputs. Cycles uses Principled BSDF sampling and ray visibility. GEngine uses its own BRDF, mip and anisotropic filtering, shadow maps, surface interpolation, explicit reflected views and the hybrid probe path. The two integrations can differ at silhouettes, normal-map highlights, transparency and occluders.

The retained point conversion uses power `4π × 80 × authored intensity`, Linear Light Falloff and a smooth range window. Authored point shadow flags stay off. Blender's light units and falloff implementation, sun disk, ray shadows and specular lobes can differ from native direct lighting. Mesh-light sampling is disabled on the lamp proxies and orphan swatch. They retain visual emission on camera and singular rays without a diffuse predecessor. This prevents an extra diffuse light from the lamp shells. The runtime reconstructs emissive terms separately for its own reflection path. Those specular conventions differ. The camera sees the separate sky display gain, while the world supplies incident illumination at the authored IBL gain.

The source has 22 point lamps of intensity 0.3 and range 9 m with fading from 4.5 m. The directionals are 0.3 shadowed and 0.13 unshadowed. This is a bright, warm authored night interior. All three panels use the same exposure. No setting was adjusted to make the scene darker.

The following errors compare each provider to C using all 2,073,600 registered pixels in each view. Display differences are mean absolute errors per RGB component in 8-bit code values. Linear errors use the corresponding raw RGB at the same pixels. The last column counts pixels where the mean of the three absolute linear RGB errors is lower in B. Ties count for neither side.

| View | Display A | Display B | Linear A | Linear B | B closer |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Entry](stage3c/sponza-night/index.html#entry/BC) | 11.874 | 5.130 | 0.06352 | 0.03167 | 87.53% |
| [Courtyard](stage3c/sponza-night/index.html#courtyard/BC) | 12.139 | 4.497 | 0.07442 | 0.03265 | 93.69% |
| [Low arcade](stage3c/sponza-night/index.html#arcade/BC) | 10.640 | 4.899 | 0.06826 | 0.03436 | 91.05% |
| Equal view mean | **11.551** | **4.842** | **0.06873** | **0.03289** | **90.76%** |

The rectangles were chosen on A and B before seeing C. Each value below is mean scene-linear Y, using Rec.709 weights. The regions include edges and more than one material. They illustrate the full-frame measurements.

| Region | A | B | C |
| --- | ---: | ---: | ---: |
| Entry tiles | 0.1759 | 0.2369 | 0.2392 |
| Entry column foot and adjacent floor | 0.1867 | 0.2101 | 0.2293 |
| Lion face | 0.1854 | 0.1997 | 0.1927 |
| Dark recess to the right | 0.0048 | 0.0124 | 0.0214 |
| Courtyard upper wall | 0.0802 | 0.0426 | 0.0468 |
| Courtyard center aisle | 0.1659 | 0.2211 | 0.2172 |
| Courtyard lit vault | 0.8934 | 0.9380 | 0.9871 |
| Arcade upper arch | 0.1337 | 0.1049 | 0.1084 |
| Arcade red door | 0.0734 | 0.0805 | 0.0896 |
| Arcade plaster vault | 0.6827 | 0.6491 | 0.6810 |
| Arcade hanging fixture | 0.2834 | 0.3180 | 0.3473 |

The strongest gains are in the entry tiles and the contrast between the upper court and the aisle. At entry the mean red and blue components on the full image move from 0.548 and 0.131 in A to 0.634 and 0.109 in B, close to 0.663 and 0.114 in C. This supports the warmer color bleeding seen in the broad view. On the lion the Q6 luminance rises slightly above C. In the dark recess the jamb becomes visible, but C has more grille detail. Above the courtyard doors, B and C both resolve the structure behind the arched grilles. The bright vault is still dimmer in B.

In the arcade, Q6 brings the warm lamp sides and the shaded arch closer to the reference. The red door and the back wall retain texture. Cycles shows finer mortar contrast and a brighter lamp. The vault is a useful counterexample. Q6 lowers its mean absolute RGB error from 0.05791 to 0.03053 but pushes mean absolute Y error from 0.02034 to 0.03222. Its hue improves while luminance is too low. Mean Y across the three whole Q6 frames is 4.5% to 5.6% below C.

**Bright fixtures.** In the separate standing view the underside box rose from Y 5.587 to 10.800, with forward exact at 10.806. This motivated a follow-up on the left lamp in the registered low arcade. In a small bright interior patch (x 35–44, y 236–242), mean Y was 13.455 in A, 25.479 in B, 25.501 in F and 27.524 in C. The broader underside rectangle (x 10–67, y 229–251) gave 3.760, 6.785, 6.789 and 7.334. The tone mapper makes those lower faces appear nearly white. The corresponding linear differences are real. Both checks and the source audit support a stronger return from the lit enclosure. The independent view does not directly measure the separate standing camera.

**Cost and registration.** One supervised CPU process rendered the three views in 2,776.14, 4,855.00 and 4,762.72 seconds respectively. Total elapsed time including setup was 12,425.91 seconds (3 h 27 min 6 s). It waited until physical headroom exceeded 5.5 GiB. The launch check also required over 14 GiB commit, over 32 GiB disk with pending writes covered and 3,300 MiB GPU free. The renderer alone had a working-set ceiling. Observed peak resident was 4,590,690,304 bytes and private 9,739,354,112 bytes. Minimum free physical was 844,775,424 bytes, free commit 21,357,125,632 bytes, disk 51,983,245,312 bytes and GPU 7,616 MiB. Exit was clean. The largest absolute view-projection element difference from the corresponding Editor frame was 0.00000195.

[Entry EXR](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/cycles-yth0x9ca/entry.exr) · [Courtyard EXR](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/cycles-yth0x9ca/courtyard.exr) · [Arcade EXR](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/cycles-yth0x9ca/arcade.exr) · [Render settings](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/cycles-yth0x9ca/job.json) · [Resource record](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/cycles-yth0x9ca/exit.json) · [Cross-renderer metrics](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/editor-4b8bktta/external.json) · [Region coordinates and measurements](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/editor-4b8bktta/regions.json)

## Actual complete-field runtime

One uncapped SDL/OpenGL session used the retained instrumented P3 Release Editor on the RTX 3070 Laptop GPU (8,192 MiB, driver 610.88). The scripted order was original → Q6 hybrid → Q6 forward exact → Q6 hybrid → original. There was no additional ordinary Editor measurement run. The ordinary executable and the observer have separate identities and the same measured renderer, core and staged assets. No renderer, shader, algorithm, quality setting, frame cap, project installation or accepted lighting resource was changed.

The observer verified 1,920 × 1,080 native resolution, 4× MSAA, 16× AF, EV 0, the High shadow setting and the live 4,096 directional profile. Across 743 matched playback positions the camera, projection parameters, visibility and quality matched. Depth submission counts differed in 656 positions for draws and 237 for triangles. Shadow draw, dirty and masked counts matched. Sixteen matched B/F captures also checked reflected projection and proxy records. The camera matrices of A, B and F were byte-identical for each registered shot.

Frame times are differences between consecutive uncapped frame starts. FPS is 1,000 divided by the mean in ms. Warm-up, grabs, drain and transition frames are separate. No timed tail was discarded. The mixed sequence includes each of the 605 common timed poses once, in schedule order. Its weighting depends on these views. Percentiles are empirical, especially with 24-frame blocks.

| Workload | n | A FPS | B FPS | B mean ms | p95 | p99 | max | >16.67 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Matched sequence | 605 | 196.75 | **66.63** | 15.01 | 21.01 | 21.61 | 22.80 | 233 |
| Entry | 80 | 187.80 | 71.40 | 14.01 | 15.38 | 15.66 | 16.12 | 0 |
| Continuous route | 45 | 186.13 | 69.09 | 14.47 | 15.63 | 16.03 | 16.04 | 0 |
| Courtyard | 24 | 125.68 | 56.64 | 17.65 | 19.12 | 19.39 | 19.47 | 20 |
| Upper gallery | 24 | 104.36 | 51.48 | 19.43 | 21.28 | 21.44 | 21.48 | 24 |
| Low arcade | 24 | 181.90 | 65.86 | 15.18 | 16.39 | 16.49 | 16.52 | 0 |
| Roof and floor | 24 | 134.09 | 55.91 | 17.89 | 18.64 | 18.91 | 18.99 | 23 |
| West window | 48 | 172.05 | 48.42 | 20.65 | 21.60 | 22.27 | 22.75 | 48 |
| Second window | 48 | 252.21 | 61.13 | 16.36 | 17.31 | 17.54 | 17.63 | 15 |
| Angled grille | 48 | 182.38 | 55.95 | 17.87 | 19.04 | 20.93 | 22.50 | 45 |
| Lantern | 48 | 348.85 | 108.39 | 9.23 | 10.32 | 10.41 | 10.46 | 0 |
| Floor | 48 | 350.93 | 111.17 | 9.00 | 10.58 | 10.75 | 10.83 | 0 |
| West glide | 24 | 165.94 | 48.31 | 20.70 | 22.04 | 22.64 | 22.80 | 24 |
| Second glide | 24 | 211.98 | 60.14 | 16.63 | 18.34 | 18.37 | 18.37 | 10 |
| Angled glide | 24 | 182.32 | 55.04 | 18.17 | 19.31 | 19.56 | 19.61 | 24 |
| Lantern glide | 24 | 297.34 | 104.59 | 9.56 | 10.27 | 10.55 | 10.62 | 0 |
| Floor glide | 24 | 323.88 | 112.48 | 8.89 | 10.51 | 10.70 | 10.76 | 0 |
| Return | 24 | 193.34 | 70.57 | 14.17 | 15.49 | 15.71 | 15.77 | 0 |

The original matched sequence took 5.08 ms mean, 8.50 p95, 9.94 p99 and 10.77 worst. The matched Q6 GPU span was 15.00 ms mean, 20.59 p95, 21.24 p99 and 22.35 worst. Forward exact at entry averaged **2.80 FPS** in eight frames (356.86 ms mean, 393.28 p95, 396.33 p99, 397.10 maximum). Readmitted hybrid averaged 70.59 FPS over 24 frames. Neither the route nor the aggregate rate demonstrates sustained 60 FPS across this scene. [Timings and per-frame samples](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/editor-4b8bktta/timing.json) · [Original clocks](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/editor-4b8bktta/passes-1.csv.clock.csv) · [GPU intervals](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/editor-4b8bktta/passes-1.csv)

### Admission, switching and retirement

* **Memory.** Before launch the host had 5,445,873,664 physical and 30,815,256,576 commit bytes free. C: had 57,800,613,888 bytes free. The board reported 7,616 MiB free. The launch guards required over 4,520,749,868 bytes in both host categories, over 34 GiB disk and at least 7,300 MiB GPU. The 1,024 MiB runtime GPU reserve stayed in force. The host minima during the run were 1,526,214,656 physical and 20,399,820,800 commit bytes free.
* **Allocation.** The pair used 1,237,467,532 GPU bytes, with 1,239,564,684 bytes at transfer peak. A projected 4× planar target used 99,565,728 bytes. The 224-probe, 40-pixel-face hybrid added 25,468,640 bytes. These sum to 1,362,501,900 resident bytes before other Editor, scene and driver costs. At initial hybrid setup the reported margin above reserve fell from 332,386,304 to 288,477,184 bytes through filtering. Active hybrid managed peak was 6,425,553,109 bytes and the smallest active device margin was 276,680,704 bytes. Peak across the whole ledger was 6,457,598,301 bytes. The independent board sampler saw a minimum of **1,238 MiB free**, only 214 MiB above reserve. These counters differ in scope and sampling cadence. Other allocations can prevent admission.
* **Delay.** The Editor's scene-presented marks were 56.68 s for original on the first load, 10.46 s for Q6 and 9.00 s for return. Cache state differs. The controller first observed Q6 presentation at 10.75 s, all draws mapped at 19.21 s and hybrid active at 20.16 s. It queued playback at 22.00 s. A pre-playback interval reached 2,568 ms. Initial and repeat probe captures took 14 GPU batches each, totaling 20.59 and 21.40 ms respectively. Those spans exclude setup, linking, filtering and waits.
* **Lifetime.** All 130 pending samples had zero mappings. All 928 mapped samples had 401 receivers. The 878 hybrid samples include preparation outside timed playback. Outgoing GPU completion and cache retirement preceded the incoming trial view on both switches. Both returns to the entry camera and hybrid reactivation reproduced the initial display and linear RGB exactly. After switching back to original, display RGB matched exactly and one linear pixel changed by 0.00003052. The final original scene had no mappings. Shutdown reported zero allocation refusals and zero managed bytes live.

[Opening events](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/editor-4b8bktta/opening.csv) · [Provider trace](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/editor-4b8bktta/provider.csv) · [Device and mapping status](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/editor-4b8bktta/actual.csv) · [Board samples](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/editor-4b8bktta/gpu.csv) · [Ledger](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/editor-4b8bktta/gpu-memory.csv) · [Clean exit](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/editor-4b8bktta/exit.json)

## Recovery and generation

The recovery inventory found no active R3C solver and no completed R3C primary or update pages. Three earlier R3A roots were diagnostic tests. Their purposes and digests are recorded in the [recovery inventory](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/recovery.json). None could supply a real parent. The retained R3A handoff, layout, surveyed source, worker, R3B format and P3 delivery were verified before the one complete solve. There is no evidence of lost computation from the earlier conversation.

During Q0 the worker completed ordinal 314, starting at site 20,578,304, but the controller received Windows error 13 opening its newly renamed completion marker. Both processes stopped. Ordinals 0–313 were already published. The [recovery receipt](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/q0-314-recovery.json) binds those predecessors and the job, worker log, marker, request and FP32 payloads for 314. The original publisher accepted that interval. The resumed controller reverified 315 pages and scheduled only 315–361, the last 47. The correction retries opening the marker for up to ten seconds. It does not retry computation or publication. **Zero completed pages were recomputed.** The interrupted controller, failure log and one-time recovery code remain available. A separate initial readback utility compilation failed on a type declaration. The corrected utility built in a fresh directory. Both build logs remain local.

The [resident wrapper](../../../tools/sponza_reference/resident.inl) keeps the verified complete Embree world and grid for one pass per process, plus the sky integration table for Q0 or the whole immutable prior RGB field (284,502,828 bytes) for an update. The build uses the pinned worker translation unit and flags, including `/fp:precise`. The wrapper changes the lifetime of the invariant allocations and the request loop. The transport kernels remain unchanged. The restart required a second Q0 process. An exclusive writer handle, share-read locks, bounded site windows and [R3A checkpoint verification](../../../tools/surface_transport/checkpoint.py) protect inputs and output. Publication uses the established `Pages.publish` and complete previous-root checks. [Run log](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/generation.log) · [Worker build](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/resident/build.json) · [Recovery instructions](../../../tools/sponza_reference/README.md)

### Identity and coverage

| Input | SHA-256 |
| --- | --- |
| Original Night scene | `223693e500cd1177de603552a853c065a5e207ed14e55e91eb76459fa03697e3` |
| Transport domain | `c314d84872e524f8762164e5cf69145c7281eeb6f192535a5a6a1adf9d8e0de3` |
| Source ownership | `045c7a5bfffbe56985f992ddbcae7265233185a9cee0b6b4582516d32c6d023a` |
| Layout | `88f954f398c31a8c653e24781a30b2ea842c790f3d02239d84d615200002969e` |
| [R3A layout CSV](stage3c/R3A_SPONZA_NIGHT_LAYOUT.csv) | `d4dd8b3d604590d39643c8cd1aaad061708c9586962ce7cc092212b4e58b7c57` |
| R3A kernel build | `5bcc8aafe77c1fb34781732da54faa700a460d9a76f61603ca1f9d64b90e8aeb` |
| R3C resident build | `61f70678f3a45af29a3c88596248695fb970a1d59756c8d2d707fa9c8f4f5ab6` |
| R3B-P3 Release receipt | `ffe3d835b488f3f0aa77692f4ea95c253cf61be9196f5e7dff041acc4e043b0b` |
| Ordinary Editor | `95636cdd06a7aa103ca617306584f3c207c4a8e1ccfd0df9a323b899dcb39ec8` |
| Measured Editor | `190a5c9107ad421c3a230c55b74e7668179794d10207c5c5a5c314904f1c875d` |

The 392 reviewed inputs cover 115 instances, 108 models, 28 materials and 405 draws. The full 3,747,018-triangle world includes 3,738,878 receiver triangles and all 8,140 transparent overlay triangles. **401 eligible draws, 3,739,188 oriented sides, 22,956,322 base sites and 752,247 CTL1 contact sites** give **23,708,569 addresses** per generation. Each of the seven roots authenticates 362 contiguous pages, 361 of 65,536 sites and one of 50,073. Each update reads Q0 and the complete preceding generation. The following hashes identify the root records. [Seven-root receipt](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/roots.json) · [All FP32 pages](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/field/) · [Execution receipts](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/execution/)

| Pass | Samples per site | Kernel seconds | Authenticated root |
| --- | ---: | ---: | --- |
| Q0 | 2,048 sky | 2,734.57 | `d93924cc53feb6e9bab6a52651841ad82706b7ce9af0cd28c47381d751642a02` |
| Q1 | 512 | 1,167.22 | `c66d9e943d0199bb9376377ff08bd70a16809f8587617a1fc95b5c1c8c48643b` |
| Q2 | 512 | 1,153.81 | `e3e37ea70fe4b4fe61e185bdc3849bb8781884965fb3b0f06dc8d880025bba94` |
| Q3 | 512 | 1,141.27 | `6d7d53584241b564cb7d9049f0320528f59e538d8985fafcbc44a5bb5396c457` |
| Q4 | 512 | 1,140.13 | `7bee9351189212ffb32f90d62dffaa12220f675853c7e8623fa9246d26007ac8` |
| Q5 | 512 | 1,127.39 | `64c79ad69cddc49f83c845e7edc96dbc4c221176082f391df7d7ae2529492cf6` |
| Q6 | 2,048 | 4,478.63 | `5062652ca77cd2b6c6a3f658819eb3ae38f915bea19a492da54583659ead5466` |

The retained sky quadrature gives up to 48,555,149,312 primary candidates before the kernel's acceptance tests. The six-update schedule covers 109,249,085,952 cosine samples, including the allocation for degenerate sites. The workers recorded **71,758,165,225 hits outside the current base range**, including 31,892,407,838 in Q6. There was no page-local parent, lifted pilot, synthetic fill or sampling reduction.

### Time and resource requirements

The first job began at 16:24:30 UTC on 23 December 2026 and the linked receipt completed at 20:09:32 UTC. Elapsed time was **13,502.66 s (3 h 45 min 3 s)** including the marker interruption, reauthentication, supervision and waits. Worker process time totaled 13,257.89 s and logged page kernel time 12,943.03 s. These are elapsed durations, excluding later field checks, encoding, Editor and Cycles. [Cost and guard records](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/cost.json)

| Resource | Observed or reserved bytes |
| --- | ---: |
| Physical total / free at first job | 16,540,860,416 / 4,852,260,864 |
| Commit limit / free at first job | 49,837,232,128 / 30,947,237,888 |
| Per-worker forecast plus free margin | 3,849,661,228 + 671,088,640 |
| Peak worker resident / private | 2,869,526,528 / 1,342,025,728 |
| Lowest observed physical / commit free during solve | 1,484,800,000 / 28,709,781,504 |
| Disk free at entry / minimum during solve | 66,857,693,184 / 62,483,226,624 |
| Initial pending-write forecast | 6,730,854,730 |
| FP32 payload across 2,534 pages | 3,983,039,592 |

Each launch recomputed remaining FP32 bytes, two packet allowances, 256 MiB for metadata and allocation and 4 MiB for a failed window. Existing files already counted against actual free space. The guard required at least 32 GiB and at least 24 GiB plus pending writes. The supervisor checked physical and commit free above 600 MiB and disk above 24 GiB while processing. The 20 GiB volume floor and 1,024 MiB GPU reserve remained in effect.

## FP32 field and source ownership

The two standalone directionals and 22 points remain live analytic lights, with their authored shadow flags, range and colors. Q0 supplies their response to the diffuse recurrence. The mixed runtime supplies sky and indirect terms on mapped receivers while retaining live direct lighting, material response and the existing reflection owners. The 22 emissive lamp skins are paired individually with the point lights. A two-triangle material swatch remains visible-only. There are zero independent finite emitters and zero finite-source contributions. Visible emission appears once in outgoing radiance. Night Bridge uses yaw −55°, sky 0.48 and illumination 0.32.

The [read-only kernel check](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/kernel.json) reproduced analytic and outgoing values at every address, including 13,237,860 tested shadow legs, 76,314,264 positive light legs and 8,624 emissive sites. The maximum outgoing residual against `diffuse reflectance × Q6 + emission` was zero. The checker also evaluated three existing samples per page in each update, 6,516 in all, directly against the retained kernel and complete parent. Every check matched. These checks wrote no replacement pages.

All [FP32 signals](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/field-audit.json) were finite and in range. Q0 reached 466.36838 and Q6 reached 497.31259 on lamp glass. Sky peaked at 0.554499, indirect at 88.20355 and outgoing at 294.06436 on the bulb material. The 34 zero-normal sites of the original geometry stayed zero. One additional downward-facing metal-door address, 3,856,094, remained black through all stages. Coverage is established by the page records and occupancy flags, independent of brightness.

* **Directional moments.** Sky and indirect maximum vector length was 1.00000024 in FP32. Neither had a negative minimum projection onto the surface normal or a nonzero direction at zero energy. Sky had 11,447,768 zero-energy addresses and indirect had 909,604.
* **Contact transitions.** All 8,523 shared CTL1 edges matched, 230,121 RGB components per field for sky, indirect and outgoing. Sampling Q6 at ±1 µm on the same triangle gave a mean maximum-channel difference of 0.00000650 and peak 0.00026321 across 62,812 shared-edge probes. Across 117,432 exterior transitions those were 0.00000332 and 0.00014639. These tests allow genuine gradients across the offset.

### How much Q6 still changes

Absolute change is the sum of absolute RGB component changes from the previous generation divided by the sum of the new Q. The return-only denominator subtracts Q0. Signed change allows cancellation. The percentile uses the maximum absolute RGB component change at each address.

| Update | Absolute / Q | Absolute / return | Signed / Q | p99 at site | Worst |
| --- | ---: | ---: | ---: | ---: | ---: |
| Q1 | 16.8337% | 100% | 16.8337% | 1.35289 | 87.48383 |
| Q2 | 3.7100% | 18.6328% | 3.7003% | 0.28988 | 11.23503 |
| Q3 | 1.1255% | 5.4461% | 0.9424% | 0.13913 | 5.29490 |
| Q4 | 0.6703% | 3.2116% | 0.2597% | 0.12309 | 2.95070 |
| Q5 | 0.5707% | 2.7258% | 0.0838% | 0.12102 | 2.00539 |
| Q6 | **0.4769%** | **2.2751%** | **0.0285%** | **0.09753** | **1.32275** |

Q6 changed 22,799,426 addresses. The worst change was on metal-door site 6,116,720. Q6 uses four times the preceding sample count with its own directions. The measured step includes sampling variation and interreflection. The small signed change alone cannot establish convergence or bound error against a further update. The reference stops at the requested sixth update.

## Runtime representation and reflected light

The [complete R3B packer output](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/pair/report.json) and [independent readback](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/precision.json) match the seven roots, domain, layout and ownership policy. All 362 blocks carried full occupancy. Base irradiance and reflected radiance use 16-bit components with a six-bit exponent and ten fraction bits. Signed moments use nine fraction bits and a sign. CTL1 stores FP32. The decoder checked the base codes against the original encoder, all contact words bit for bit and the invariant geometry and overlay regions against R3B. There was no out-of-domain value, hidden clamp, discarded address, zero introduced or lost, or sign change in the stored fields. The common GELM directory alone cannot identify the lighting. The companion and Q6 root do.

| Local artifact | File bytes | SHA-256 |
| --- | ---: | --- |
| [GELM0008](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/pair/Mixed.gelm) | 17,886,991 | `be7628fb82a7da9a14671b4558bd347db1dc5886c32314f3165c67bf1249158c` |
| [GEHF0002](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/pair/Mixed.gehf) | 1,219,706,708 | `81a69a73ed26d7d18514a04843c33769f6c89fd255762e62a4d74524d4932ca6` |
| GEHF body used by the scene | excludes final digest | `15025388b321a9d35dcc5e52f51264c114282b389e9f0ef3544d6e42701b0524` |

Relative L1 is the sum of absolute errors divided by the sum of absolute FP32 components in that group. Irradiance errors were **0.01831% sky** and **0.01679% indirect**. Direction errors were **0.03407% sky** and **0.03494% indirect**. Reflected radiance without emission was 0.01693% and reconstructed outgoing was **0.01690%**. The 235,542 nonzero outgoing components under 0.0001 were all retained at 0.01769% relative L1. For addresses with peak outgoing at least 10 the error was 0.01753%. For emissive skins it was 0.01743%. The largest outgoing error was 0.124939 at site 6,138,585, red 287.87494 → 287.75.

**Grazing response is less robust.** Both signs of a tangent displacement were tested per address at sin θ of 0.8 and 0.995. Near zero the shader's nonnegative directional response is sensitive to moment rounding. At 0.995 indirect relative L1 was 0.02086% overall and 1.094% on weak components. Of 142,251,414 component evaluations, 1,968 became zero and 1,611 became positive from zero, up to 0.007501. The largest individual relative error was 731 times the tiny reference value. Sky had 1,440 losses and 645 newly positive components, up to 0.000091. At 0.8 the corresponding loss/gain counts were 1,434/903 indirect and 4,356/2,199 sky. This is a derived shading discrepancy despite intact stored values.

**Spatial reflection check.** The [probe audit](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/editor-4b8bktta/radiance.json) used the 224 actual atlas centers and all 2,150,400 cube directions. The CPU comparison of FP32 against decoded backing radiance covered 2,014,364 hits, with 0.01189% relative L1 and no nonzero losses. The 154,955 hits behind overlays gave 0.01148% and 7,090 on source skins gave 0.01774%. The comparison excludes additive overlay shading and 136,036 misses. A simulated extra half-float store reached 0.01981%. This estimate is separate from the real GPU B/F comparisons above.

## Preservation and remaining limitations

The [reuse assessment](STAGE_3C_HIGH_FIDELITY_REUSE_FEASIBILITY.md), [transport handoff](STAGE_3C_HIGH_FIDELITY_TRANSPORT_GENERALIZATION_REVIEW.md), [mixed format](STAGE_3C_HIGH_FIDELITY_MIXED_RUNTIME_REVIEW.md), [reflection design](STAGE_3C_HIGH_FIDELITY_REFLECTION_ARCHITECTURE_REVIEW.md) and [P3 runtime gate](STAGE_3C_HIGH_FIDELITY_PREBAKE_RUNTIME_GATE.md) remain the prior context. Their digests and the starting project and Git identities are in the recovery inventory. P3's diagnostic measurements were excluded from the results in this review.

The reusable result is a complete local research reference. Dark and grazing precision, the isolated roof error, spatial reflection approximation, subjective color balance, activation stalls, tight GPU headroom and sub-60 views remain production concerns. The evidence covers one adapter, the supplied static scene and short motions. There was no new optimization campaign, production installation, unrelated scene generation, historical recording restoration, approval or publication.

## Disk Cleanup

The [before inventory](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/allocation-before.json), [per-file plan](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/cleanup-plan.json) and [cleanup receipt](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/cleanup.json) use allocated storage, file identities, version-control ownership, link checks and content hashes. The plan was checked again before removal. All 398 files were single-link outputs under the new research directory. No prior recordings were restored. Hardware capacity changes outside the named files are excluded from the savings.

| Removed category | Files | Allocated bytes |
| --- | ---: | ---: |
| Losslessly archived readbacks | 122 | 1,592,524,800 |
| Private derived texture cache | 118 | 3,487,305,728 |
| Private derived mesh cache | 101 | 156,110,848 |
| Private environment cache | 1 | 66,211,840 |
| Private shader cache | 53 | 3,821,568 |
| Intermediate object files | 3 | 5,156,864 |
| Gross removed | **398** | **5,311,131,648** |
| New lossless archive and manifest retained | 2 | 503,840,768 |
| **Net reclaimed after archive** | | **4,807,290,880 (4.477 GiB)** |

C: free space was **48.365 GiB** (51,931,475,968 bytes) before archiving, 47.894 GiB immediately before removal and **54.642 GiB** (58,671,726,592 bytes) after cleanup. The observed increase of 6.277 GiB includes other volume activity. Only the measured 4.477 GiB above is attributed to cleanup. At the post-removal inventory the research directory occupied 8.679 GiB, mostly the FP32 field, runtime pair and isolated inspection project. The viewer occupied another 132,124,672 bytes. Retaining independent inspection assets avoids writing through to recovery files. Future full fields, upload staging and fresh ordinary Editor caches still need their own admission checks.

The [capture manifest](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/editor-4b8bktta/captures.json) maps 122 raw buffers to 102 unique [archive entries](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/editor-4b8bktta/captures.zip). Full restoration in memory verified each digest before and after cleanup. The actual PNGs, EXRs, numerical output, seven authenticated generations, recovery jobs and logs, measurements, reviewed worker, ordinary and measured Release builds, shaders, dependencies and all accepted lighting were retained. The live project inventory check covers all 11,449 Showcase files, including Bistro Night, Bistro Day and Sponza Day. No external SSD use, no worktree removed and no salvage required (0 bytes).

| Preserved worktree | Branch | HEAD |
| --- | --- | --- |
| `C:/dev/GEngine` | `feature/imgui_editor` | `2829cfa` |
| `C:/dev/GEngine-physics` | `physics/refactor` | `8903028` |
| `C:/dev/GEngine-pre-editor` | `pre-editor/refactor` | `c964bbc` |
| `C:/dev/GEngine-rendering` | `rendering/refactor` | `9995074` |

The launcher passed `--verify` after cleanup. Scripted checks exercised 26 supported view and pair selections, all 39 native PNG links, the roof deep link, peak marker, alternate and recenter controls. The desktop automation connection was unavailable. The [Chrome headless rendering](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/viewer-check.png) checks the actual local courtyard split. There was no human acceptance run.

[Post-cleanup verification](../../../tools/sponza_reference/verify_delivery.py) checks all named removal paths, the handoff, linked page and execution records, packet, retained Release inputs, original assets, numerical summaries, camera registrations, restored buffers, viewer images and review links. The local [research folder](../../../logs/pre_editor/unified-showcase/stage3c/reference-r3c/) contains the resulting `delivery.json` with SHA-256 identities, aggregate timings and the lamp follow-up. The [tool notes](../../../tools/sponza_reference/README.md) give the repeatable check. This evidence stays local.

**Stage 3C remains OPEN and UNPUBLISHED.** No further stage was started.
