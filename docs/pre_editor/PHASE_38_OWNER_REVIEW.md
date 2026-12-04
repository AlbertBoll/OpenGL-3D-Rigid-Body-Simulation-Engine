# Phase 38 · Environment review

Open RenderingShowcase in the ordinary Release Editor. In Content Browser, open **Scenes → Environment Showcase**. The saved camera looks past the chrome and gold spheres toward a 3 × 4 metallic/roughness grid and a wooden bench. The first open in a fresh Editor profile may spend several seconds preparing the assigned sky. [GEngineEditor](../../bin/Release/GEngineEditor/GEngineEditor.exe) · [RenderingShowcase project](C:/dev/GEngine-LocalProjects/RenderingShowcase/RenderingShowcase.geproject) · [Saved-camera screenshot](../../logs/pre_editor/phase-38/ui-03/showcase-reopened.png)

| Where | Try | Expected result |
|---|---|---|
| World Settings → Environment | Turn **Skybox visibility** off and on. Set **Environment rotation** to 90°, then Undo. | The outdoor background disappears and returns. The horizon rotates around world Y and Undo restores it. |
| World Settings → Environment | Change **IBL intensity** and **Enable IBL**. | The controls retain their scene values. Phase 39 will connect these values to indirect material shading. Direct lights still illuminate the spheres. |
| Content Browser → Environments | Double-click **Studio Small 03**, **Sunny Country Road**, **Venice Sunset** or **Night Bridge**. | The embedded Environment Editor opens with the source name, 4096 × 2048 dimensions and Radiance RGBE encoding. Each browser card has its own cached panorama. |
| Environment Editor | Switch between Panorama, Cubemap, Diffuse Irradiance, GGX Prefiltered and BRDF LUT. Increase the GGX mip and change preview exposure. | The cube shows the signed axes, irradiance is diffuse, and reflections broaden across the GGX mip chain. Exposure changes the inspector image. The LUT is shared across environments. |
| Environment Editor | Click **Bake** on a ready asset, then **Cancel** while the progress bar is visible. | The previous complete preview stays usable. Changing the saved source or product sizes requires a new bake. |
| Scene Editor → World Settings | Select a second environment, then return to the first. | The scene switches to the published generation. The old sky remains visible while the replacement prepares. Undo restores the previous assignment. |
| Diagnostics → GPU memory | Inspect a large Lighting Stress scene and compare it with the showcase. | The panel reports engine-owned allocation bytes. Board-wide NVIDIA telemetry also includes the desktop, driver and other processes. |

The four existing Lighting Stress scenes and **Mixed Independent Shadows** remain in the same Scenes folder. GPU-compressed material textures are a separate visual experiment. The project uses its original lossless material path. [Native UI screenshots and timing dispositions](PHASE_38_REVIEW.md) · [Compression comparisons](PHASE_38_TEXTURE_COMPRESSION.md)
