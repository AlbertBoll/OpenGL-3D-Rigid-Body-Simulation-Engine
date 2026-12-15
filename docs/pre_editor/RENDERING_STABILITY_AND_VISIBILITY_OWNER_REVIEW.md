# Rendering stability and residual visibility

**Private candidate for Owner review · 14 December 2026 · acceptance pending**

The ordinary Confirmed Editor reproduced the reported renderer exit. A full-screen selection needed **132,742,800 bytes** when only **86,077,440 bytes** were admissible. A normal budget refusal reached the fatal frame-error path. The candidate processes the same samples in overlapping bands when the whole scratch image cannot fit. The final navigation run lasted **111.8 s after first presentation**, with the original lighting ceiling, physical 1080p and 4× MSAA. It exited normally.

The candidate removes the blue L, floor wedges and two strips below the carving. It preserves open geometry and the directly lit threshold. One lower trim strip and a bright ledge remain. **The upper Entry reflection remains missing.** It needs reflected light from nearby surfaces.

**Four of eight strict Recovery windows passed**, including both Atrium windows. Moving Frontage, both Terrace windows and moving Warehouse missed at least one limit. Moving Frontage P99 reached 13.8175 ms against 11.09493 ms. All eight windows met the preferred absolute targets.

[Open the interactive comparisons](stability/compare.html) · [Candidate manifest](stability/candidate.json) · [Ordinary visit measurements](../../logs/pre_editor/stability/stability.json) · [Ray measurements](../../logs/pre_editor/stability/final-rays.json)

## Open the isolated candidate

The review target is [candidate.json](stability/candidate.json), with ordinary executable `58a48a3e…`, map `0def9b17…` and archive `71fba87f…`. The earlier `review.json` and the A–E trials are retained for diagnosis. Only the final F measurements describe the submitted map.

From the worktree root, run `python -B docs/pre_editor/stability/open_review.py --site replay` for the saved failure view. Use `sill`, `carving`, `corner`, `doors`, `rings`, `portal` or `entry` in place of `replay` for the comparison poses. The launcher verifies the parent archives, uses a separate project, binary and profile, and requests 64 MiB. It leaves the installed Editor and the original private copies alone. `--check` alone verifies the archive chain and scene bindings without opening the Editor.

At the replay pose, select the lion, then the wall decal to its lower left. Change the view, maximize and restore the viewport, and switch between those selections. Look for a continuous contour and the correct entity in Properties. At the sill and carving, compare the dark tile courses immediately outside the trim. In Entry, compare the top of the upper right window against Cycles. The interactive viewer uses local files. Its controls were checked in a script harness and the native images were inspected separately. A live browser rendering check was unavailable.

## Renderer failure and correction

[Owner log](../../logs/pre_editor/stability/owner/GEngine.log) · [Unmodified replay](../../logs/pre_editor/stability/replay/GEngine.log) · [Refused request](../../logs/pre_editor/stability/replay/gpu-memory.csv) · [Replay actions](../../logs/pre_editor/stability/replay/actions.csv)

The Owner log records 401 static draws at 07:17:22 and the stage 4 selection-storage failure at 07:18:20, a 58 s interval. The original log has no allocation size or input history. I replayed the saved camera, display preferences and project in the byte-verified ordinary Confirmed Release binary `d411c772…`. At 07:26:35 the same 401 draws bound. Hovering and selecting the lion, then hovering and selecting the nearby decal, produced the same category 0 Renderer / submission code 0 exit at 07:27:43. The last click was at client coordinates (370, 454) in this profile. The Owner’s exact mouse path is unknown.

### Why the request failed

* **Lighting had already succeeded.** The 64 MiB ceiling admits 65,915,596 bytes, including 7,340,032 bytes of exterior visibility. The bind message counts the remaining 58,575,564. CPU staging used 58,704,840 bytes. The texture upload, viewport, shadows, environment, meshes and driver allocations compete for space on the same 8 GiB laptop GPU.
* **The projected footprint changed.** Selection normally bounds the projected mesh, pads the edge and rounds to 64-pixel increments. Bounds crossing the near plane or behind the eye can require the whole viewport. The lion used a shared stencil/depth variant, 448 × 832 and 11,933,376 bytes. The overlapping selection with a non-depth-writing decal required a separate mask, two layers and the full 1920 × 1080 target. This growth occurred without a resolution change.
* **The request is accounted for.** Each pixel needs four samples of depth and two-channel mask (4 + 8 bytes per sample), plus a 16-byte resolve. A one-byte occupancy image adds 240 × 135 bytes. The total is 1920 × 1080 × 64 + 32,400 = 132,742,800 bytes. The replay ledger records exactly one refusal, classified as viewport storage. The submission code is the reporting domain.
* **The pressure reading was decisive.** The managed live count at first present was 6,379,988,388 bytes. Peak was 6,391,921,764, an increase equal to the lion scratch. Even at that peak, capacity less managed charges and the 1 GiB reserve left 1,124,271,004 bytes. For a static set above 32 MiB the growth check also uses current NVX availability for allocations of at least 4 MiB. Subtracting the same reserve left just 86,077,440 bytes. The shortfall was 46,665,360 bytes. Reclaiming the lion alone could not cover it. The guard refused before allocating the new GL store. The evidence establishes real admission pressure. Physical GL out-of-memory was never reached.
* **Lifetime matters.** There are eight cache slots per view for different depth sharing, layer and multisampling combinations. A matching larger store can serve smaller regions. Deselecting keeps the store warm. Transactional growth temporarily charges both old and new storage. A pending lighting generation remains charged through its last owner and retirement drain. There was one lighting bind, no hot replacement, no accumulating sequence of live charges and zero managed bytes after exit. GPU commands and delayed driver release can outlive a logical deallocation. The board samples, WDDM budget and renderer ledger overlap and cannot be summed. These visits found no evidence of double charging or a persistent leak. They cannot identify every unrelated desktop allocation.

### What changed

The [budget implementation](stability/source/GEngine/src/Core/GpuMemoryBudget.cpp) and [header](stability/source/GEngine/include/GEngine/Core/GpuMemoryBudget.h) expose a read-only estimate using the same growth calculation as the charge. The actual resize still decides admission. The reserve, legacy threshold, device limits and lighting tiers are unchanged.

[Frame submission](stability/source/GEngine/src/Renderer/FrameSubmission.cpp) keeps the compatible warm path. A cold request plans the scratch and any owner edge or ID stores together. It tries the complete extent when affordable, then progressively smaller row counts. It retains full width, sample pattern, coverage, depth, resolve precision, shader and physical outline width. Neighbourhoods overlap by the maximum shader reach on both sides, 27 rows in the observed two-layer case. Each destination row is composited exactly once. Split coverage is never reused as a whole image. Picking and the original viewport attachments stay in place.

If even a minimum band is unavailable, the cold path can finish outstanding work and retire that view’s private scratch before resampling availability. This can stall. Under persistent denial the outline is temporarily unavailable, a warning is logged and allocation is retried after 250 ms. Picking and Properties remain active. A lost budget race is recoverable. Real driver errors, invalid targets and unrelated failures still propagate. Under pressure, extra bands cost additional draws and may reduce selection throughput.

### Stability evidence

| Visit | Time after first present | Peak managed MiB | Peak board MiB | Frames composited | Budget refusals | Exit / live managed bytes |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| [Confirmed replay](../../logs/pre_editor/stability/replay/gpu-memory.csv) | 68.3 s | 6095.81 | 6926 | 444 | 1 | 1 / 0 |
| [Corrected binary, Confirmed map](../../logs/pre_editor/stability/trial/gpu-memory.csv) | 91.0 s | 6165.44 | 7007 | 10,589 | 0 | 0 / 0 |
| [Injected refusal, test link](../../logs/pre_editor/stability/refusal/gpu-memory.csv) | 25.1 s | 6090.12 | 6938 | 628 | 1 | 0 / 0 |
| [Final Release and map](../../logs/pre_editor/stability/navigation/gpu-memory.csv) | 111.8 s | 6165.44 | 7017 | 10,628 | 0 | 0 / 0 |

The [clean Release build](../../logs/pre_editor/stability/band2.json) recompiled the affected consumers against the inherited mirror and matched the parent layout checks. In the [same-scene trial](../../logs/pre_editor/stability/trial/GEngine.log), 83,783,680 bytes remained at the problematic change. A 540-row store used 66,371,520 bytes. Combined with the retained lion slot this was 78,304,896 bytes. A subsequent 1536 × 1080 shared request reused the policy at 135 rows with just 10,862,592 bytes of headroom. The small selection is [pixel-identical](../../logs/pre_editor/stability/trial/snap2.png) to the [original successful pick](../../logs/pre_editor/stability/replay/snap2.png) across the client image. The [larger pick](../../logs/pre_editor/stability/trial/snap4.png) now completes.

The [final 64 MiB visit](../../logs/pre_editor/stability/navigation/GEngine.log) used the packaged binary and corrected map. The [input record](../../logs/pre_editor/stability/navigation/actions.csv) spans 92.5 seconds with 19 right-button camera turns and 27 click actions, including viewport maximize and restore. [First selection](../../logs/pre_editor/stability/navigation/snap2.png) · [Second selection](../../logs/pre_editor/stability/navigation/snap4.png) · [Expanded view](../../logs/pre_editor/stability/navigation/snap10.png) · [Late selection](../../logs/pre_editor/stability/navigation/snap13.png). The display rectangle changes with the layout. The underlying draw target stays at 1920 × 1080, four samples, five 4096 shadow layers. The final visit peaked at 7,017 MiB on the board, 151 MiB below the working limit. Its four logged scratch configurations serviced 10,628 selection frames. It still used up to 14 composite draws per frame under pressure. The final lion screenshot differs from the original at 27 client pixels with the new map active. This is a bounded test on one RTX 3070 Laptop GPU. It does not qualify arbitrary hardware, multiple contexts, full GPU loss or every selection mode.

A [separate fault-injection link](stability/refusal.py) forced one viewport charge to lose its budget race, held reported selection headroom at zero for five seconds, then capped it at 6 MiB. [Properties during denial](../../logs/pre_editor/stability/refusal/snap1.png) and [restored outline](../../logs/pre_editor/stability/refusal/snap3.png) show the same selected lion. The [log](../../logs/pre_editor/stability/refusal/GEngine.log) records a 416-row store, 5,966,688 bytes, after one warning. No second pick intervened. The simulated failure is excluded from the candidate and all scored sessions. For a second, stationary [injection test](../../logs/pre_editor/stability/outline/GEngine.log), the renderer composited three bands on each of 809 selection frames. Both [restored](../../logs/pre_editor/stability/outline/snap2.png) [captures](../../logs/pre_editor/stability/outline/snap3.png) match the original full-store pick in every RGB pixel of the 1280 × 810 client. The [denial image](../../logs/pre_editor/stability/outline/snap1.png) differs at 2,970 pixels. This checks the shared outline at that pose, without claiming exhaustive seam coverage.

Both the [unmodified opening](../../logs/pre_editor/stability/replay/opening.csv) and [corrected opening](../../logs/pre_editor/stability/navigation/opening.csv) report that the Kloppenheim sky's published preview image could not be read. This is a separate asset-card error. The environment, scene draw and selection checks completed on the corrected run. The thumbnail issue remains.

## What the five screenshots show

All five originals are preserved with their hashes in the [initial evidence](../../logs/pre_editor/stability/initial.json). The pairs below are real Editor framebuffers. Each pair holds the pose, shader, materials, display transform, physical size, MSAA and lighting configuration fixed. Screenshot 05 uses a retained matching camera. For 01–04 I located the same geometry and used representative cameras. Pixel deltas compare the matched Editor renders. The cropped desktop screenshots are linked separately. Coordinates below are zero-based from the upper left.

| Owner image | Confirmed → candidate | Observation |
| --- | --- | --- |
| [01](../../logs/pre_editor/stability/owner/leak%20light_01.PNG) | [Portal before](stability/portalBefore.png) → [after](stability/portalF.png) | At (720,704), (757,703) and (711,740), one of four eye samples sees through the model. At (671,901), every one of 128 sun-disk rays is open and the direct term supplies most of the bright brick response. At (669,905) all 128 are blocked. Closing the surround or darkening the threshold would erase visible geometry or real light. |
| [02](../../logs/pre_editor/stability/owner/leak%20light_02.PNG) | [Ring handles before](stability/ringsBefore.png) → [after](stability/ringsF.png) | Both the blue floor patch and the warm rectangular strips sample through solids. The floor has two supported sides. Its new split follows the measured obstruction. The upper bar and right mark disappear, but the lower bar at (398,858) retains fully obstructed weight. Its [support grid](../../logs/pre_editor/stability/field3.log) has one exposed anchor, two reachable groups and a duplicated corner. The two-edge fit cannot certify that footprint. |
| [03](../../logs/pre_editor/stability/owner/leak%20light_03.PNG) | [Carving before](stability/carvingBefore.png) → [after](stability/carvingF.png) | Both blue lines below the recess came from the floor filter. They disappear. The stone lip at (670,760) has partially blocked support, with estimated irradiance above the independent check. The floor correction does not resolve the whole ledge. |
| [04](../../logs/pre_editor/stability/owner/leak%20light_04.PNG) | [Left foot before](stability/cornerBefore.png) → [after](stability/cornerF.png) · [Both doors before](stability/doorsBefore.png) → [after](stability/doorsF.png) | The oblique close-up isolates the triangle by the left foot. A column obscures much of this angle. The second view shows the surviving right-hand line. At (1265,721), (1528,818) and (1628,855) the centre and all four MSAA rays escape. The line is background visible through a real opening. |
| [05](../../logs/pre_editor/stability/owner/leak%20light_05.PNG) | [Sill before](stability/sillBefore.png) → [after](stability/sillF.png) | A displaced sample behind stone supplied the blue L. A different sample behind brick supplied the opposite triangle. The corrected filter uses the near edge. A residual 1.89% of the weight at (559,807) is obstructed. |

At the blue L, (1498,842), linear luminance was 0.03934, of which 0.02412 was diffuse and 0.01522 reflected. Direct and background contributions were zero. The broad reflected term shares the local support error. The bright wedge at (559,807) also had zero direct and background contributions. The [retained grid test](scalable_lighting/grid.json) separately identifies the regular blue and red viewport lines. The real floor patches follow the surface chart and change under the map correction with the same overlay. No overlay or selection colour was used to classify a light leak.

### Independent transport checks

The table reports irradiance divided by π at the geometric normal, **before** material and display response. Native RGB values come from the full resolution display framebuffer. A blocked sample is one with an intervening surface on its segment from the receiver. Each independent point uses a 2,048-direction six-bounce estimate. Sampling noise limits the precision of each estimate.

| View and pixel | Confirmed | Candidate | Independent | Native RGB before → after |
| --- | ---: | ---: | ---: | --- |
| Sill (1498,842) | 0.24925 | 0.02870 | 0.04972 | 92, 103, 117 → 24, 22, 20 |
| Sill (1513,817) | 0.24925 | 0.02893 | 0.03582 | 85, 98, 114 → 18, 17, 16 |
| Sill (559,807) | 1.01529 | 0.03209 | 0.02719 | 128, 126, 128 → 12, 10, 9 |
| Sill (565,819) | 0.03335 | 0.03335 | 0.03734 | 23, 22, 21 → 23, 22, 21 |
| Carving (627,802) | 0.37670 | 0.00870 | 0.01366 | 111, 127, 149 → 6, 5, 4 |
| Carving (1366,797) | 0.14455 | 0.01911 | 0.01483 | 79, 93, 113 → 18, 16, 15 |
| Carving (670,760) | 0.03330 | 0.03330 | 0.00632 | 38, 42, 49 → 38, 42, 49 |
| Corner (242,877) | 0.62763 | 0.01373 | 0.01572 | 135, 134, 137 → 9, 8, 7 |
| Corner (336,867) | 0.65606 | 0.01519 | 0.01131 | 155, 157, 163 → 11, 10, 10 |
| Ring handles (394,824) | 0.25663 | 0.00771 | 0.00490 | 142, 121, 94 → 3, 2, 2 |
| Ring handles (398,858) | 0.23375 | 0.23375 | 0.00247 | 138, 114, 86 → 138, 114, 86 |
| Ring handles (1580,833) | 0.20545 | 0.00254 | 0.00145 | 131, 111, 84 → 3, 3, 2 |
| Ring handles (1641,881) | 0.16997 | 0.00326 | 0.00459 | 63, 76, 94 → 0, 0, 0 |

[Display deltas](../../logs/pre_editor/stability/comparison.json) · [Six-bounce and solar checks](../../logs/pre_editor/stability/cuts1-paths.json) · [Ring door checks](../../logs/pre_editor/stability/wood1-paths.json) · [Earlier independent sill batch](../../logs/pre_editor/stability/contactA-spot.json)

The earlier sill batch gave 0.03171 at (1498,842) and 0.03120 at (559,807). The larger batch in the table gives another estimate at each point. Both separate the dark receiver from its displaced sources. In the earlier batch, sites 789326 and 789327 had E/π 0.26224 and 1.33718. Of 2,048 first hits, 1,290 and 1,196 respectively were one-sided back hits. Neither receiver had any. Moving or clamping the site's baked energy would affect other receivers as well.

### Wider visual checks

The [nine final readbacks](../../logs/pre_editor/stability/checks.json) used the unchanged native shader. Peak managed storage was 6,379,997,348 bytes and sampled board occupancy peaked at 6,911 MiB. All nine closed without refusals or live charges. Mean absolute display luminance error versus the retained Cycles image on a 0–255 scale moved from 3.3046 to 3.3028 in Portal, 4.4839 to 4.4830 in Entry, 2.2004 to 2.1939 on [Stairs](stability/stairsF.png) and 3.4321 to 3.4320 in [Gallery](stability/galleryF.png). These are small whole-image changes. The local comparisons show both the benefit and the residuals more clearly.

### How the contact change works

The [offline partitioner](stability/source/tools/directional_lightmap/spatial/barriers.py) addresses an error in assigning support. The old split came from the segment between actual sample sites. A relocated or duplicated padding site can be well away from the nominal corner. The split can then put a sliver of the visible receiver on the wrong side.

The change considers existing interrupted cells on ordinary spatial sheets where the back-face tests disagree. It needs a correctly placed clear anchor. It projects a small grid, including the rim, onto the actual receiving sheet and checks visibility to the four sites. If a group stays unreachable, the existing zero-phase encoding selects the supported side. Where both groups are reachable, only a complete edge opposite two displaced points on the same grid lines can use the existing quantized split solver. The solver must reduce blocked weight. Ambiguous contacts keep their earlier encoding. No camera, entity name, material, screenshot colour or tuned location enters the builder.

The [incremental replay](stability/contacts.py) screened 54,623 mixed cells and changed 1,601 cut words in approximately 15 s after the geometry survey. [Byte verification](../../logs/pre_editor/stability/final-preservation.json) reconstructs the entire new file by changing only those two-byte words. All 1,653,431 sites, stored lighting coefficients, lookup tables, transforms, exterior visibility, texture layout, material response and shader keys stay intact. There was no full-scene rebake. The hot rendering path adds no new lighting branch.

| Independent support survey | Eligible | Confirmed valid | Candidate valid | Gained | Lost |
| --- | ---: | ---: | ---: | ---: | ---: |
| Eleven cameras | 405,198 | 403,650 | 403,659 | 9 | 0 |
| Area samples | 15,087 | 14,797 | 14,797 | 0 | 0 |

[Survey replay](../../logs/pre_editor/stability/contactF-coverage.json) retested all touched survey hits, 2,998 camera and 41 area positions, with the original footprint test. Unchanged addresses and coefficients retain the earlier results. All eligible points are assigned. Assignment alone does not guarantee valid support. The three prior zero-energy area samples remain. Unsupported or partially obstructed footprints, sparse coverage of small lips and curved trim, and the [prior contact limits](scalable_lighting/DIAGNOSIS.md) remain open. The [additional lion angle](stability/lionBefore.png) also shows bright trim where a centre ray reaches the assigned site but the measured transport at the receiver is much lower. At (511,687) it is 0.6364 in the map and 0.0042 in the independent check. Segment visibility alone cannot correct every radiance discontinuity.

The exploratory maps and their failures were retained. [Initial split](../../logs/pre_editor/stability/contactA-coverage.json) lost 313 previously valid camera hits. [Second](../../logs/pre_editor/stability/contactB-coverage.json) lost two area hits. [Anchored edge](../../logs/pre_editor/stability/contactC-coverage.json) and [one-sided refinement](../../logs/pre_editor/stability/contactD-coverage.json) preserved the samples but missed the ring-door wedge. A [broader refit](../../logs/pre_editor/stability/contactE-coverage.json) lost four camera hits and one area hit. Only the bounded final map is included in the candidate.

## Entry goes to Reflection Qualification

[Cycles](native_closeout/matched-entry.png) · [Confirmed](scalable_lighting/confirmedentry.png) · [Candidate](stability/entryF.png) · [Pass measurements](../../logs/pre_editor/stability/glass.json) · [Mirror rays](scalable_lighting/visibility.json)

The missing upper pane needs **incident radiance from finite surfaces**. The roughness-zero dielectric has a black base. Diffuse irradiance exists, but multiplying by this base cannot restore a mirror reflection. The retained 2,049 geometric glass rays all hit the interior, with median travel of 9.29 m. The most frequent hits were brick (852), the metal door (366), arch stone (336), trim (200) and ceiling plaster (181). None escaped.

In the upper-right rectangle x = 1592–1919, y = 222–445, 31,810 pixels met the black-base, zero-roughness, ambient occlusion above 0.5 and refined-visibility conditions. All had positive unoccluded environment gloss, zero exterior transmission and zero reflected output. The final native view is black at 31,810 of those pixels. The matched reference has 14,470 above or equal to display luminance 16, including 13,653 with positive indirect glossy contribution. Mean linear reference luminance is 0.00775. The reconstructed indirect glossy contribution averages 0.00778, direct gloss is zero and diffuse contributes about 0.00000028. The individual passes and filtered beauty need not sum exactly.

A finer exterior mask can tell the renderer where the sky is visible. It cannot supply the arch's reflected colour or parallax. Opening the mask would put the environment through an occluder. The [earlier cross and grille investigation](scalable_lighting/DIAGNOSIS.md) also found situations where the exterior really was visible. Those need to stay distinct.

**Qualification case to carry forward.** Keep the registered Entry camera, the upper-pane crop, the first-hit material distribution and the glossy passes. Evaluate an incident-radiance representation capable of local occlusion, parallax and off-screen return under small camera moves. Check it against the same reference, the existing exterior glass controls, Bistro and the unchanged material model. Include motion stability, resource lifetime and cost. No reflection provider, special glass rule or extra scene was introduced here.

## Bounded cost against Recovery

[All windows and memory](../../logs/pre_editor/stability/cost/windows.json) · [Frontage trace reduction](../../logs/pre_editor/stability/cost/tail.json) · [Original moving Frontage finding](scalable_lighting/INDEX.md#moving-frontage-in-the-64-mib-build)

One ordinary Release visit per scene used the inherited collector, automatic lighting admission, parked and moving windows of 2,000 intervals each and the original independent ETW reduction. The paired observer and fault injection were absent. Tables give submission FPS / P95 ms / P99 ms. The strict limits allow 5% FPS loss, P95 growth of the greater of 5% or 0.2 ms, and P99 growth of the greater of 5% or 0.5 ms. Comparisons use unrounded values. This does not qualify presentation or scanout.

| Scene and window | Recovery | Candidate | Strict result or missed metrics |
| --- | ---: | ---: | --- |
| [Frontage](../../logs/pre_editor/stability/cost/frontage.json) parked | 117.61 / 9.6714 / 10.5174 | 124.03 / 8.9018 / 9.6678 | PASS |
| [Frontage](../../logs/pre_editor/stability/cost/frontage.json) moving | 115.16 / 9.6187 / 10.5666 | 113.77 / 10.5798 / 13.8175 | P95, P99 |
| [Atrium](../../logs/pre_editor/stability/cost/sponza.json) parked | 123.07 / 9.1203 / 9.4539 | 125.22 / 9.0414 / 9.3438 | PASS |
| [Atrium](../../logs/pre_editor/stability/cost/sponza.json) moving | 116.22 / 9.6524 / 10.1180 | 123.61 / 9.1477 / 9.4734 | PASS |
| [Terrace](../../logs/pre_editor/stability/cost/terrace.json) parked | 114.64 / 10.0370 / 10.7681 | 109.54 / 10.8603 / 11.7208 | P95, P99 |
| [Terrace](../../logs/pre_editor/stability/cost/terrace.json) moving | 106.92 / 11.3642 / 12.2568 | 104.02 / 11.8948 / 13.1556 | P99 |
| [Warehouse](../../logs/pre_editor/stability/cost/warehouse.json) parked | 294.21 / 3.9903 / 4.2584 | 293.61 / 4.0224 / 4.3177 | PASS |
| [Warehouse](../../logs/pre_editor/stability/cost/warehouse.json) moving | 290.44 / 4.1978 / 4.8936 | 290.05 / 4.5046 / 5.0083 | P95 |

**4/8 strict windows passed.** 8/8 met the preferred 60 FPS, 16.67 ms P95 and 20 ms P99 thresholds. The absolute targets do not waive relative misses.

Moving Frontage P99 was 10.5666 ms at Recovery, 12.1631 ms in the previous release and **13.8175 ms** here. The cap remains 11.09493 ms. This visit also misses P95, 10.5798 against 10.099635 ms. There were 64 over-limit P99 intervals, up to six consecutive, compared with 29 and two previously. The median was 8.48705 ms. Median time to the first event 178 on the submission thread went from 7.581 ms in the ordinary group to 11.106 ms among over-limit intervals. The remaining portion went from 0.810 to 1.013 ms. These observations cannot apportion CPU work, GPU waits or scheduling. No replacement visit was taken to clear the miss. The Frontage scene and shader match the prior build. The new Atrium asset is absent from Bistro. This does not establish the cause of the tail.

| Timed visit | Open s | Peak WDDM local MiB | Minimum simultaneous WDDM margin MiB | Peak board MiB |
| --- | ---: | ---: | ---: | ---: |
| Frontage | 66.14 | 5066.53 | 2182.47 | 5538 |
| Atrium | 65.16 | 6442.34 | 791.62 | 6980 |
| Terrace | 63.92 | 5067.03 | 2181.97 | 5540 |
| Warehouse | 6.98 | 1397.25 | 5851.75 | 1871 |

The ordinary collector samples process-local usage and board occupancy on different schedules. Reported peaks are observations. Timed Atrium peaked at 6,980 MiB, 188 MiB below the 7,168 MiB working limit. The timing launcher retained automatic tier selection. The 64 MiB tests and the timing run use the identical Atrium payload.

### Preserved Bistro and Warehouse controls

The [ordinary client-image comparison](../../logs/pre_editor/stability/controls.json) found zero different RGB pixels inside the 901 × 504 displayed scene rectangle in each retained control. This excludes the three-pixel focus border and the rest of the Editor interface. There were 7,458 changed border pixels in each Bistro image and 178 further UI pixels in Terrace. The whole Warehouse client matched. This compares the settled client images. The physical render target remains 1920 × 1080. Scene, project, shader, view settings and draw configuration match the retained release for each control.

[Frontage prior](../../logs/pre_editor/scalable-lighting/resident/release/frontage-candidate-timing/settled.png) · [Frontage candidate](../../logs/pre_editor/stability/cost/release/frontage-candidate-timing/settled.png) · [Terrace prior](../../logs/pre_editor/scalable-lighting/resident/release/terrace-candidate-timing/settled.png) · [Terrace candidate](../../logs/pre_editor/stability/cost/release/terrace-candidate-timing/settled.png)

## Recovery and scope

[Verified checkpoint identities](../../logs/pre_editor/stability/final-preservation.json) · [Original recovery guide](scalable_lighting/RECOVERY.md) · [Supplement](../../logs/pre_editor/stability/candidate.zip) · [Build](stability/build.py) · [Modified source](stability/source/)

The five recovery paths remain separate. Recovery keeps its 5,304 inherited inputs. Index, Local, Resident and Confirmed keep their original manifests, archives, source overlays, maps and launchers. The new supplement depends on the verified Confirmed chain. It includes the clean ordinary and observer executables, the four changed source files, the corrected map, scene bindings and comparison poses. The source changes are limited to the two GPU budget files, frame submission and the offline partitioner. All builds, profiles and outputs are private. No production merge, commit, tag, push or publication was performed.

Free space on C started at 87.93 GiB and measured 71.33 GiB at closeout. No recovery input or original evidence was removed. The original stale-link crash, bake interruption and restart, historical performance misses and exceptions remain recorded in the [prior review](SCALABLE_LIGHTING_ARCHITECTURE_OWNER_REVIEW.md). The failed Confirmed visit, simulated refusal, preliminary map trials and raw timing traces remain separate in [the evidence directory](../../logs/pre_editor/stability/).

Recovery’s historical results against Reflection (8/8), Published (2/8) and Stage 3A (4/8), Integrated and Stage 3E misses, 17 daylight misses, both GI-2 rejections and pilot exceptions retain their prior dispositions. This review does not qualify the four frozen 32-light workloads, six independent shadow owners, the 3.5 / 5.0 ms dirty-shadow limits, D0, PERF65-04, OD-11 or Milestone D exit. Phase 43 remains rejected and unpublished. Sun Temple, San Miguel, Hybrid-3 and production integration were not started.

**Stopped for Owner review.** The private candidate and Confirmed remain unaccepted.
