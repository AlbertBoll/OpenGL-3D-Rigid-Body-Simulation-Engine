# Stage 4B · Bistro box-projected local reflection probe

**Ready for Owner inspection in ordinary Release x64.** The Owner approved the Stage 4A audit findings on December 9, 2026 and authorized this increment. The branch head, tree and annotated Stage 3E tag match predecessor `096c09ab26885f885942c7b91050c91109ae8c64`. The saved Bistro camera shows a smaller floor error with local specular alone. The bowl on the bar still needs light from outside this probe’s coverage. [Accepted audit](PHASE_42_STAGE_4A_OWNER_REVIEW.md) · [Stage 3E checkpoint](../../pre-editor-checkpoints/phase-42-remediation-stage-3e.json) · [Identity checks](../../logs/pre_editor/phase-42/stage-4b/integrity.json)

## Owner inspection

Open **Inspect Bistro.cmd** to launch the inspection Editor and the independent, writable **Bistro Stage 4B** project. The startup scene uses the authored camera, 0 EV, High shadows, 4× MSAA and the original 16× anisotropy request. The project also contains the original global-only Bistro IBL scene. [Launch Bistro](<../../bin/Release/Stage4B-Inspect/Inspect Bistro.cmd>) · [Ordinary Editor](../../bin/Release/Stage4B-Inspect/GEngineEditor/GEngineEditor.exe) · [Editable project](<../../runtime/Stage4B-Bistro/Bistro Stage 4B.geproject>)

In **World Settings → Environment → Local Lighting Probe**, **Local specular reflections** and **Box-projected reflections** start enabled. **Local diffuse irradiance** starts off. Toggle **Local specular reflections** and press **Apply probe** to compare the floor in front of the bar and the bowl above it. Move sideways through the dining area to inspect sharp reflections. **Ctrl+Z** undoes a completed Apply. **Ctrl+S** saves the scene. Capture, gain, origin, box corners and edge blend are editable in the same panel. [World Settings controls](../../logs/pre_editor/phase-42/stage-4b/ordinary/lobe-controls.png)

## What the probe samples

The capture origin is **(0.0522, 1.4443, −1.4298) m**. The world-aligned box extends **3.0, 1.44 and 3.0 m** on either side of that point. Inside the box, the receiver intersects the reflected ray with the box and samples the room cubemap in the direction from the capture origin to that intersection. Material roughness selects among eight GGX-prefiltered mips, from 128 to 1 texel per face. A smooth 0.50 m band blends each enabled lobe back into the global environment. Each disabled lobe continues to use its global input. [Forward receiver](../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag) · [Scene resource binding](../../GEngine/src/Project/SceneDocumentResources.cpp)

The archived 512 × 256 Y-up HDR panorama stores linear room radiance divided by **0.16**. This project multiplies decoded local radiance by **Capture gain 0.16** exactly once. Global IBL intensity and sky rotation control global sampling independently. New probes default to gain **1.0** for scene-linear captures. This is a static capture. After changing the room, baked lighting or capture position, recapture or reimport the panorama, select its new revision, and Apply. An unavailable capture or a mismatched revision falls back to global lighting. [Showcase recipe](stage_4b/prepare_showcase.py) · [Archived radiance recipe](../../logs/pre_editor/phase-43/remediation-01/make_showcase.py)

## Specular-only results

Mean absolute error against the retained six-bounce Cycles reference uses the Stage 4A 0–255 display RGB scale, fixed camera and measurement rectangles. [Matched close-ups](stage_4b/bistro-specular-comparison.png) · [Region measurements](../../logs/pre_editor/phase-42/stage-4b/views-result.json)

| Region | Stage 3E global | Local specular, box projected |
| --- | ---: | ---: |
| Full 668 × 380 comparison crop | 21.72 | 20.98 |
| Near floor | 47.96 | 37.15 |
| Far left floor | 46.15 | 45.63 |
| Bar bowl | 50.08 | 50.08 |
| Ice bucket | 35.81 | 35.81 |

The near-floor improvement covers all 4,182 pixels of that region. Every measured bowl and bucket pixel kept its original value. The unprojected local control scored **36.86** at the near floor. At this camera, the room capture accounts for the improvement and the box correction slightly increases still-image error. The archived **9.54** floor result used local diffuse as well. [Current comparisons](../../logs/pre_editor/phase-42/stage-4b/views-result.json) · [Archived comparison](stage_4a/measurements.json)

| Bounded check | Observed result |
| --- | --- |
| Master switch, both lobes off, missing asset and stale revision | Each reproduced all **253,840** global comparison pixels. |
| Ordinary authoring and history | Apply and Save persisted the specular switch. Undo restored the specular image exactly. A separately saved projection edit survived process exit and reopen, including its viewport pixels. Reapplying box projection restored the initial image. |
| Camera motion | A private observer replayed the archived 32-position move with local diffuse off. All 16 paired 384 × 224 readbacks showed a specular difference, ranging from 741 to 22,546 changed pixels. Physical motion quality remains for Owner inspection. |
| Probe boundary | At a fixed floor patch, every one of 28,160 pixels matched global lighting on the lower plane and 2 cm outside. The mean absolute change grew to **6.40** display codes at 0.25 m inside and **11.77** at 0.50 m. |
| Capture and filtering | All 131,072 calibrated panorama texels agreed with the archived room integration within one RGBE quantization step. Thirty sky samples across the six GPU faces had maximum linear radiance error **0.00031**. The sharp mip matched the sky filter and measured contrast fell through all eight roughness mips. |

The ordinary Editor visits and the separate motion observer exited cleanly. An early private diagnostic link used old library paths and produced no executable. Relinking the same observer object against the current Release libraries completed the replay. One UI capture caught an unapplied master-switch draft. The focused repeat verified the saved switch, restored pixels and Undo. [Saved controls after reopen](../../logs/pre_editor/phase-42/stage-4b/reopened/saved-controls.png) · [Motion and boundary measurements](../../logs/pre_editor/phase-42/stage-4b/visits-result.json) · [Moving comparison](../../logs/pre_editor/phase-42/stage-4b/motion/moving-comparison.png) · [Capture measurements](../../logs/pre_editor/phase-42/stage-4b/capture-result.json)

## Cost and remaining gates

Four 32-frame motion blocks produced scene GPU medians of **11.61 / 11.25 / 11.14 / 11.25 ms** in global / local / local / global order. The engine charge at first presentation was **4.66 MiB** above the Stage 4A Bistro capture. A stale revision used global pixels and retained the prepared capture charge. The missing asset used global pixels and the original charge. These are short scene timings and engine-owned bytes. Whole-frame tails and peak board residency remain under the existing qualification protocol. [Visit records](../../logs/pre_editor/phase-42/stage-4b/visits-result.json)

The frozen Ryzen 9 5900HX / RTX 3070 Laptop 8 GiB workloads retain physical 1920 × 1080, 4× MSAA, 16× AF, High shadows, 32 contributing lights and six shadow owners. Targets remain **≥60 FPS average, P95 ≤16.67 ms and P99 ≤20 ms**. Against both the immediate predecessor and fixed Stage 3A `40176143796adb397fdebb3308021df5e7f004cd`, the limits remain 5% average FPS decline, P95 increase of max(5%, 0.2 ms) and P99 increase of max(5%, 0.5 ms). [Controlling roadmap](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md) · [Stage 3E disposition](PHASE_42_STAGE_3E_OWNER_INSPECTION.md)

Stage 3E closed with **10/11 relative and 8/11 absolute states passing**. Parked Bistro Interior and its earlier Stage 3D cumulative P99 exception remain inconclusive. Sponza Day group selection and simulation-motion, Bistro Exterior simulation-motion, extended-dwell tails, recovered switch refusal, warm revisit cost, cold/first-use tails, the 3.5/5.0 ms dirty-shadow targets, physical scanout, D0, PERF65-04, OD-11 and Milestone D exit retain their recorded dispositions. The Stage 4B inspection build succeeded with **zero warnings and errors**. Its SHA-256 is `b83956daf71fb733d9a229dcb2f2931fffe014df2847306befd00e20b383f646`. All 12 DLLs and the other 38 shaders match Stage 3E. [Release build](../../logs/pre_editor/phase-42/stage-4b/release.log) · [Package identities](../../logs/pre_editor/phase-42/stage-4b/package.json) · [Performance residuals](PERFORMANCE_RESIDUALS.md)

**Owner acceptance of Stage 4B is pending.** Work stops here, before Stage 4C. Animation System + Animation Editor remains the next major campaign after the necessary visual improvements and Phase 43 requalification.
