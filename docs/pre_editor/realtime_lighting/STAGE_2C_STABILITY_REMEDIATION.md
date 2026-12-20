# Bistro Night · Stage 2C stability remediation

**Local Release for Owner inspection · 19 December 2026.** Visual acceptance remains open. [Open unified Showcase](../../../Open-GEngine-Showcase.cmd) · [Full Editor video](../../../ShowcaseVideos/Final%2060%20Hz/Bistro_Night_Stage_2C_Stability.mp4) · [Before and after](../../../logs/pre_editor/realtime-lighting/rcStableFinalTour/lamp.png) (left and right, four ascending camera positions).

## Why the reflection vanished

Three café window planes competed for two projected views. Small changes in screen coverage drove the left window from full planar reflection to a much dimmer probe. A missing projected hit could also supply black at full confidence. The [original session](../../../logs/pre_editor/realtime-lighting/rcStabilityEntry/GEngine.log) kept the hybrid path active until shutdown.

I measured the following contributions separately on the left glazing during an off-route diagonal climb. Values are mean scene-linear luminance × 10⁶ before exposure, at poses 7 and 12.

| Contribution | Original | Corrected |
| --- | ---: | ---: |
| Direct diffuse | 201.0 → 201.3 | 201.0 → 201.3 |
| Indirect lighting | 7.1 → 7.1 | 7.1 → 7.1 |
| Direct specular | ≈0 → ≈0 | ≈0 → ≈0 |
| Reflected radiance | **7.15 → 388.28** | **399.51 → 388.28** |

The reflected lamp exceeded 0.001 in **21 of 21** opening poses, up from 13. The largest planar confidence step in the 61-position café pan fell from 0.235 to zero. A simulated 10% retention bonus selected different planes at 23 positions when traversed in reverse. I chose deterministic current-frame selection. A small departing pane still had a 0.372 weight step during the climb, with no bright reflected samples at that transition. [Measurements](../../../logs/pre_editor/realtime-lighting/rcStableFinalTour/stability.json)

## Focused changes

- Up to four views share one visibility target and draw. Confidence fades against the first excluded plane and surface fit. Missing hits use local probes. Extra allocation was 365,304 bytes.
- Continuous normalized probe weights replace abrupt swaps. Unsigned visibility depth, bounded sky distances and a parallax volume containing the receiver reduce false occlusion.
- Cached and precise finite lighting blend across emitter and material thresholds. Equivalent opaque samples share work. Single-site evaluations skip empty taps. Unplaced cache requests fell from 48 to zero.

The six-pass field, 32 probes, native 1920 × 1080, 4× MSAA, 16× AF, Full textures, High shadows and High Fidelity Filmic +8 EV remain. No temporal reuse, added blur or rebake.

## Release checks

Three matched tours and four continuous out-and-back moves covered the café, climb, glazing and chrome. All four camera returns matched byte for byte in HDR and display output. Separate diagnostic readbacks supplied only lighting data. One diagnostic timestamp missed alignment. The timed runs passed clock checks.

| Mean Editor FPS | [Original](../../../logs/pre_editor/realtime-lighting/rcOriginalTour/timings.json) | [Corrected](../../../logs/pre_editor/realtime-lighting/rcStableFinalTour/timings.json) |
| --- | ---: | ---: |
| Stationary | 34.90 | 37.19 |
| Moving | 34.37 | 36.93 |
| 464 additional intervals | 32.51 | 36.13 |
| Café pan and return | 28.02 | 30.01 |
| Chrome and return | 22.09 | 31.83 |

**30 FPS remains marginal at the café.** All driven segments averaged at least 30. Across the additional moves, 73 intervals exceeded 33.33 ms, down from 241. A separate [recorded pan](../../../logs/pre_editor/unified-showcase/stabilityMovie2/result.json) averaged 29.21 FPS. The [delivered recording](../../../logs/pre_editor/unified-showcase/stabilityWalk1/result.json) includes the 24.80 s load and 5.001 s of live navigation at 42.49 FPS. The 60 Hz video decoded all 1,987 frames with 34 capture repeats and zero drops.

Minimum free GPU memory was 1,204 MiB on the corrected tour, 1,126 during diagnostics and 1,259 during recording. The 1,024 MiB reserve held. No fallback or allocation refusals occurred. [Release manifest](../../../runtime/UnifiedShowcase/Stability/build.json) · [Startup](../../../logs/pre_editor/unified-showcase/open-20261219-143201/confirmed.json) · [Owner view](../../../logs/pre_editor/unified-showcase/open-20261219-143201/owner.png)

The unified project and normal startup remain intact. Testing focused on Night. [Authorized cleanup](../../../POST_INTEGRATION_DISK_CLEANUP_REPORT.md) had already recovered 42.43 GiB. No further deletion, publication, Stage 3 work or Phase 43 approval occurred.
