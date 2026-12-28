# Stage 3C · Sponza Night Gameplay G3

**Owner manual review pending · 27 December 2026 · Stage 3C OPEN · Phase 43 NOT APPROVED**

The editable G3 scene is installed in the ordinary Showcase project. The Release Editor restored the missing warm paving response in Silk Arcade, produced view-dependent lantern reflections beyond the Point cutoff and stayed above 30 FPS across the measured route and six cameras. The slowest interval was **25.878 ms**. The most important items for visual review are the strength and shape of the two grazing reflections, the cooler light at the base of the lamps and the range of angles at which frame detail survives.

The four principal G2 timing windows improved by 4–11%. **Lion relief regressed** to 48.56 FPS. Sustained 60 FPS remains open. The historical control omits reflected pane emission, and its grazing image error increased. Full Bistro Night travel remains outside the memory guard.

[Open the local G2 / G3 comparison](../../../tools/sponza_gameplay/g3/review.html) · [Release evidence](../../../logs/pre_editor/gameplay-g3/audit01/stock.json) · [Frame times](../../../logs/pre_editor/gameplay-g3/editor01/timings.json) · [Dynamic edits](../../../logs/pre_editor/gameplay-g3/study04/live.json)

## Ordinary Editor review

1. Close GPU-heavy applications. Launch [Open-GEngine-Showcase.cmd](../../../Open-GEngine-Showcase.cmd), or use the normal Release x64 GEngineEditor with `C:\dev\GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject`. The project starts in Sandbox. Keep the launcher's memory checks.
2. In **Content Browser → Project Assets → Scenes → Showcase**, double-click **Sponza Night Gameplay**. A stale thumbnail can still open the scene. Allow time for first-use shader compilation. The recorded cold open took 111.33 s. Leave High Fidelity lighting, Full textures, High shadows, 16× AF, 4× MSAA and the native 1920 × 1080 render size in place.
3. Use the viewport camera menu to pilot **Silk Arcade** first. Look at the lower-right stone under the warm vault, then move sideways past the curtain. In **Grazing paving**, check the pair of reflections across the grout, the narrow base gaps and the variation with the normal map. Move far enough that a lantern leaves the screen. Re-select the saved camera for a repeatable comparison.
4. In **Floor lanterns** and **Hanging lanterns**, check the posts, roof, bronze, gilt and warm spill. In **Moon Court** and **Lion relief**, compare the shadowed relief, column contacts and moonlit paving. Switch to **Free View**, maximize the viewport, right-drag and use short W presses toward the lion. Turn at the arch. In the Hierarchy, search `27` to inspect the [fixture and paired Point](../../../logs/pre_editor/gameplay-g3/editor01/point27.png) in Properties.
5. The offline viewer opens on Silk Arcade. Drag the split, use the arrow keys or select either image alone. **Grazing paving → Near projection only** isolates the extended support. **Off-screen test** shows the same paving with the fixture above the camera. The diagnostic options use the instrumented host. G2 and G3 Release images come from the ordinary Editors.

## Preserved baseline and candidate

The [entry record](../../../logs/pre_editor/gameplay-g3/entry.json) and [G2 publication report](STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G2_PUBLICATION_REPORT.md) identify the following baseline. The worktree is `C:\dev\GEngine-pre-editor` on `pre-editor/refactor`. HEAD, the local origin tracking ref and the peeled annotated tag `pre-editor-stage-3c-sponza-night-gameplay-g2-checkpoint` agree on `6a2295d5d3c8dd39dfa6de72f7eb9aeb081f8f31`. The tag object is `657562f3779f880db5f444c1090cdf374ed9d5ec`. The incoming Release SHA-256 was `3793d7fdd0e1c476137c1a830543deb88d80fe33df1a88f8704a6c4b04fd24db`.

[Visual Studio 2022 MSBuild](../../../logs/pre_editor/gameplay-g3/build05/msbuild.log) built `GEngine.sln /t:GEngineEditor /p:Configuration=Release /p:Platform=x64` with zero warnings and errors. The [337 Release products](../../../logs/pre_editor/gameplay-g3/build05/products.json) and [installation](../../../logs/pre_editor/gameplay-g3/install03/manifest.json) describe one candidate throughout the final checks.

| Local candidate | SHA-256 |
| --- | --- |
| `bin/Development/Release/GEngineEditor/GEngineEditor.exe` | `ceb5a5893d59cc3c2aeb1912257727c81e98981aac8958b1e2c3d43566bff227` |
| `Assets/Scenes/Showcase/Sponza Night Gameplay.gescene` | `2597877a056ad227dda886773924bb35b1181b499a33e7f8eedc3c22cbedbe51` |
| `Assets/Reflection Visibility/Sponza Night Gameplay.gerc` | `8699752d3a517ed57d9e174b27f2e496a59046052a247b2b9b015cade89896cd` |

The only scene-byte change is the optional `radianceSha256` under the existing visibility reference. Removing it reproduces G2 SHA-256 `521d1e32ca5e3bf9266a050d904be44e56e15102ca9a3b408c31ecee36edb1d9`. Scene `96dcf5ea39ca73fb` retains 176 entities, all 29 octagonal fixtures and their paired Points, materials, moon, sky, exposure, local box and diffuse settings. The complete GELM0009, GEHF0001 and 1024² GERV0004 streams retain their identities, 436 mapped draws, 6,694,366 oriented addresses, connected surfaces and occluder-aware contact support. No GI solve or material retuning occurred.

The [14 production file changes](../../../logs/pre_editor/gameplay-g3/build05/changes.json) cover scene I/O, dependency inventory and invalidation, Editor asset watching, previews and thumbnails, reflection storage, frame submission, receiver selection and the existing PBR shader. The [G3 tools](../../../tools/sponza_gameplay/g3/) hold the offline preparation and tests. This is the unified OpenGL renderer. There is no runtime OptiX requirement, second scene renderer, new frame pass, temporal reuse or resolution reduction. Six module snapshots in the ordinary run contained no OptiX or CUDA runtime provider.

## Silk Arcade coverage

The [retained 256-sample crop](../../../logs/pre_editor/gameplay-g2/arcade01/measurement.json) covers native pixels `[1120,1280) × [880,1000)`. The 520 first-hit floor observations lie at Z = 4.69–5.74 m. The authored local box ends at 3.45 m. The packed normal response was 0.03957 against 0.03914 in the diffuse-indirect control. Glossy indirect contributed 68.08% of total linear luminance. I left diffuse transport alone.

| Paving measurement | G2 | G3 | Retained Cycles |
| --- | ---: | ---: | ---: |
| Mean display luminance, 0–255 | 20.15 | **42.97** | 44.82 |
| Mean linear luminance, native diagnostic | — | 0.012656 | 0.013793 |
| Silk Arcade floor-region mean absolute display error, 96 spp comparison | 10.51 | **4.69** | — |

This closes 92.5% of the original display gap. The stock display crop uses the same mapped 182 × 136 region in the 2176 × 1224 Editor presentation as G2. The [native diagnostic](../../../logs/pre_editor/gameplay-g3/study04/1.png) measured 43.02 display levels in the exact 160 × 120 crop. The display and scene-linear quantities use separate scales.

- The [placement](../../../logs/pre_editor/gameplay-g3/placement.json) follows the court and both galleries. Thirteen columns span X = −10.6 to 10.6 m, five strips lie at Z = 0, ±1.75 and ±4.98 m, with heights 0.76 and 3.35 m. Minimum sampled clearance was 0.461 m. All 1,040 local connections to the paving were open. A cross-court control contained 166 blocked connections. The depth test rejected all 166 and conservatively rejected some open cross-court paths too.
- One [offline capture](../../../logs/pre_editor/gameplay-g3/capture01/captures.json) measured 130 illuminated 256 × 128 panoramas at 64 spp using the unchanged scene and G2 lighting inputs. OptiX ran offline for 58.92 s with 2,107 MiB minimum free. The [filters](../../../logs/pre_editor/gameplay-g3/filter01/measure.json) normalize GGX by solid angle. First-hit inverse depth uses conservative silhouette samples. There are six 32-to-1 RGBA16F cubemap levels. The clear-sky orientation check covered 32,362 interior rays.
- At runtime the surface side, first-hit depth, position and height govern the normalized weights of up to eight neighbors. The view vector and actual shading normal set the reflection direction. Finite radial hits correct parallax for narrower lobes. Sky misses stay directional. Roughness 0.40–0.70 blends mapped receivers toward their own broad GEHF response. Outside horizontal coverage the prior occluded probe and environment remain available. Unsupported upper-storey, discontinuity and very narrow reflections still have finite-resolution limits. The sampled visibility checks cannot prove leak-free behavior at every edge.

## Fixture paths and energy ownership

The two [measured fixture profiles](../../../logs/pre_editor/gameplay-g3/mask01/measure.json) cover the installed geometry of all 29 lights. Each uses 17 elevations, three azimuths, four perspective distances and seven 64-to-1 RGBA8 levels. The first visible surface in the actual lantern determines which parts of the pane survive the bronze frame, cap and trim. The near projection follows the light's size and yaw and uses the live GGX footprint.

The grazing mirror points for fixtures 26 and 27 are 3.038 and 2.920 m from the sources. Their Point cutoffs are 2.07 and 2.25 m. Extending the light range would have changed illumination. Instead, a [geometry test](../../../logs/pre_editor/gameplay-g3/corridors.json) over the 5,208,620-triangle source established disjoint paving regions with clear paths to the panes of lamps 24–27. Curtains intersected the proposed regions for 28 and 29, with 21 and 293 triangle candidates. Those extensions stayed disabled.

On these supported floor regions the shader integrates the visible octagon faces with measured post gaps, two vertical bands, the actual normal map, roughness, Fresnel and Smith masking. This reuses the existing slope integral without drawing a mirrored scene. The [aperture comparison](../../../logs/pre_editor/gameplay-g3/lobe03.json) used first-hit mesh rays for fixtures 26 and 27, two angle sweeps, five paving roughnesses from 0.211 to 0.515 and F0 = 0.04. Relative integrated absolute error fell from 32.93% for a circular footprint to 5.55% for one band and 1.66% for two. This measures the pane model alone. A rough floor naturally breaks up the silhouette, especially the narrow ribs.

| Energy path | Owner and limits |
| --- | --- |
| Camera-visible emission | Original authored milk glass. Unchanged by reflection coverage. |
| Direct diffuse | The original live Point with its authored attenuation, range, receiver and visibility. |
| Direct specular | The live BRDF retains the unresolved fraction of the paired highlight. Independent lights retain their normal direct terms. |
| Reflected emission | The resolved fraction comes from the visible pane. The verified floor share is area weight × resolved fraction. The near projection gets the remaining area × its own resolved fraction. The analytic specular share is the complement. Near overlap shares the Point window and visibility. Only proven floor regions can extend past the cutoff. |
| Reflected lit surfaces | The incident field includes actual illuminated geometry with unpowered panes. A wall illuminated by a lantern remains a valid reflected path. |
| Environment | Each capture already includes sky. Normalized blending selects the finite, broad or occluded exterior response once. |

There is no signed energy correction. The [matched controls](../../../logs/pre_editor/gameplay-g3/study04/isolation.json) use differences for measurement only. In the [off-screen view](../../../logs/pre_editor/gameplay-g3/study04/40.png), all 400 vertices of lantern 27 projected above the viewport, with minimum normalized Y = 1.336. The isolated pane term exceeded 0.001 linear Y on 784,692 pixels there, 74,431 in Floor lanterns and 58,030 in Grazing paving. Compared with near support alone, 20,817 and 22,399 pixels exceeded that difference around the predicted grazing locations.

### Image comparisons and stability

The [six matched images](../../../logs/pre_editor/gameplay-g3/editor01/quality.json) use the existing 96 spp Cycles controls, AgX, EV 1.43 and 25,228 registered bins per view. Values are mean absolute luminance error on the 0–255 display scale. The [metal regions](../../../logs/pre_editor/gameplay-g3/attribution01.json) contain first hits on the named metal and exclude bins with sampled glass. Adjacent materials can still share a bin.

| View | Full G2 → G3 | Bronze G2 → G3 | Gilt G2 → G3 |
| --- | ---: | ---: | ---: |
| Moon Court | 3.27 → 3.17 | 7.26 → 5.53 | 8.74 → 6.86 |
| Silk Arcade | 3.45 → 2.26 | 11.67 → 7.60 | 10.65 → 6.56 |
| Lion relief | 2.47 → 2.45 | — | — |
| Floor lanterns | 3.60 → 3.42 | 10.32 → 8.19 | 10.04 → 7.53 |
| Hanging lanterns | 2.65 → 2.02 | 19.65 → 9.89 | 53.08 → 27.01 |
| Grazing paving | **3.94 → 4.62** | 8.74 → 7.96 | 8.91 → 7.64 |

The retained [Cycles material](../../../tools/sponza_gameplay/cycles.py) enables paired glass emission only on camera rays. Its control cannot establish the correct brightness of reflected glass. In the 3,026 grazing bins affected by extended projection, stock error increased from 6.22 to 15.61. In the other 22,202 bins it fell from 3.62 to 3.13. The held diagnostic at that pose measured 4.39 overall and 3.24 with near projection alone. The stock floor bins close to the feet of lanterns also diverged more from the old control in all four sampled views. The raw comparison remains visible alongside the independent aperture test. Final strength and frame detail need Owner judgment.

- In the [lateral motion test](../../../logs/pre_editor/gameplay-g3/study04/motion.json), 0.32 m of travel moved the two bright centroids monotonically by 79.99 and 78.41 pixels. Matching return poses differed by at most one channel level. Silk Arcade matched exactly at both revisited poses on its 0.128 m excursion.
- In the [ordinary yaw test](../../../logs/pre_editor/gameplay-g3/editor01/glint.json), the band moved from X = 1272.27 to 1225.42 and back to 1277.72. The mouse return had a 5.45 px residual, so it was not a matched pose. All stationary repeats were exact. Recalling Floor lanterns reproduced all 2,443,576 pixels in the registered central rectangle.

## Runtime lights and shadows

The [diagnostic host](../../../tools/sponza_gameplay/g3/study.inl) linked the final Release engine and EditorCore. It made real unsaved document edits, rendered the first changed frames and undid the edits. Its uniform overrides apply only to the isolated fixture and culling controls. The ordinary Editor executable contains no test controls. The [909-frame trace](../../../logs/pre_editor/gameplay-g3/study04/received.csv) and [HDR comparisons](../../../logs/pre_editor/gameplay-g3/study04/live.json) show the following.

- An independent kinematic Point at intensity 0.018 added mean red 0.035553. Changing it to blue gave 0.032885 in blue. Doubling intensity gave 0.065771, a ratio of 1.999995. Moving the light moved the blue centroid from X = 894.86 to 1001.30.
- The independently added movable Spot used a live 1024² shadow map. Its 8,388,608-byte pool increment and shadow updates were visible with the object in motion. Moving the Spot shifted green X from 1120.47 to 788.41. The moving 0.27 × 0.44 × 0.27 m opaque Cube darkened 9,376 of 9,383 isolated predicted floor samples by more than 0.001 in green after accounting for the fixed lights. The Directional path stayed active.
- Fixed Point depth previously saw static geometry alone. Eligible opaque procedural Cubes now add current-frame light-segment intersections in their exact inverse transforms after static visibility. Three stationary source–box pairs were active. At positions A and B, 35,101 and 43,404 predicted samples respectively lost more than 0.001 in red. A shadow toggle, moving back and Undo restored the corresponding HDR images. Independent lights retained all 436 mapped draws and all 17 visible stationary matches at this pose.
- Halving baked Point 27 intensity dropped the mapped field and local radiance on the first changed frame. All 17 origin/range matches remained geometrically valid. Moving that source by 0.24 m left 16 matches. Moving its static fixture parent removed all matches and invalidated reflection geometry. Each edit produced the expected stale-map fallback. Each Undo restored the original HDR hash. No edited diagnostic scene was saved.

**Boundary.** The fixed-depth combination admits up to eight eligible movable box entities in a G3 document. More than eight candidates disable that addition. Arbitrary meshes, deformation, translucent silhouettes, a soft moving penumbra and live updates of the captured surroundings remain unsupported there. The projected pane uses a center segment for live blockers. General dynamic shadow owners keep their existing paths. This does not provide dynamic GI, incremental rebaking, animated ray tracing or a time-of-day system.

## Performance in the ordinary Release Editor

One stock session supplied the images, GPU samples, movement and [whole-session frame clocks](../../../logs/pre_editor/gameplay-g3/editor01/timings.json). VSync and the frame cap were off. The GPU was an RTX 3070 Laptop, 8,192 MiB, driver 610.88. The G2 columns use [the six views](../../../logs/pre_editor/gameplay-g2/editor03/timings.json) and [the verified free route](../../../logs/pre_editor/gameplay-g2/editor04/timings.json). Times are milliseconds. Opaque is the mean measured GPU time for that pass. Percentages use unrounded rates.

| Window | Intervals | G2 FPS | G3 FPS | Change | p95 | p99 | Worst | Opaque G2 → G3 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Moon Court still | 167 | 39.16 | 42.01 | +7.3% | 25.16 | 25.65 | 25.88 | 24.02 → 22.33 |
| Moon Court turn | 169 | 39.45 | 42.39 | +7.4% | 24.65 | 25.18 | 25.32 | 23.76 → 22.08 |
| Silk Arcade still | 211 | 49.76 | 52.75 | +6.0% | 20.14 | 20.68 | 21.52 | 18.98 → 17.85 |
| Silk Arcade turn | 212 | 51.05 | 53.11 | +4.0% | 19.78 | 21.01 | 21.69 | 18.26 → 17.51 |
| Lion relief | 194 | 57.68 | 48.56 | **−15.8%** | 22.21 | 22.90 | 23.34 | 16.82 → 20.09 |
| Floor lanterns | 266 | 63.01 | 66.63 | +5.8% | 16.12 | 16.40 | 16.58 | 14.95 → 14.10 |
| Hanging lanterns | 342 | 72.65 | 85.75 | +18.0% | 12.89 | 13.21 | 13.52 | 13.16 → 11.10 |
| Grazing paving | 191 | 44.57 | 47.88 | +7.4% | 22.07 | 22.47 | 22.98 | 21.18 → 19.67 |
| Free View start | 178 | 39.87 | 44.84 | +12.5% | 23.59 | 24.24 | 24.55 | 23.51 → 20.85 |
| Forward and look | 264 | 47.88 | 52.94 | +10.6% | 22.25 | 22.98 | 23.67 | 19.33 → 17.43 |
| Arch still | 243 | 56.61 | 60.89 | +7.6% | 17.42 | 17.76 | 18.54 | 16.23 → 15.10 |
| Arch turn | 243 | 56.74 | 61.05 | +7.6% | 17.61 | 18.03 | 18.24 | 16.15 → 15.07 |

The 12 windows total **2,680 intervals over 48.85 s**. Every interval had a present and complete GPU results. None exceeded 33.333 ms. The worst fell from 27.8023 to 25.8780 ms. Of these, 1,719 intervals exceeded 16.667 ms. The 30 FPS result applies to these windows, excluding opening, camera selection and scene transitions. Clocks and exact route positions vary between runs. The free route averaged 1,498 MHz versus 1,404 MHz in G2. Treat the FPS gains as observed end-to-end changes.

The [five-second route](../../../logs/pre_editor/gameplay-g3/editor01/forward.json) used 180 mouse movements and three forward pulses. Between [start](../../../logs/pre_editor/gameplay-g3/editor01/free-start.png) and [end](../../../logs/pre_editor/gameplay-g3/editor01/forward-end.png), mean absolute channel change was 44.19. There were 49 opaque item/draw combinations, five directional-shadow updates and a different final pose. Every stationary window had one combination. All 39 logged Point remaps matched the selected sources to the 29 stored records.

**Where time changed.** Opaque shading still dominates. The roughly 3.27 ms Lion increase is in that pass. The counters cannot independently assign it to a specific instruction. The indexed path contracts signed opponent coefficients per site before RGB conversion, preserving clamping after interpolation and sharing the lookup with broad specular. [393,216 vector comparisons](../../../logs/pre_editor/gameplay-g3/contraction.json) had maximum absolute difference 4.77 × 10⁻⁷. Early range and lobe rejection precede depth gathers. For 9–32 eligible Points, 64 conservative slices per axis refine the existing tile/depth masks.

The [six-view survey](../../../logs/pre_editor/gameplay-g3/ranges.json) had zero false rejections in 441,741 samples. Estimated candidates per sample fell from 4.70 to 3.58 in Moon Court and 4.01 to 3.25 in Silk Arcade. Two 47-frame blocks per setting measured Moon Court opaque at 20.564 ms enabled versus 20.694 ms disabled in the private host, with identical HDR and display readbacks. This small control does not explain the entire stock gain. Existing visibility and material eligibility still govern reuse. Spots, local shadow owners and unsupported falloff, layers, layouts or material features retain the compatible receiver paths.

## Residency, transitions and compatibility

| GPU accounting | Bytes |
| --- | ---: |
| GELM0009 + GERV0004 | 164,731,812 + 92,274,688 |
| GERC0001 incident cubemaps + apertures | 8,517,600 + 2,228,088 |
| Combined policy charge / cap | **267,752,188 / 268,435,456** |
| Remaining allowance | **683,268** |
| Separate GEHF0001 surface stores | 508,346,372 |
| Complete live lighting | 776,098,560 |
| Stock Gameplay managed at presentation / peak | 6,206,049,273 / 6,221,935,841 |
| Final diagnostic peak | 6,213,869,517 |

The [companion](../../../logs/pre_editor/gameplay-g3/package03/package.json) is 10,746,768 bytes on disk, including 1,080 bytes of CPU metadata. The optional companion authenticates the depth file and the base and surface identities. Staging and parking retain a recoverable pair under the existing limit. The [GL check](../../../logs/pre_editor/gameplay-g3/gltest03/charges.csv) read back every mip, rejected damaged structures and a wrong hash, refused overlapping reservations, checked retained owners and retired to zero. The isolated transfer peak was 777,147,136 bytes. The ordinary Editor recorded a 2 MiB transfer peak. GEHF's peak with transfer was 510,443,524 bytes. The [diagnostic](../../../logs/pre_editor/gameplay-g3/study04/gpu-memory.csv) reached 4 MiB in the transfer category. These peaks are measured separately. No second complete field was loaded.

The stock run began with **7,742 MiB** free. Peak sampled board use was 6,417 MiB. Minimum free was **1,601 MiB**, versus the historical G2 minimum of 1,697 MiB. Final dynamic editing reached 1,356 MiB minimum. Both cleared the 1,260 MiB study guard and 1,024 MiB absolute reserve. All three scene returns to Sandbox settled at 174,193,028 managed bytes. Both final processes exited with zero managed bytes live and zero allocation refusals. The [five preferences](../../../logs/pre_editor/gameplay-g3/editor01-profile/restored.json) were restored and hash checked.

- **Sponza Day Cinematic and Bistro Day.** Both opened through Showcase. The original 415 and 322 mapped draws respectively remained active. Minimum free was 1,692 and 2,400 MiB. The central 1,022,400 pixels of each [Day Cinematic](../../../logs/pre_editor/gameplay-g3/editor01/compat.png) and [Bistro Day](../../../logs/pre_editor/gameplay-g3/editor01/bistroday.png) image matched G2 editor04 exactly.
- **Bistro Night exception retained.** [Sandbox had 7,310 MiB](../../../logs/pre_editor/gameplay-g3/editor01/bnight-entry.json). The retained 6,339 MiB incremental demand predicted only 971 MiB free, below both reserves and the 1,324 MiB preflight threshold. I kept the full scene closed. The [Release pair check](../../../logs/pre_editor/gameplay-g3/bistro01/console.log) loaded GELM0005 and GEHF0001, verified 1,591 draws and 3,119,314 direct addresses, peaked at 2,164,209,108 managed bytes with 5,781 MiB minimum board free and retired to zero. Rendering, movement and FPS remain untested there.
- **Legacy paths.** The [scoped check](../../../logs/pre_editor/gameplay-g3/receivers01/console.log) parsed 13 saved scenes, including both Emerald Square scenes, Sponza Day and Night, their frozen versions and both isolated Night documents. It linked ordinary, Sponza Day SurfaceOpponent, Bistro Night emissive reflection and mixed surface receivers. `Open-Sponza-Night-Reference.cmd --verify` passed for corrected hybrid Q6. These are load, link and identity checks only. No Emerald, original Night, Q6 or non-cinematic Day gameplay session is claimed.

## Disk Cleanup

The [private cache audit](../../../logs/pre_editor/gameplay-g3/cache-audit.json) checks each filename, full digest, untracked status, link count and allocation before retirement. Only redundant G3 instrumentation cache copies qualify. The ordinary Editor caches are outside this removal set.

| C: measurement | Bytes free | GiB free |
| --- | ---: | ---: |
| Task entry | 67,458,637,824 | 62.83 |
| Immediately before cleanup | 59,284,369,408 | 55.21 |
| Immediately after cleanup | 63,421,300,736 | 59.07 |

The [allocation ledger](../../../logs/pre_editor/gameplay-g3/retire-g3cache.json) records **4,137,324,544 allocated bytes reclaimed (3.85 GiB)** across 141 private derived textures (3,918,594,048 bytes) and 115 private derived meshes (218,730,496 bytes). Each had a separate identical normal Editor copy, verified again after removal. Free space on the volume increased by 4,136,931,328 bytes during cleanup and finished 3.76 GiB below entry, including new G3 artifacts and other activity. The 40 GiB admission, 35 GiB running and 20 GiB absolute disk margins held. No broader cleanup was necessary. Retained readbacks and future shader and texture caches remain the main local growth concern.

All four worktrees remain in place at `C:\dev\GEngine`, `GEngine-physics`, `GEngine-pre-editor` and `GEngine-rendering`. No worktree was removed and no salvage was required. The external SSD and unrelated research were untouched. The [final integrity record](../../../logs/pre_editor/gameplay-g3/postflight.json) covers the 337 Release products, 189 installed files, 214 shared project dependencies, 1,933 G2 and 1,783 Day solver blocks, existing stream links, G2 recovery archive and reviewed binary delta. Preserve the local licensed project, G3 companion and [G2 recovery instructions](STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G2_REVIEW.md) together. The Git worktree alone lacks the large local inputs.

**Stopped for Owner manual review.** G3 is local and unpublished. No staging, commit, tag, push, numbered phase operation, Night Cinematic campaign or subsequent stage followed. Stage 3C remains OPEN. Phase 43 remains NOT APPROVED.
