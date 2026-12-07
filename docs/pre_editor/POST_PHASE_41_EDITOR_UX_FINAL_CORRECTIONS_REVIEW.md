# Post-Phase-41 Editor UX final corrections

The ordinary Release x64 Editor is ready for renewed Owner inspection. Its SHA-256 is `3662029aac4820ccd6f8d661834acf0297747eedc217a4e3fe04c3ed41f83e66`. The published predecessor is `27b7895f7c4651851fa212c0be43d3766d51e84b`. The prior inspected Editor was `4b035ab462494f6d2a651093ee81ed5271f73a5edbe81c79f4a83b98c05d7ebb`. Owner acceptance is pending.

## Transport and thumbnails

The centered group has two direct mode segments. Edit shows the two segments by themselves. Simulation starts in Ready and reveals Start. Pause and Resume use the same transport position. Stop returns to Ready, Reset restores the working pose, and Edit returns to authoring with the working pose. A mode change refreshes every open viewport’s cached scene so inactive panes also update their editing guides. The ordinary Editor was exercised with one viewport and two narrow, side-by-side viewports. [Edit](post_phase_41_editor_ux/final_corrections/mode-edit.jpg) · [Simulation Ready](post_phase_41_editor_ux/final_corrections/mode-simulation.jpg) · [Running](post_phase_41_editor_ux/final_corrections/mode-running.jpg) · [Two viewports](post_phase_41_editor_ux/final_corrections/mode-two-views.jpg)

In RenderingShowcase, the prior Editor kept all four project environment cards on **Loading preview** for just over four minutes in Simulation Ready. Returning to Edit let them load. The scheduler applied the same simulation deferral to rendered thumbnails and to reading existing environment preview images. The picker also looked up resident cards without submitting visible misses. Visible environment cards now use the existing worker during Simulation and scene interaction. Actual environment preparation has priority. Night Bridge, Studio Small 03, Sunny Country Road and Venice Sunset published in **46, 96, 146 and 196 ms** from their first visible demand, all while Simulation remained Ready. [Before](post_phase_41_editor_ux/final_corrections/thumbnails-before.jpg) · [Corrected cards](post_phase_41_editor_ux/final_corrections/thumbnails-ready.jpg) · [Picker](post_phase_41_editor_ux/final_corrections/environment-picker.jpg)

A temporarily full queue retains the original decode task and its source data until admission. Cancellation retires obsolete work. A terminal error removes the Loading state and supplies a diagnostic. A short CPU check exercised the candidate admission method against the Release async queue with its only slot held, released and then closed. In the ordinary Editor a temporary read-only sharing lock made the published Night Bridge preview unreadable. The card gave the asset-specific reason, the other three completed, and one **Retry preview** restored Night Bridge after the lock was released. The file SHA-256 matched before and after. [Failure](post_phase_41_editor_ux/final_corrections/failure.jpg) · [Retry menu](post_phase_41_editor_ux/final_corrections/retry-menu.jpg) · [Recovered card](post_phase_41_editor_ux/final_corrections/retry.jpg)

## Environment selection to visible scene

The earlier resident switch performed zero environment jobs. The scene was submitted before the picker processed the release, and a stationary picker kept queuing old presentations. The corrected picker resolves the click and draws the selected label in the same frame. It authors the UI before that frame’s scene views, then submits ImGui to the existing display target. A clean Adaptive scene can reuse its image while the picker is open. Once the menu and background work are idle, the SDL event wait allows a new mouse event to wake the loop ahead of the next idle redraw. The two resident selections bound their complete resources **4.29 and 1.60 ms** after mouse release and finished the corresponding scheduler frame by **5.68 and 3.29 ms**. Each frame recorded one skybox pass and one resolve.

| RenderingShowcase transition | Inspected Release | Corrected Release |
| --- | ---: | ---: |
| Night Bridge, cold | 1142.31 ms | 1143.52 ms |
| Studio Small 03, cold | 1014.34 ms | 1016.71 ms |
| Night Bridge, persistent cache after restart | 819.39 ms¹ | 821.22 ms |
| Night Bridge, resident | 110.93 ms | 27.61 ms |
| Studio Small 03, resident | 90.67 ms | 23.22 ms |

Times run from native mouse release through the first sampled change in the composited scene, including presentation and observation time. Work Lamp, camera pose, client geometry, quality, MSAA, Bloom and the Owner’s presentation settings matched on the RTX 3070 Laptop GPU. Eight sampled scene pixels matched between builds both before the click and after the transition. Cold means an empty derived cache. OS file-cache temperature was uncontrolled. ¹ The persistent baseline comes from the preceding inspection of the same executable. Its earlier resident Night Bridge result was 114.17 ms. [Night Bridge](post_phase_41_editor_ux/final_corrections/environment-night.jpg) · [Studio Small 03](post_phase_41_editor_ux/final_corrections/environment-studio.jpg)

Cold Night Bridge spent about 118 ms preparing the source and published the complete generation at 1.09 s. The persistent path verified the existing source and derived product by 132 ms. Budgeted transfer and completion of the full-quality GPU resources accounted for most of the remaining time. Cold and persistent timings remain close to the baseline. On a separate cold Studio switch the first orbit gesture visibly moved the old scene by **90.2 ms**, while the replacement registered **840.6 ms** after the gesture. The first capture run included a full-window screenshot and a gap in pixel sampling. Both observations are retained. [Navigation during preparation](post_phase_41_editor_ux/final_corrections/environment-cold-navigation.jpg)

## Source ownership and scope

The continued checkpoint has 24 named production owners. This correction changed six existing Editor owners and added the two existing frame-scheduler paths for UI authoring order. The opt-in scheduler path keeps target storage valid from ImGui authoring through submission and balances a pending UI frame on failure. The 24 exact paths and SHA-256 values are in the evidence record.

| Responsibility | Changed paths |
| --- | --- |
| Global mode, overlay, picker presentation and responsive scene reuse | `GEngineEditor/src/ProjectEditorHost.cpp`, `GEngineEditor/src/ProjectEditorHost.h`, `GEngineEditor/src/SceneViewportWorkspace.inl` |
| Visible demand, preview diagnostics, retry and publication | `GEngineEditor/src/ProjectAssetBrowser.cpp`, `GEngineEditor/src/ThumbnailService.cpp`, `GEngineEditor/src/ThumbnailService.h` |
| Same-frame UI authoring before scene submission | `GEngine/include/GEngine/Renderer/FrameScheduler.h`, `GEngine/src/Renderer/FrameScheduler.cpp` |

The Release x64 target built with zero errors and zero warnings. All 29 inspected project inputs matched their original hashes after the native runs. Existing HDR, Bloom, cache and GPU admission policies retain their prior evidence. The earlier adverse cold-frame observations, performance exceptions and Phase 43 carry-forward remain recorded. [Design contract](EDITOR_UX_DESIGN_CONTRACT.md) · [Measurements, captures and source identities](post_phase_41_editor_ux/final_corrections/evidence.json) · [Previous inspection](POST_PHASE_41_EDITOR_UX_OWNER_FOLLOWUP_REVIEW.md)

## Owner inspection

1. Open RenderingShowcase with the reviewed Release Editor. Click **Simulation** and leave it in Ready. Visit **Project Assets → Environments** and check the four preview images.
2. Start, Pause, Resume, Stop and Reset. Click **Edit** once and check that only the two mode segments remain. A second viewport should reflect the same state.
3. In Work Lamp temporarily choose **Skybox**, enable IBL and alternate **Night Bridge** and **Studio Small 03** in World Settings. Orbit immediately after selecting. Revisit either asset, then close and discard the temporary scene edits.
