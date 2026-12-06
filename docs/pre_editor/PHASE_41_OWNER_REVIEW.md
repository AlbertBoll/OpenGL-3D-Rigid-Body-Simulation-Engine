# Phase 41 Bloom inspection

Open the [ordinary Release x64 Editor](../../bin/Release/GEngineEditor/GEngineEditor.exe) with the [Bloom References project](<../../logs/pre_editor/phase-41/owner-inspection/Bloom References/Bloom References.geproject>). Its four emissive references have linear intensities of 0.18, 1, 4 and 16. The project opens with Bloom enabled at strength 0.04 and radius 1. Existing projects retain their saved settings and start with Bloom off when the field is absent.

From the repository root, open the reference directly with this PowerShell command.

```powershell
& .\bin\Release\GEngineEditor\GEngineEditor.exe --project ".\logs\pre_editor\phase-41\owner-inspection\Bloom References\Bloom References.geproject"
```

1. In **World Settings → Rendering**, leave **Dynamic Range** at **HDR** and **Preview Brightness** at **100%**. In **Post Processing**, toggle **Bloom** while keeping the camera still. Inspect the light around the two brightest spheres. The dim sphere should retain its contrast. [Complete Rendering panel in the delivered Editor](../../logs/pre_editor/phase-41/candidate-03/references/world-settings.png)
2. Drag **Bloom Strength** to vary the fraction of scene light that scatters. Try 0.12 to inspect the spread, then right-click the field and choose **Reset to default** for 0.04. **Bloom Radius** adjusts the filter footprint from 0.5 to 1.5 texels per level. Ctrl-click or double-click either field for precise entry. Escape cancels entry. [Stronger example](../../logs/pre_editor/phase-41/candidate-03/references/artistic-strength.png)
3. Open a second viewport and choose it in **Target Viewport**. Each viewport slot stores its own Bloom settings with the scene. Undo and redo apply to the authored changes. **Preview Brightness** remains a viewport preview adjustment. [Two viewports](../../logs/pre_editor/phase-41/candidate-03/references/second-configured.png)
4. In **Diagnostics → Viewport rendering**, use **Probe viewport center** for the resolved linear RGB before Bloom. The panel also reports the actual level count, format, memory and available timing groups. **SDR (Simulated)** clips the composed scene before preview brightness and the shared sRGB transfer. The compatibility display saturates bright cores at normal brightness. Reduced preview brightness exposes the retained differences. [Diagnostics and probe](../../logs/pre_editor/phase-41/candidate-03/reopened/pre-bloom-probe.png)

## Matched Editor screenshots

Each pair uses the same saved camera, authored lighting, HDR mode and preview brightness. The enabled image uses strength 0.04 and radius 1. The gallery was captured on the Phase 41 measurement build. The final build corrects the detailed profiler's memory readout. In the ordinary Editor, orbit slowly across bright edges and look for shimmer, changes in highlight color or haze in dark regions. The final production exposure and display operator belong to Phase 42.

| Saved view | Inspect | Bloom off | Bloom on |
| --- | --- | --- | --- |
| HDR References | Glow outside the 4 and 16 reference spheres | [Off](../../logs/pre_editor/phase-41/candidate-01/references/bloom-off.png) | [On](../../logs/pre_editor/phase-41/candidate-01/references/bloom-on.png) |
| Work Lamp | Lens lattice, orange housing and workbench shadows | [Off](../../logs/pre_editor/phase-41/candidate-01/gallery/lamp-off.png) | [On](../../logs/pre_editor/phase-41/candidate-01/gallery/lamp-on.png) |
| Environment Showcase | Chrome and gold reflections, including broad and narrow highlights | [Off](../../logs/pre_editor/phase-41/candidate-01/gallery/environment-off.png) | [On](../../logs/pre_editor/phase-41/candidate-01/gallery/environment-on.png) |
| Sponza Day IBL Showcase | Stone arches, skylight and shaded recesses | [Off](../../logs/pre_editor/phase-41/candidate-01/gallery/day-off.png) | [On](../../logs/pre_editor/phase-41/candidate-01/gallery/day-on.png) |
| Sponza Night IBL Showcase | Local light on the arches and the transition to shadow | [Off](../../logs/pre_editor/phase-41/candidate-01/gallery/night-off.png) | [On](../../logs/pre_editor/phase-41/candidate-01/gallery/night-on.png) |
| Bistro Interior IBL Showcase | Reflections, windows, furniture silhouettes and interior contrast | [Off](../../logs/pre_editor/phase-41/candidate-01/gallery/interior-off.png) | [On](../../logs/pre_editor/phase-41/candidate-01/gallery/interior-on.png) |
| Bistro Exterior IBL Showcase | Sunlit facades, shaded storefronts and fine exterior details | [Off](../../logs/pre_editor/phase-41/candidate-01/gallery/exterior-off.png) | [On](../../logs/pre_editor/phase-41/candidate-01/gallery/exterior-on.png) |

The delivered standalone Editor SHA-256 is `5b698d4300d41df76d15279b49523909cebc01c8b576d10903319e50f825000f`. The performance-measured Phase 41 Editor SHA-256 is `d162b6525b3000d9018c708cde8c1cbb0aa09af5ccda40e82468272156520b0f`. The technical review records engineering measurements and unresolved gates. The Owner passed final manual visual and functional inspection and approved this checkpoint with the documented performance exceptions. The final Bistro Interior crossover used the reviewed executable. [Phase 41 technical review](PHASE_41_REVIEW.md)
