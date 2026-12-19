# Lighting experiments and measured comparisons

[Owner decision](../LIGHTING_REPRESENTATION_TRANSPORT_OWNER_REVIEW.md) · [Native image viewer](index.html) · [Source audit](AUDIT.md) · [Literature](LITERATURE.md) · [Reproduction](README.md) · [Local data](../../../logs/pre_editor/lighting-transport/)

These are diagnostic measurements on a frozen product and bounded alternatives. No candidate was installed. The test questions and exclusions are in the [comparison plan](DESIGN.md) and [fixed-budget follow-up](PATCH_PLAN.md). A local error reduction is useful evidence about a mechanism. Acceptance requires seeing the intended appearance with the existing safety, interaction and performance constraints intact.

## Visual evidence

Inspect the original [six corrected views](../lighting_signal/index.html) and [comparison viewer](index.html). Each technical frame is 1,920 × 1,080, at its frozen camera and display transform. Coordinates use the physical viewport from top left, rectangles exclude the upper endpoints. Keep the original images accessible at 1:1. The labels **Sponza** and **Bistro** below mean Arcade and Frontage. Bright and dark are relative to their matched references unless qualified otherwise.

- Sun Temple uses the corrected ordinary Editor displays, extracted at (64,90) from the 2,048 × 1,214 captures. The metrics omit margins and Editor chrome using x∈[4,1916), y∈[80,1076), excluding x≥1710 with y<236. This leaves 1,872,216 pixels. Blender Cycles used the adapted common rig, 32 samples/pixel, OptiX, six bounces, seed 42, AgX 0 EV. The retained [Dome](../../../logs/pre_editor/light-delivery/finalDome/display.png) has no corresponding corrected linear buffer here. It stays display-only on the GEngine side.
- The archived [Sponza](../../../logs/pre_editor/light-delivery/regressAfter/Sponza.png) and [Bistro](../../../logs/pre_editor/light-delivery/regressAfter/Bistro.png) Editor screenshots have docked viewports. I inspected those and displayed each archived GL resolve at native resolution with its matching AgX transform, +1.75 and +0.5 EV respectively. The latter views are **diagnostic displays**. The corresponding [Sponza](../lighting_architecture/cycles-arcade.png) and [Bistro](../reflection_fidelity/cycles-frontage.png) Cycles renders use 192 and 96 samples/pixel, CPU, seed 42, six bounces. Both full frames enter the measurements. No registration warp, exposure fit or brightness correction.
- [Data extraction](passes.py) verified the [file identities](../../../logs/pre_editor/lighting-transport/passes1/hashes.json). Re-projecting Cycles linear Combined to display matched Sponza and Bistro exactly and the Temple views to within one 8-bit code. For the seven available matched multilayer EXRs, DiffCol × (DiffDir + DiffInd) + GlossCol × (GlossDir + GlossInd) + emission + environment reconstructs the **noisy** frame to mean absolute linear Y error below 2.2 × 10⁻⁸. The comparison beauty is denoised. Bistro has full-resolution linear and weighted glossy arrays but its temporary matched EXR is unavailable. The lower-resolution investigation is a different observation. No Bistro direct/indirect split is inferred.
- The [official Temple images](file:///C:/dev/GEngine-References/SunTemple/), [Sponza](../../../logs/pre_editor/phase-42/gi-2/Render_Main_A.png), [Bistro 1](../../../logs/pre_editor/phase-42/gi-2/Bistro_Exterior_1.png) and [Bistro 2](../../../logs/pre_editor/phase-42/gi-2/Bistro_Exterior_2.png) establish qualitative expectations for readable recesses, relief, contacts, reflected light and material separation. Lighting, camera, material conversion and display differ. None enters a score. The matched Temple sky itself differs from the official look.

Y denotes linear Rec.709-weighted RGB throughout, except for the explicitly labeled display column. The latter applies those weights to the stored 8-bit display codes. Absolute errors are means of per-pixel absolute differences. The means in columns two and three cannot reveal cancellation. Each view links its full numeric record including rectangles, percentiles, linear RGB, 8 × 8 block comparisons when available and paired terms on valid fragments.

| View | GEngine Y | Cycles Y | Absolute Y error | Display error / 255 | Native observation |
| --- | ---: | ---: | ---: | ---: | --- |
| [Dome](../../../logs/pre_editor/lighting-transport/passes1/Dome.json) | — | .15987 | — | 9.24 | The vault reads flatter, the figure is more silhouette-like and the base loses reflective bands. |
| [Hall](../../../logs/pre_editor/lighting-transport/passes1/Hall.json) | .05733 | .05936 | .01259 | 5.92 | Statue folds, stair separation and left recess fall away. A dotted bright edge remains on the wall. |
| [Contact](../../../logs/pre_editor/lighting-transport/passes1/Contact.json) | .18303 | .20094 | .03090 | 10.07 | Alternating bright/dark flutes, overly dark pedestal foot, thin bright line at right. |
| [Source](../../../logs/pre_editor/lighting-transport/passes1/Source.json) | .07681 | .08576 | .01430 | 6.82 | Rear wall breaks into a dark block, an angular pool surrounds the brazier and blue pinpricks remain low in frame. |
| [Passage](../../../logs/pre_editor/lighting-transport/passes1/Passage.json) | .09302 | .09659 | .01656 | 7.71 | A hard angular floor edge coexists with narrow glints where the reference has a broader response. |
| [Grazing](../../../logs/pre_editor/lighting-transport/passes1/Grazing.json) | .24834 | .27814 | .05585 | 9.88 | Black flecks interrupt the left metal rim. The right paving loses sheen. Other central paving is brighter. |
| [Sponza](../../../logs/pre_editor/lighting-transport/passes1/Sponza.json) | .11670 | .12073 | .01170 | 4.33 | Broad arch lighting is close. The niche is blotchy and pillar edges and pitting look harsher. Some foot contacts are too dark. |
| [Bistro](../../../logs/pre_editor/lighting-transport/passes1/Bistro.json) | .20308 | .20295 | .03050 | 10.97 | Dark trim and outlined panels sit beside bright speckled leaves. Glazing lacks depth. The scooter edge stands out. |

### Regional checks

| Region | GL / Cycles linear Y | Independent evidence and interpretation |
| --- | ---: | --- |
| Dome vault, base | — / .12326, — / .15494 | Diffuse indirect accounts for .11014 in the vault. Glossy direct + indirect is .11412 at the base. Distinct missing cues. The individual Dome causes remain open. |
| Hall left, stairs | .03885 / .04531, .06746 / .07513 | The left box has .04148 Cycles diffuse indirect. At 44 valid stair hits GL direct diffuse averages .04169 vs .04461 in the noisy pass, GL chart diffuse .01962 vs .02022 indirect. Mixed edges, BRDF, denoising and coverage remain plausible. No proof of a single darkening mechanism. |
| Contact foot, right | .06773 / .09755, .28910 / .32481 | Foot reference direct glossy .02718 and indirect glossy .07231, diffuse zero. Right region has substantial diffuse indirect .19752. The bright line is a separate unsolved local issue. |
| Source rear, front | .01034 / .03241, .02593 / .03400 | At 133 rear pairs GL direct diffuse .00493 vs Cycles .00500, GL chart diffuse .00464 vs indirect diffuse .02825. The geometry replay below independently finds the wrong support. |
| Source floor, Passage floor | .03124 / .02181, .04884 / .02463 | At 1,002 Passage floor pairs GL direct diffuse .02506 vs .00213 in Cycles. GL chart diffuse .01088 vs .01155 indirect. A direct-light visibility error can make the floor **brighter** despite weaker reflected light. |
| Passage central subject | .11013 / .17272 | Reference glossy direct .07539 and indirect .04105. At 52 paired hits these become .11461 and .05606 vs GL .03136 and .01843. Check finite-light shape, visibility and BRDF before attributing the glints to indirect reconstruction. |
| Grazing rim, pavement | .22783 / .65866, .52688 / .60770 | Rim reference indirect glossy .65353 with zero diffuse. Paving direct glossy .21900 is substantial. A global indirect gain would also hit the already bright central subject, .39772 vs .37744. |
| Sponza fountain, arch, pillar | .00273 / .00252, .03614 / .03621, .44679 / .48701 | The deep fountain can genuinely be dark. Arch indirect diffuse .03172 is dominant, but pillar direct diffuse .32590 and direct glossy .07595 dominate there. Preserve the arch and the dark recess while isolating local trim and contact. |
| Bistro plants, trim, paving | .08638 / .02885, .02857 / .03756, .53420 / .58215 | Foliage and trim differ in opposite directions. Glass .03475 vs .02473 and scooter .11946 vs .09060 are also high. A frame mean would miss all of these. Alpha, normal, shadow and local reflection differences need independent attribution. |

Lobe names describe where each integrator recorded light. They are not an exact cross-renderer partition. In particular, the chart can contain camera-visible environment and emissive radiance. Use the separate geometry, sampling and material tests for attribution. A sparse fragment mean is never substituted for a full rectangle.

## Signal delivery controls

I replayed the [original address and contribution audit](../lighting_signal/delivery.py) on the preserved Hall and Contact observations and compared its fields to the stored results. The [current check](signal_audit.py) also checks all four Grazing controls and each eligible observed address against the delivery table. [Numeric record](../../../logs/pre_editor/lighting-transport/signals.json).

| Physical pixel | Before, resolved RGB | Corrected indirect after AO | Corrected, resolved RGB |
| --- | --- | --- | --- |
| Hall (496,583) | 0, 0, 0 | .03914, .01694, .00590 | .03912, .01694, .00590 |
| Contact (848,839) | .06641, .02562, .00689 | .10701, .05137, .01911 | .17334, .07697, .02600 |

The corrected witnesses keep geometry, shading normals and lightmap addresses stable through the material fix. AO goes from zero to one. Hall gains diffuse and specular, Contact gains specular with zero diffuse. Check post-material color and the actual resolved FP16 values, including zero cases. Merely counting draw bindings would also have passed with the old loss.

| Grazing control | Opaque / mapped | Mean linear Y |
| --- | ---: | ---: |
| Neither | 69 / 0 | .168882 |
| Map only | 73 / 73 | .214071 |
| Depth only | 69 / 0 | .165709 |
| Both | 73 / 73 | .239885 |

Depth only → both changes 1,698,102 pixels and adds .074176 mean Y. Map only → both changes 1,829,874 pixels and adds .025814. These are interacting shader paths. The depth number is not an additive light source. The new Grazing readback differs from the previous combined one in 20 channel values, maximum .00048828125, mean absolute difference 4.13 × 10⁻¹⁰. Archived Sponza and Bistro regression bindings also replayed, 110/110 and 124/571 mapped/opaque respectively. These are observations of their own provider configurations.

Three [private diagnostic captures](observe.py) used the existing Release observer with a [measurement shader](../../../logs/pre_editor/lighting-transport/observed.frag), denser sampling and local-light totals in spare scalar lanes. The installed executable was untouched. The raw rows include the shader's actual pre-AO lobes, post-AO sum and emitted final fragment color. Require a single recorded row at that pixel, a positive stored triangle ID and max RGB difference from the resolved HDR pixel below .0006 before using a row to characterize one surface. This reduces ambiguity from MSAA and overdraw. It can omit exactly the boundaries of interest. The full images retain them. No whole-frame performance inference is made from these captures.

| View | Recorded / retained | Positive post-AO | Max SH replay error | Max lobe residual | Sun-facing / clear center / shader >½ / disagreement |
| --- | ---: | ---: | ---: | ---: | ---: |
| Source | 9,065 / 8,378 | 8,378 | 7.05e−8 | 1.50e−8 | 2,843 / 0 / 0 / 0 |
| Passage | 9,271 / 8,219 | 8,219 | 9.74e−8 | 2.99e−8 | 7,241 / 0 / 0 / 0 |
| Grazing | 8,129 / 7,543 | 7,385 | 2.85e−7 | 1.20e−7 | 4,860 / 220 / 212 / 8 |
| Hall, reused | 2,554 / 1,569 | 1,569 | 3.20e−7 | 1.20e−7 | 536 / 0 / 0 / 0 |
| Contact, reused | 1,923 / 1,705 | 1,703 | 2.45e−7 | 5.97e−8 | 1,417 / 30 / 25 / 7 |

All retained rows have AO one. Lobe residual measures (diffuse + specular) × AO minus the observed indirect. SH replay uses actual fetched coefficients. The [independent geometry rays](receivers.py) use a 0.75 mm oriented offset, two-sided eligible solid geometry and the scene's transformed sun direction. In these rows the computed facing decision agrees exactly. A filtered cascade and a single center ray can disagree, especially at the 50 Grazing and 41 Contact fractional samples. This rules against a general missing sun at these dark witnesses. It does not establish exact penumbra or contact fidelity.

## Energy and direct light

### Analytic control

The [empty-scene and plate fixture](coupon.py) reuses the actual pointLight3 parameters, Snapshot.light and HemisphereTransport. Its only light is at the origin with a black world. A hemisphere camera there first measures exactly zero in the empty scene. A diffuse plate at z = 1 faces the origin, covers the light range and has RGB reflectance (.6, .4, .8). For μ = cos θ, distance is 1/μ, the incident cosine on the plate is μ and the authored falloff is linear. Define K = 80 × intensity × lightColor × reflectance / π. Plate radiance is K μ² fade(1/μ). Therefore Q at the origin is 2K ∫₀¹ μ³ fade(1/μ) dμ.

[Results](../../../logs/pre_editor/lighting-transport/coupon1/result.json) give (.37980246, .09929570, .06178119) by 262,144-interval midpoint integration. Relative errors of the 2,048-direction projections are +.03568%, +.02269%, −.00410% for seeds 42, 97 and 161. Maximum single-ray RGB residual is 3.13 × 10⁻⁶. Applying inverse square to the same inputs gives .03289 mean absolute RGB error vs at most 1.48 × 10⁻⁷ with the current law. Total is 8,192 primary directions including the empty control, .369 s within the fixture. This checks one ideal bounce, lamp invisibility, fade, π and scale. It does not prove an arbitrary material, environment, multi-bounce convergence or official radiometric calibration.

### Floor visibility

I traced the segments from pointLight3 to all eligible hits in range on chart 115966. The only other shadowed point lies outside range. Each center segment intersects the firepit geometry. The [ordered hits](../../../logs/pre_editor/lighting-transport/support1/Source.json) include signed facing and cube-face axial depth. At (1245,855) the first front-facing triangle 62222 is at radial .124841 m but axial .099663 m. One pixel to the right it is at radial .125921 m and axial .100735 m. The other intersection is a backface. The two front intersections fall on opposite sides of the 0.1 m clip. The actual point contribution switches off while the stored lightmap is continuous.

| Pixel | Q Y | Indirect after AO | Shadowed local Y | Unshadowed local Y | Final linear Y |
| --- | ---: | ---: | ---: | ---: | ---: |
| Source 1245,855 | .066226 | .012971 | .010178 | .000226 | .023374 |
| Source 1246,855 | .066378 | .012848 | 0 | .000225 | .013073 |
| Passage 1231,972 | .070852 | .009901 | .001867 | .001367 | .013135 |
| Passage 1232,972 | .070852 | .009651 | 0 | .001324 | .010975 |

[Filtered replay](floor.py) recomputes the unoccluded contribution from the observed shading normal, material and eye. It projects each of the 20 offsets to a 4,096-wide cube face, snaps to texel centers, casts to the biased radial limit and applies front-side and axial clip rules. The horizontal platform normal supplies the slope term. Visibility is inferred from observed Y divided by the independently calculated unoccluded contribution only when positive. The 12 non-facing Passage hits carry zero contribution in both calculations. The [first attempt](../../../logs/pre_editor/lighting-transport/floor1.log) stopped on a positivity assumption there. The corrected measurement retains those hits in energy totals and excludes them from visibility estimation.

| View | Positive / tested | No near clip, front only | 0.1 m, both faces | 0.1 m, front only, center | Filtered, front only | Fractional observed | Filter Y MAE / max |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| [Source](../../../logs/pre_editor/lighting-transport/floor2/Source.json) | 447 / 890 | 0 | 0 | 447 | 447 | 4 | .00000518 / .00248 |
| [Passage](../../../logs/pre_editor/lighting-transport/floor2/Passage.json) | 1,089 / 2,396 | 0 | 0 | 1,082 | 1,091 | 9 | .00002784 / .03365 |

The model columns count predicted positive contributions. The center decision disagrees at 7 Passage samples. The filtered decision disagrees at 2. **Eleven** informative samples differ by more than half a tap in inferred visibility across both views. The observed nonzero ratios lie within 1.67 × 10⁻⁶ of multiples of 1/20. A CPU BVH, finite precision near clipping, rasterization and cube filtering are not bit-identical. The agreement identifies the dominant boundary mechanism. It does not specify the intended physical light source inside a modeled fixture. Audit light/solid overlap and define the reference caster and near-plane contract before choosing a correction. Preserving genuine contact precludes simply making the shadow lighter.

### Material response and reflected light

The [independent CPU evaluation](response.py) of ten unshadowed point lights bypasses the shadow question. It uses the saved color, metalness, roughness, mapped normal and view vector. The right two columns change one modeling choice at a time. The error target is the actual unshadowed light sum in the shader.

| View | Nonzero rows > 10⁻⁶ | Current BRDF Y MAE | Correlated Smith Y MAE | Geometric normal Y MAE |
| --- | ---: | ---: | ---: | ---: |
| Source | 7,709 | 4.9e−9 | .003103 | .000451 |
| Passage | 7,058 | 1.7e−9 | .000581 | .000668 |
| Grazing | 7,438 | 6.1e−9 | .006488 | .001585 |

[Full results](../../../logs/pre_editor/lighting-transport/response.json) include dark cases. Maximum error for the active model is below 8.74 × 10⁻⁷. That identifies the arithmetic, without preferring a model on physical grounds. In particular, correlated masking and different normals can visibly change response. Neither substitutes for the right incident field.

- **Grazing.** At x=[80,121), y=[502,540), all 1,558 retained hits on chart 66017 have metalness and AO one, mean Q Y .55580 and zero indirect diffuse. All 158 with roughness ≤ .17 have zero indirect specular. The other 1,400 have positive specular. The [mirror rays](../../../logs/pre_editor/lighting-transport/rays1/Grazing.npz) all meet finite geometry, with 10th/50th/90th percentile distances 2.72/3.82/6.13 m. A finite hit is consistent with rejected sky, and the matched glossy pass carries substantial radiance. A ray distance alone does not identify that radiance or validate the full rough lobe. This is a decisive missing path for the depth-only provider.
- **Source.** At (608,896) the blue indirect specular term is .03665 of .04956 final blue, Q blue .01419 and roughness .269. At (592,1008) the values are .04744 of .06041, Q blue .01512 and roughness .289. Ideal mirror distances are 1.776 and .110 m. This places much of the pinprick in the specular branch. The exact cause among filtered sky leakage, local normal variation and reconstruction is open. No finite-reflection implementation was attempted.
- **Contact and Hall.** A zero diffuse contribution at a metal foot and a small but positive diffuse contribution in a shaded niche have different meanings. Do not force all dark pixels positive. The original delivery proof and the present measurements test energy, separately from judging the adequacy of the light.

## Angular reconstruction

**Control the incoming field.** At 64 reproducibly sampled lattice locations per Temple view (320 total), plus a separate 64-hit wall profile, [receivers.py](receivers.py) evaluates the actual Cycles/OSL camera with seeds 42, 97 and 161, 2,048 directions per site and six bounces. The 32-pixel lattice, geometry checks and deterministic selections are frozen in [sample.npz](../../../logs/pre_editor/lighting-transport/rays1/sample.npz). Selection excludes face-plane error ≥ .5 mm and geometric/shading normal dot ≤ .05. An equal number per camera gives no claim about scene-wide area frequency. Translation and BVH took 11.17 s. The three solves took 4.55, 2.01 and 1.92 s, 2,359,296 primary directions. First use includes setup.

For each incident ray set, form an explicit cosine sum at the geometric normal g, the actual oriented mapped normal n and four controlled tilts in the same hemisphere. Separately project and reconstruct using that **same** incident set. [Angular implementation](angular_error.py), [H6 projection](alternatives.py), [angular results](../../../logs/pre_editor/lighting-transport/angular.json) and [alternatives](../../../logs/pre_editor/lighting-transport/alternatives.json). All table entries below are mean absolute **per-channel** errors in Q after clamping negative output. Each entry compares 320 × 3 values per channel. The last column counts samples with any negative component before clamping at 75°. The angle between actual n and g has median 0.97°, P90 18.89°, P95 31.35° and maximum 54.59°. The steep tests deliberately stress the transfer function.

| Encoding | g | n | 15° | 35° | 60° | 75° | Negative / 960 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Current compact | .000036 | .001175 | .003453 | .004767 | .005639 | .005464 | 0 |
| RGB SH4, anchored | .000027 | .002405 | .008241 | .015521 | .026517 | .030856 | 25 |
| SH9 Y + first-order red and blue residuals | .000035 | .001518 | .005038 | .008947 | .014660 | .016762 | 123 |
| RGB directional moment | .000030 | .001913 | .004138 | .020277 | .043232 | .054574 | 299 |
| RGB H6 projected from SH9 | .005386 | .006072 | .007508 | .008041 | .005468 | .004796 | 0 |
| RGB H6, re-anchored | .000033 | .001565 | .005869 | .008704 | .009734 | .008110 | 0 |
| Full RGB SH9, half | .000022 | .001001 | .003276 | .003942 | .004089 | .003687 | 0 |
| Full RGB SH9, float64 control | <.000001 | .001001 | .003276 | .003943 | .004089 | .003687 | 0 |

SH4 drops degree two and adjusts its constant term. The chroma trial derives green from Y, red and blue. The moment is n dotted with ∫ω Lᵢ dω/π. It cannot clip each negative direction before integration. H6 uses a local geometric frame and a 4 × 12 Gauss–azimuth projection of the already convolved field. Re-anchoring helps near g but hurts the steep tests. This comparison concerns conversion of the existing solve, without a direct H6 fit to a different objective. Half variants include rounding of the SH staging data where applicable. The float64 row controls for rounding.

**Constructive examples.** Uniform radiance one over the upper hemisphere has Q = (1 + cos θ)/2 for tilt θ. At 60° the correct value is .75 while the first moment gives .5. Two delta beams at ±60° in one plane, each with integrated radiance π in red or blue, give (.5,0,.5) at g. Tilting 60° toward red should give (1,0,0). Compact yields (.82227,0,.82227), SH4 (.74988,0,0), the chroma hybrid (.82469,.07475,.07469), full half SH9 (1.10150,0,0). Full color removes a real hue limitation but retains truncation and overshoot. The moment happens to work after channel clamping for this particular pair. Its hemisphere test and tilted-field failures rule it out.

**How large is that loss here?** On actual normals, compact → full half lowers P95 per-sample RGB error .00557 → .00434. On 29 selected sites above 20°, corresponding mean errors are .00529 → .00418. Comparing the **means over seeds** at the 320 positions gives the following linear Y errors.

| Camera | Delivered chart vs receiver integral | Compact at receiver vs same-ray integral |
| --- | ---: | ---: |
| Source | .010498 | .000061 |
| Passage | .009442 | .000122 |
| Grazing | .041356 | .002763 |
| Hall | .008947 | .000460 |
| Contact | .045303 | .001323 |
| All | **.023109** | **.000946** |

These columns cannot be subtracted as causal shares. The first includes spatial support, solve variation, position conventions and filtering. The second cancels most sampling noise. Rotating the three seed estimates against one another gives .023011 mean absolute Y difference. Mean estimated standard error of the three-seed mean is .010423. With only three repeats, rare bright paths remain poorly determined. The angular result is sufficient to reject a universal bandwidth upgrade as the first remedy. It cannot establish that sampling noise is small.

## Wall support

At y = 258 in Source, [front chart 88084](../../../logs/pre_editor/lighting-transport/support1/chart88084.json) supplies 37 observations x = 1030–1125 and [rear 20157](../../../logs/pre_editor/lighting-transport/support1/chart20157.json) supplies 27 at x = 1129–1199. These are two offset +Z sheets near z = 38.975 and 38.300 m, both at .5 samples/m and using M_StoneBrickWall_Inst. They are **not** one coplanar face. The rear's mean albedo Y is .6570 vs .4817 in front, and direct Y is .00498 vs .00171. It is still darker, final Y .00915 vs .02036. These controls direct attention to the incident signal.

1. [Decode and replay](support.py) recovered the original primitive runs, side, chart transform, rasterized origins and post-cut UV. Every rear sample chooses only two origins at x ≈ 2.827–2.828 m. All their interpolation weight crosses triangles 102678/102679 at x ≈ 2.532855 m. The front profile has no blocked weight. The [face record](../../../logs/pre_editor/lighting-transport/footprints1/faces.json) retains vertices and materials.
2. [Replay of cell 20157-343-138](../../../logs/pre_editor/lighting-transport/refit1/replay.json) reproduces 52224, half −16, decoded payload 18432, axial mask 10 with phase zero. Initial choice, refit and support-plane result agree. The rule forces the right edge. Rear votes are [9,0,9,0]. Several initial contacts are only about .34–.58 µm from the other origins near x = 1 on face 288715. Another contact is at the transverse wall. First-contact order, the most blocked pairs and a single fitted line can choose the wrong boundary. A reversed segment with .2 mm endpoint tolerance may classify a near-contact origin as clear. This alone cannot certify the hemisphere there.
3. **Same layout, new paths.** Re-solve the two rear and four front origins with three seeds. **New local support.** Use six rear and seven front sites at quarter-meter grid spacing along the observed slice, verify the receiving sheet at each, and interpolate along X. All 421 considered new segments are clear under the stated test. Two rear and six front queries clamp to endpoints. Total for 19 sites is 116,736 incident directions, 2.48 s of sampling. The y slice is selected from the issue. This is a 1D mechanism test and supplies no deployment rule.

| Profile | Reference Q Y | Stored mean / MAE | Re-solved mean / MAE | Local support mean / MAE |
| --- | ---: | ---: | ---: | ---: |
| Rear | .041075 | .006185 / .034891 | .012169 / .028907 | .043061 / .008508 |
| Front | .051832 | .036808 / .015035 | .055494 / .008575 | .050480 / .008556 |

Each rear repeat improves over the re-solved control. Front is effectively neutral in aggregate and one repeat regresses. Resampling the original sites helps but leaves the rear dark. The reference and new-site means are independent estimates from the same translated world. These numbers measure pre-material Q. No replacement beauty render was made.

### What survives the material

![Wall profile in scene-linear Y showing observed, estimated and reference output](wall-profile.svg)

The [material replay](wall_response.py) uses the 64 original observed fragments. They are dielectric, AO one, r ≥ .4 and on the full broad chart branch. Recover the scalar specular weight from 1 − observedDiffuse / (albedo × Q), independently for RGB. Channel deviations from the scalar are below 7.74 × 10⁻⁸. Evaluate the reflected axis from the eye and mapped normal, reuse the same compact coefficients on **both** axes and hold the observed analytic direct terms fixed. With the observed packets this predicts the separate specular term to 5.61 × 10⁻⁹ and final shader RGB to 9.47 × 10⁻⁹. It relies on the captured diffuse weight, so it is a conditional replay. The original FP16 resolve remains an independent check. No Cycles color is used to compute the trial.

| Against the matched denoised Combined, linear Y | Actual resolve MAE | Old origins resampled | Local strip | Strip mean / reference |
| --- | ---: | ---: | ---: | ---: |
| Rear 27 | .024781 | .020764 | .004823 | .034015 / .033929 |
| Front 37 | .007267 | .002343 | .003287 | .026938 / .027618 |

The [unrounded record](../../../logs/pre_editor/lighting-transport/profile.json) also preserves the unfavorable result. Rear absolute Y error against the **noisy** reference rises from .024534 to .035839. Even denoised Combined versus noisy has .032874 MAE there. The raw 32-sample estimate is highly skewed. The front favors resampling alone against Combined. This supports a local transport explanation in conjunction with the blocked segments and independent receiver quadrature. It cannot establish exact expected radiance or qualify a corrected image.

### Can one change to the cut rule fix it?

[Threshold-only trial](refit.py) keeps the original axis, edge masks and all taps. It searches 1,024 possible thresholds using 8 × 8 geometry witnesses, requires evidence for both directions and tests on a separate 17 × 17 lattice. Of 67 distinct axial cells, 64 replay the raw code exactly and three differ by a phase unit. Keep the original codes on mismatches. Six thresholds change. The fit alone took .219 s and the complete comparison 1.24 s after setup. No reference light values are fitted.

- Over 2,337 training and 10,101 test positions on the sheets, held-out summed blocked interpolation weight falls 1,103.29 → 653.26 and fully blocked counts fall 1,062 → 609. At 479 points **both** available edges are fully blocked. Cell 31262-933-785 regresses from zero to 13 fully blocked witnesses.
- At the rear cell, phase 0 → 768/1023 cuts the 221 fully blocked holdouts to zero. On the fixed 27 receivers, stored-coefficient Y MAE falls .034892 → .015198, fresh .029576 → .005987. Across the 293 planar lattice samples fresh MAE barely moves, .022074 → .022021. [Exact scores](../../../logs/pre_editor/lighting-transport/alternatives.json).
- Reject this as a general fix. A better split is possible in this particular cell. A single mask cannot supply a missing origin, and the near-endpoint ambiguity remains. The result supports a representation change in how coverage and visibility are certified.

## Spatial alternatives

### Controlled discontinuity

The [controlled function](spatial_error.py) has smooth outer regions with different levels and a bright compartment .06 units wide on a unit segment. The walls are at .413 and .473 plus a shift of 0, .025, .050 or .075. Test 8,192 midpoint queries per shift. The same number of samples is used in each row at a given budget. Uniform linear blends across the boundaries. Reject discards a neighbor from another region, then renormalizes if any remain. Separate puts one origin inside the thin compartment, distributes the others across the two sides and uses only compatible taps. Absolute error is averaged over the four covered-set means. Bright and dark counts exceed ±.02. Holes count separately, across 32,768 queries.

| Samples | Method | Covered MAE | Smooth-region MAE | Holes | Bright / dark |
| ---: | --- | ---: | ---: | ---: | ---: |
| 8 | Uniform linear | .025054 | .011423 | 0 | 1,425 / 2,792 |
| 8 | Reject | .005782 | .005859 | 1,474 | 0 / 969 |
| 8 | Separate | .005814 | .006099 | 0 | 0 / 1,027 |
| 16 | Uniform linear | .014305 | .008691 | 0 | 1,852 / 1,694 |
| 16 | Reject | .002075 | .002087 | 0 | 0 / 120 |
| 16 | Separate | .001866 | .001898 | 0 | 0 / 0 |

At eight samples rejection has the lowest measured error while omitting almost all of the compartment in three phases. A guarantee of at least one sample per region can also cost some resolution elsewhere. This is a controlled 1D illustration, without a claim that region detection is easy in 3D.

### Real planar footprints

[Placement](footprints.py) reconstructs the original geometry for 133 planar charts, including one used only by the separate wall profile. Of the original 320 lattice positions, 22 curved and 5 point cases were excluded, leaving 293, plus the separately reported wall slice. No curved lift or point-domain generalization is claimed. The [calculation](spatial_error.py) uses the actual post-cut UV for the stored and fresh cut control, reconstructs unsnapped plane coordinates for ordinary bilinear, and re-runs the same rasterizer at double linear density. For **visible** rows reject any tap behind a two-sided solid along the receiver-to-origin segment with a .2 mm terminal tolerance and renormalize. Mark an empty footprint unavailable. These exact queries require geometry and serve as an offline diagnostic. They are not a GL fragment algorithm.

[Inputs and times](../../../logs/pre_editor/lighting-transport/footprints1/times.json) cover 1,320 distinct used taps solved at seeds 101, 102 and 103, 8,110,080 directions. Translation took 10.15 s, placement/selection 1.00 s and solves 8.24/6.19/6.21 s. Whole selected charts would need 2,560 → 7,296 slots (61,440 → 175,104 bytes before packing and directory) and 2,296 → 6,114 solved sites. Only the used taps were traced. The CPU replay of stored interpolation differs from the observed shader by median .000057, P95 .000553, maximum .001569 per hit in max absolute RGB. The comparison retains this discrepancy. Filters, interpolation precision and coordinate reconstruction need an exact runtime check in any migration.

[Spatial results](../../../logs/pre_editor/lighting-transport/spatial.json) report mean over three trial solves against mean over three independent receiver solves, except the single stored product. Blocked counts reflect >1% pre-rejection weight. The common column uses the same 291 available positions. Signed error is trial minus reference. Bright outliers matter even if their average nearly cancels.

| Reconstruction | Blocked | Holes | Covered Y MAE | Common Y MAE | P95 absolute Y | Max absolute Y | Signed Y |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Actual delivered | 4 | 0 | .024111 | .024147 | .084132 | .239027 | +.002331 |
| CPU stored | 4 | 0 | .024106 | .024142 | .084174 | .239104 | +.002337 |
| CPU stored, visible | 4 | 2 | .024173 | .024173 | .084327 | .244579 | +.002489 |
| Fresh cut | 4 | 0 | .022074 | .022104 | .076522 | .272275 | +.003052 |
| Fresh cut, visible | 4 | 2 | .022085 | .022085 | .076772 | .272275 | +.003176 |
| Uncut | 103 | 0 | .032141 | .032222 | .100880 | .725856 | +.012796 |
| Uncut, visible | 103 | 0 | .021630 | .021711 | .074316 | .272276 | +.002485 |
| Double density | 47 | 0 | .020812 | .020875 | .061874 | .510990 | +.005283 |
| Double, visible | 47 | 0 | **.015291** | **.015332** | **.051030** | **.221567** | −.000292 |
| Dense visible only at failed cuts | 4 triggers | 0 | .021594 | .021678 | .076522 | .272275 | +.002096 |

| Lattice view | n | Fresh cut | Uncut visible | Double | Double visible | Four-trigger policy |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Source | 63 | .010267 | .009890 | .017527 | .008719 | .009999 |
| Passage | 54 | .009212 | .008947 | .013706 | .007103 | .009212 |
| Grazing | 61 | .039278 | .039351 | .027303 | .027596 | .040182 |
| Hall | 55 | .006716 | .006535 | .019548 | .006484 | .006716 |
| Contact | 60 | .042634 | .041192 | .025218 | .025123 | .039651 |

Current cuts are useful. Simply removing them raises error and produces the largest outlier. Denser spacing alone regresses three views and retains a large outlier. Denser support with exact visibility reduces pooled error about 31% vs the fresh control. Across the three trial seeds individually the respective MAEs are .01688/.01704/.01878 vs .02397/.02529/.02367. Ordinary double density wins slightly over its visibility variant in Grazing. Switching only when the original footprint has blocked weight barely helps and worsens Grazing. A failed segment is a high-priority diagnostic but it cannot identify all undersampling or uncertainty. The views are clustered within one scene. There is no independent-scene or aesthetic acceptance claim.

### A fixed-byte surface lookup failed

The [design](PATCH_PLAN.md), [geometry builder](patches.py) and [evaluation](patch_error.py) make the cost of support explicit. The builder places an auxiliary lattice with four subdivisions per interpolation cell per axis. It groups short, clear neighbors, chooses representatives by component and farthest uncovered origin and assigns each address a byte index or zero. Query four addresses, select the nearest component, discard unlike neighbors and renormalize. No runtime visibility query enters that answer. All allocation, origins and assignments are fixed before evaluating the receivers. This remains a CPU simulation of a possible GL lookup.

- [Physical layout](../../../logs/pre_editor/lighting-transport/patch1/layout.npz) and [encoded values](../../../logs/pre_editor/lighting-transport/patch1/payload.npz) require 25,200 label bytes, 1,596 bytes of extra chart descriptors and 32,640 bytes for 1,360 24-byte records including a component lane. **59,436 vs 61,440 bytes** across these charts. All per-chart limits hold, excluding unchanged directory, alignment and any new GL allocation overhead. The prototype stores enough data for these whole charts. It leaves 159 of 737 inferred groups unserved and 1,237 invalid grid addresses. The groups depend on discretization and proximity tests.
- [Timings](../../../logs/pre_editor/lighting-transport/patch1/times.json) were 10.58 s translation/index, 1.46 s construction, 1.75 s holdouts and 8.63/6.85/6.51 s for the three complete solves, 8,355,840 primary directions. A naive GL implementation reads four label indices and up to twelve coefficient vectors plus metadata. The performance of that gather is unmeasured. The design already fails coverage and accuracy.
- [Independent surface probes](../../../logs/pre_editor/lighting-transport/patch1/result.json) sampled 64 area-weighted triangle positions per chart, 8,512 total. These test geometry, including places absent from the cameras. Of those, 123 have no answer. On the remaining 8,389, points with >1% blocked weight increase from 477 to 599, fully blocked from 367 to 478. There are 439 new blocked cases from clean controls and 317 newly clear. An island label cannot represent arbitrary visibility inside a nonconvex domain. Even a clear path from a grid node to its representative does not certify the neighboring continuous receiver.
- Six of 293 camera sites are unsupported. On the common 287, Y MAE rises .022447 → .034659 and **all five views regress**. Grazing goes .039278 → .084741. Yet the selected rear wall improves .029576 → .007967. Reject the format. Optimizing for that wall would have led to a different, worse decision. This is the reason for requiring held-out surface coverage and a safe failure state before adoption.

### Diffuse changes after material response

At exactly the 293 lattice positions above, keep analytic direct, reflected radiance, normals, material and AO fixed. Replace **only** the incident Q used by the diffuse term. The [conditional replay](transfer.py) obtains each RGB multiplier as observed pre-AO diffuse / observed Q. The minimum input channel is .00155, all multipliers are within the albedo × (1 − metal) bound and all AO values are one. Nine rows have zero diffuse throughput. Recombining the independently recorded terms with original Q matches final shader RGB to 5.03 × 10⁻⁸ and the actual resolve to .000484. This tests the leverage of changing one term. A live shader that uses the same chart for broad gloss would also change its reflected term, as in the separate wall replay.

[Scores](../../../logs/pre_editor/lighting-transport/transfer.json) compare the predicted linear color at the same pixels to frozen Cycles Combined. Counts show changes in absolute Y error exceeding .001 in either direction relative to the original shader. That reporting threshold is only a count convention.

| Source of diffuse Q | Y MAE | RGB MAE | P95 absolute Y | Better / worse |
| --- | ---: | ---: | ---: | ---: |
| Original shader replay | .019290 | .019473 | .073834 | — |
| Fresh cuts | .018651 | .018853 | .073121 | 115 / 83 |
| Double density alone | .020403 | .020510 | .088496 | 127 / 81 |
| Double plus exact visibility | .016980 | .017174 | .074278 | 129 / 77 |
| Compact at receiver | .015835 | .016179 | .072430 | 129 / 81 |
| Explicit integral at receiver | .015798 | .016160 | .072470 | 131 / 79 |

The actual FP16 resolve MAE is .019303. The fixed-byte patch on its 287 supported hits gives .018824 vs .017866 for fresh cuts. Against the noisy image the 293-hit fresh-cut and dense-visible MAEs are .096425 and .095818. Against Combined the latter improves the mean by about **9%** relative to fresh cuts, much less than the 31% improvement in Q. Its P95 worsens slightly. Density alone reverses its pre-material ordering. Even the explicit same-position incident integral leaves substantial error in these views. It estimates one component with sampling uncertainty. The final shading also depends on other paths. Surface support deserves a redesign but cannot meet the overall visual target alone.

### Does one view or chart drive the comparison?

The [sensitivity check](verify.py) compares fresh cuts directly with double density plus exact visibility, using the same saved points and seeds. Its baseline differs from the **original shader** used for the counts above. There are 132 distinct charts among the 293 lattice hits. The 133rd built chart, 88084, occurs only in the additional wall slice. The slice contributes no extra votes here.

| Absolute error in linear Y | Hits better / worse by >.001 | Charts with a lower mean | MAE with each chart weighted equally, fresh → dense visible | Pooled relative reduction when omitting one chart at a time |
| --- | ---: | ---: | ---: | ---: |
| Q before the material | 154 / 116 | 77 of 132 | .019328 → .013101 | 26.8–34.4% |
| Predicted color against Combined | 111 / 79 | 70 of 132 | .013161 → .012024 | 6.0–12.4% |

Grazing and Contact together account for 88.7% of the net reduction in absolute Q error. Contact alone contributes 63.7% of the reduction in predicted color error. Excluding Contact leaves 4.2% improvement in predicted color. Mean error falls in all five views against Combined, yet P95 rises in Source, Passage and Hall. The average advantage survives any single chart omission. It is distributed unevenly and changes with the output quantity. These are descriptive sensitivity ranges on clustered observations, without statistical confidence or scene-generalization claims. Preserve both the high-gain contacts and the regressions as tests.

## OpenGL and total cost

The [isolated GL experiment](lookup.py) times only directional lookup and evaluation with a hidden OpenGL 4.5 context on an RTX 3070 Laptop GPU, NVIDIA 610.88. It uses a single 1,920 × 1,080 fullscreen triangle, 4× MSAA RGBA16F, verified 16× AF setting, zero gradients at level zero, a synthetic 1,024 × 880 seven-layer half texture and a CPU-checked resolve. No early-Z, production material, cut logic, real scene traversal, shadow pass, present or Editor work is timed. The ordinary captures preserve High shadows throughout. H6 omits any extra frame rotation. RGB SH4 uses all 12 numerical lanes in three reads, so a real cut needs separate metadata or a fourth layer.

Twelve warm-up blocks precede 48 shuffled blocks. A timer query encloses four draws per case. Both access patterns share subpixel jitter in each block. [Raw timings](../../../logs/pre_editor/lighting-transport/gl1/times.csv), [readbacks](../../../logs/pre_editor/lighting-transport/gl1/checks.json) and [summary](../../../logs/pre_editor/lighting-transport/gl1/result.json). Maximum checked channel error .000428 across five locations per program. Table times are milliseconds per draw, median / P95. Memory estimates retain Temple's footprint, current table, visibility and one code lane, rounded to full RGBA16F layers. H6 assumes a free common frame. No compression or lower-resolution texture is assumed.

| Data | Timed layers | Local 126 × 70 | Spread 1,008 × 864 | Bytes/slot with code | Same layout MiB |
| --- | ---: | ---: | ---: | ---: | ---: |
| Compact | 3 | .05453 / .06323 | .05491 / .06349 | 24 | 31.505 |
| RGB SH4 | 3 | .05440 / .06298 | .05478 / .06349 | 32 | 38.380 |
| Y + chroma | 5 | .08883 / .10317 | .09011 / .10368 | 40 | 45.255 |
| H6 | 5 | .08883 / .10308 | .08998 / .10359 | 40 | 45.255 |
| RGB SH9 | 7 | .12339 / .14336 | .12672 / .18249 | 56 | 59.005 |

Full RGB SH9 was slower in all 48 paired spread blocks, median +.07219 ms. Its current-layout increment is 27.5 MiB. Even a 16-bit separate cut for RGB SH4 would add 1.719 MiB above compact before overhead. With only 519,084 spare bytes, a 32-byte RGB SH9 increment could cover at most 16,221 existing slots before indirection, packing and replacement costs. Moving to a higher tier would require actual admission. The isolated texture plus targets consumed 133,406,720 nominal bytes. Sampled free device memory was 7,552 → 7,409 → 7,548 MiB. No reservation or whole-frame pass follows from this microbenchmark.

The three observer sessions had managed peaks of [3,703,990,706](../../../logs/pre_editor/lighting-transport/Source/gpu-memory.csv), [3,299,159,502](../../../logs/pre_editor/lighting-transport/Passage/gpu-memory.csv) and [2,896,517,866](../../../logs/pre_editor/lighting-transport/Grazing/gpu-memory.csv) bytes, 8 GiB limit, zero refusals, zero live bytes at exit, no shader fallback and normal shutdown. Diagnostics neither certify continuous residency nor measure qualification workloads.

The Temple trials traced **18,941,952** incident directions in all, 0.763% of the historical build count, plus the tiny analytic fixture. CPU visibility queries and Blender scene translations are separate. There was no new scene-wide bake, Editor build, perf campaign, texture downgrade, production shader change or Editor modification. Retain the [existing performance and recovery limits](../LIGHTING_SIGNAL_DELIVERY_PUBLICATION_RECEIPT.md) and the [Owner review boundary](../LIGHTING_REPRESENTATION_TRANSPORT_OWNER_REVIEW.md).
