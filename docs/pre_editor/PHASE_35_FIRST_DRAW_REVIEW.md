# Phase 35 first-draw review

**READY_FOR_OWNER_PHASE_35_REVIEW.** The ordinary Editor’s first opaque submission on equal-work Industrial Warehouse fell from **980.759 ms to a median 431.162 ms**, a 56.0% reduction. Across three fresh paired launches the median difference from published Phase 34 was **+1.212 ms**. The first Contact hardening edit reached the end of scene rendering in **3.16 ms** with two Directional and two Point owners. Owner visual acceptance is pending. [Measured results](evidence/phase-35-first-draw.json)

| Ordinary Release x64 delivery | SHA-256 |
| --- | --- |
| `C:/dev/GEngine-pre-editor/bin/Release/GEngineEditor/GEngineEditor.exe` | `c5f9f9b51730beeb05618ce98eb807923ba9291127833bd866607140509235eb` |
| `C:/dev/GEngine-pre-editor/bin/Release/assets/Shaders/pbr_cascade_shadow.frag` | `1c6b1c96a8b696b2756e5a916c7c32fa69a5a41b99b7771065fb1b096e4ec9b7` |

### Owner inspection

1. In **GEngineEditor**, open `C:/dev/GEngine-LocalProjects/RenderingShowcase/RenderingShowcase.geproject`. Open **Scenes → Industrial Warehouse**. Observe first appearance, then rotate with the existing High shadows, 16× MSAA and 16× anisotropy.
2. Open **Shadow Contact**. Select **Sun - key → Properties → Shadow Filter → Contact hardening**. Increase **Source Angle** to **4°**. The raised block should have a wider penumbra than the touching block. Undo and redo the filter change. [Inherited image](../../logs/pre_editor/phase-35/first-draw-01/shipped-contact/reference.png) · [4° contact image](../../logs/pre_editor/phase-35/first-draw-01/shipped-soft/reference.png)
3. Toggle **Point - warm → Cast Shadow** and undo. **World Settings → Rendering → Runtime information** should show two Directionals throughout, with the Point count changing from two to one and back to two. Open **Medieval Village**, then return to Warehouse to inspect scene replacement and navigation.

### First submission and startup

The preserved pre-remediation Editor reproduced the 980.759 ms stall at **980.122 ms**. Initially the published Phase 34 executable measured **416.684 ms**. Its receiver installed in the old Phase 35 executable measured **405.322 ms**. These three original results remain in their original evidence. The paired runs below used seventy opaque draws from the 274-entity, 15-light Warehouse. The two later Directional and Point shadow intents were disabled on the equal-work copy to reproduce Phase 34’s effective Spot-only work. The authored Warehouse was measured separately. [Original review](PHASE_35_REVIEW.md) · [Original first-use evidence](../../logs/pre_editor/phase-35/shadows-01/cold-first-use-result.json)

| Pair | Published 34 first opaque CPU, ms | Delivered 35 first opaque CPU, ms | Difference, ms | Published first scene, s | Delivered first scene, s |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 | 413.629 | 421.700 | 8.071 | 3.256 | 3.166 |
| 2 | 439.545 | 431.162 | -8.384 | 3.337 | 3.174 |
| 3 | 448.410 | 449.622 | 1.212 | 3.536 | 3.368 |

The no-project Editor browser showed its window in 393 ms before and 302 ms after. Its first pass export arrived at 753 and 665 ms respectively, with an 8 ms polling interval. Only Editor UI and Present executed. Project first-scene times measure process start to the observed frame containing the first opaque submission. Desktop scanout and absolute machine-cold disk or driver-cache latency were outside this test. [Browser before](../../logs/pre_editor/phase-35/first-draw-01/browser-before/browser.json) · [Browser after](../../logs/pre_editor/phase-35/first-draw-01/browser-after/browser.json)

| Fresh process, authored workload | First opaque CPU before → after, ms | First scene before → after, s | First opaque draws |
| --- | ---: | ---: | ---: |
| Warehouse, authored shadows | 1029.2 → 461.0 | 5.59 → 3.52 | 70 |
| Shadow Contact, inherited | 1305.2 → 456.0 | 7.91 → 3.47 | 19 |
| Shadow Contact, 4° PCSS | 1698.3 → 470.0 | 8.05 → 3.53 | 19 |
| Medieval Village | 1139.4 → 463.5 | 8.77 → 5.20 | 49 |

### Why the receiver changed

The material provider linked compatible built-in programs separately for each scene. Within each program, repeated copies of the receiver and punctual lighting paths increased first-use work on the tested driver. The isolated receiver swap, existing pair of material schemas and measured draw-call intervals support that attribution. The exact driver backend, queue wait and compiler shares of a draw call remain unresolved.

The receiver resolves primary shadow visibility once per fragment. Independent Directionals retain their own matrices and pages. Each Point owner selects its corresponding cube-array page through a uniformly indexed two-slot loop. Adjacent cascade filtering shares one call site and keeps the original blend. Sparse and tiled locals use one traversal in their original accumulation order. The uniform fallback sends Point then Spot through the same punctual BRDF call site. Eight original function bodies match the prior delivery, including the shared GGX lighting, finite-range and cone functions, primary shadow comparisons and normal mapping. Independent filters retain the accepted directional bias and tap locations. Opaque Early-Z and masked/transparent coverage keep their existing entry points. [Shader and owner lookup](../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag#L439) · [Equation identities](../../logs/pre_editor/phase-35/first-draw-01/receiver-invariants.json)

The context’s ShaderManager retains up to four exact linked surface programs, covering basic and extended material schemas with opaque or alpha coverage. The key compares the canonical packed stage identities. Scene resources still publish their own handles and generations. Source changes produce a new physical program after successful validation. Retained generations keep their old program alive through last-owner retirement. Custom shader reload uses the established per-scene path. All GL linking, use and final release stay on the graphics owner. [Material provider](../../GEngine/src/Renderer/SceneRenderResources.cpp#L1519) · [Provider signatures](../../GEngine/include/GEngine/Renderer/SceneRenderResources.h#L337) · [Context cache](../../GEngine/include/GEngine/Managers/ShaderManager.h#L94) · [Move-only shader](../../GEngine/include/GEngine/Assets/Shaders/Shader.h#L157) · [Backend ownership](../../GEngine/src/Assets/ShaderBackend.h#L34) · [Storage construction](../../GEngine/src/Assets/ShaderCompilation.cpp#L127) · [Owner scope amendment](active/PHASE_35_FIRST_DRAW_SCOPE_01.md)

An isolated build selected a separately linked soft receiver through the existing material provider on the first actual filter edit. That edit cost **1571.8 ms**. Three new programs accounted for **921.7 ms** and first rendering took **649.5 ms**. The delivered receiver keeps the bounded 8+12 Directional contact kernel behind the per-light filter choice. The four apply/undo/apply/undo operations took **3.16 / 4.36 / 2.87 / 2.45 ms**, with zero dirty shadow projections. [Separate program trace](../../logs/pre_editor/phase-35/first-draw-01/split-switch/first-use.csv) · [Delivered source trace](../../logs/pre_editor/phase-35/first-draw-01/shipped-switch/first-use.csv)

### Scene replacement and driver attribution

| Ordered first view | Request to first render return, ms | First scheduler render, ms | CPU in opaque draw calls, ms | Independent Directionals / Points | Dirty projections |
| --- | ---: | ---: | ---: | ---: | ---: |
| Industrial Warehouse / equal | 3908 | 798.0 | 730.111 | 0 / 0 | 0 |
| Shadow Contact | 1247 | 613.1 | 0.102 | 2 / 2 | 22 |
| Medieval Village | 2699 | 130.7 | 0.100 | 1 / 0 | 5 |
| Industrial Warehouse / equal | 1098 | 120.5 | 0.126 | 0 / 0 | 0 |

The first Warehouse row starts at process launch. The subsequent rows start at the Editor’s scene-switch request. The first Warehouse created basic and extended opaque programs. Shadow Contact reused both and added the previously unused coverage program. Village and the returning Warehouse reused the resident programs. The first four-owner view still incurred depth allocation, 22 map updates and the first coverage realization. The observer records calls in a private instrumented build. Its 730.1 ms first Warehouse draw sum and 382.7 ms largest draw are reported separately from the ordinary release timings.

On the first two opaque programs, packed stage description took 15.85 / 16.59 ms. Vertex compilation plus its status read took 1.60 / 1.19 ms, fragment compilation plus status 7.68 / 7.20 ms and linking plus status 317.70 / 300.45 ms. These operations precede the first opaque pass. The three ordinary first-pass GPU timeline intervals were 3.11 / 3.13 / 441.49 ms. A delayed timestamp pair can include a starved command queue. The collection added no synchronous GPU completion barrier.

### Cached rendering and visual preservation

| Scene | Stationary / moving FPS | Opaque GPU P95, ms | Frame interval P95, ms | Frame interval P99, ms |
| --- | ---: | ---: | ---: | ---: |
| Warehouse, equal work | 149.9 / 149.7 | 3.501 / 3.509 | 10.22 / 11.74 | 12.05 / 12.06 |
| Warehouse, authored | 132.7 / 124.2 | 4.600 / 4.965 | 12.21 / 14.01 | 14.03 / 14.37 |
| Shadow Contact, inherited | 239.8 / 239.6 | 1.387 / 1.533 | 8.03 / 8.01 | 8.08 / 8.08 |
| Shadow Contact, optimized PCF | 241.7 / 237.9 | 1.454 / 1.632 | 8.01 / 8.01 | 8.07 / 8.09 |
| Shadow Contact, 4° PCSS | 239.8 / 232.9 | 1.440 / 1.678 | 8.04 / 8.04 | 8.13 / 8.13 |
| Medieval Village | 241.4 / 230.8 | 0.779 / 1.220 | 8.01 / 8.02 | 8.08 / 8.09 |

The equal-work row is the middle launch in execution order. Across all three pairs, median opaque GPU P95 differences were **+0.0902 ms** stationary and **+0.0778 ms** moving. The first six-second stationary comparison put P99 at **+0.1761 ms**, 0.0023 ms over the reference band while the laptop warmed. A single predeclared follow-up used 10 seconds to settle and an 18-second stationary window per launch. Its three paired P99 differences were **0.0440 / 0.2929 / -0.0153 ms**, median **+0.0440 ms**, band **0.1806 ms**. The longer stationary sample brought the paired P99 inside the reference band. Both builds exceeded the run-to-run spread limit. Published P99 ranged from 3.5103 to 4.0335 ms and delivered P99 from 3.5543 to 4.0182 ms. Median process graphics clocks ranged from 1,380 to 1,620 MHz and the board reached 87 °C. Warm-tail attribution for that dataset is **INCONCLUSIVE**. P35-01 is addressed. That comparison alone could not establish cached-tail non-regression. [Follow-up plan](../../logs/pre_editor/phase-35/first-draw-01/steady-followup-plan.json) · [All paired tails](../../logs/pre_editor/phase-35/first-draw-01/settled-tails.json)

### Temperature-controlled Warehouse comparison

The earlier long windows showed graphics clocks falling as the board approached 87 °C. A separate controlled comparison used natural cooling and measured the board before admitting each launch. Each process ran the same workload, settled for 10 seconds and then contributed its complete 18-second stationary window. Driver settings were unchanged.

| Pair | Launch GPU temperature, 34 / 35 | Stationary GPU clock, 34 / 35 | Stationary temperature, 34 / 35 | Opaque GPU P99, 34 / 35 |
| --- | ---: | ---: | ---: | ---: |
| A | 54 / 53 °C | 1635 / 1642 MHz | 72 / 70 °C | 3.4335 / 3.4857 ms |
| B | 54 / 54 °C | 1635 / 1650 MHz | 72 / 72 °C | 3.4468 / 3.4621 ms |
| C | 54 / 54 °C | 1612 / 1650 MHz | 72 / 72 °C | 3.3935 / 3.5123 ms |

The median paired differences for P50, P95 and P99 were +0.0850 ms, +0.0768 ms, +0.0522 ms. The corresponding limits were 0.0940 ms, 0.1005 ms, 0.1717 ms. All three pairs met hardware admission and both sides met the spread limits. This resolves the bounded Warehouse check. The earlier drifting samples retain their inconclusive disposition. [Admission and limits](../../logs/pre_editor/phase-35/first-draw-01/thermal-control-plan.json) · [Recorded results](../../logs/pre_editor/phase-35/first-draw-01/thermal-control.json)

The RTX 3070 Laptop ran uncapped with VSync off. The saved client was 2560 × 1360 and the physical scene viewport was 1451 × 674. Both connected displays reported 60 Hz. The middle delivered launch reported median 1590 MHz, 84.7 W and 79 °C. Each raw run includes board clocks, utilization, power and temperature. Stable 165 FPS remains unestablished. OD-11 remains **INCONCLUSIVE** and formal performance qualification remains **suspended**.

For each saved view, 865,480 viewport pixels were compared with the preserved Phase 35 result. Shadow Contact with inherited PCF, optimized PCF and 4° contact hardening, Medieval Village, and the masked/transparent coverage check matched exactly. The coverage scene submitted 21 opaque, one masked and one transparent draw. In Warehouse, 19 equal-work pixels exceeded two 8-bit channel codes, with a maximum difference of six. With authored shadows, 17 exceeded two codes, with a maximum difference of four. These fixed-camera checks supplement the prior cascade-motion and cubemap evidence. The current Owner inspection remains the visual acceptance gate. [Viewport comparisons and raw capture identities](../../logs/pre_editor/phase-35/first-draw-01/measurements.json)

The ordinary root solution built **GEngineEditor** and **RigidBodySimulation** in Debug and Release x64. The affected targets had **zero errors and zero actionable first-party warnings**. The Debug provider build emitted 986 external C4996/STL4043 warnings from bundled spdlog/fmt instantiating deprecated MSVC iterators. Final Debug and Release asset staging both emitted zero warnings. The Release RBS reached Jolt loading complete and exited cleanly. Previous high-poly, edge-sampling and four-owner first-allocation limitations remain documented in the original review. [Debug compilation](../../logs/pre_editor/phase-35/first-draw-01/debug-delivery.log) · [Final Release build](../../logs/pre_editor/phase-35/first-draw-01/release-compact.log) · [Final Debug build](../../logs/pre_editor/phase-35/first-draw-01/debug-compact.log) · [Jolt smoke](../../logs/pre_editor/phase-35/first-draw-01/rbs/smoke.json)
