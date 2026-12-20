# Stage 2C verification guide

For the [stability candidate](../STAGE_2C_STABILITY_REMEDIATION.md), use the [unified launcher](../../../../Open-GEngine-Showcase.cmd). It verifies the [local Release package](../../../../runtime/UnifiedShowcase/Stability/build.json) before opening Night. The correction uses four planar masks, up to four block lists and a 16-slot collision search. The original two-view measurements, layout and pinned checker below describe the archived build. Its source hashes differ from the corrected renderer.

To recheck the matched lighting samples, pose order, return images and timing tables from the worktree root, use the retained [stability observations](stability.py) with the following command.

```powershell
& C:/Python/venv/Scripts/python.exe -B -E -s docs/pre_editor/realtime_lighting/stage2c/stability_metrics.py
```

## Original Stage 2C study

[Stage report](../STAGE_2C_REPORT.md) · [Native viewer](../STAGE_2C_COMPARE.html) · [Local evidence](../../../../logs/pre_editor/realtime-lighting/) · [Stage 2B controls](../stage2b/README.md)

## Using the development path

Use a development Release build with the updated [runtime package](../../../../tools/runtime_assets.json). The installed Editor and the accepted reference installation were deliberately left intact. For a process launched from PowerShell, set the following before launch.

```powershell
$env:GENGINE_COMPACT_VISIBILITY = '1'
$env:GENGINE_COMPACT_LIGHTING = '1'
$env:GENGINE_COMPACT_REFLECTIONS = '1'
```

Leave the third switch unset or set it to `0` for Stage 2B. Leave the last two unset for Stage 2A. Leave all three unset for the ordinary renderer. The new path has no persistent setting. Check the console for `Compact lighting active (VDC3)` and `Compact reflections active`. A switch alone does not prove admission.

The path requires complete compatible static receivers, a live authenticated reflected field, bindless texture support, the 4× VDC3 lighting path, 32-wide ballot and shuffle subgroups, the required SSBO and image stages, and room for both managed and driver peaks. The detail header must match the receiver triangle count. Survey and bounds dispatches support at most 65,535 draws and 65,535 blocks of 64 faces. Other cases keep existing paths. Shader or driver errors still surface as errors.

## Storage and execution

- [Frame submission](../../../../GEngine/src/Renderer/FrameSubmission.cpp) scopes the region and batch buffers to bindings 4 and 5 around compact evaluation. The existing pass restores image state. The planar draw also restores its framebuffer, VAO, indirect buffer, clip enable, depth and color writes and affected raster states.
- [CompactVisibility.inl](../../../../GEngine/src/Renderer/CompactVisibility.inl) selects compatible programs and accounts for the complete allocation before creating storage. It reevaluates admission after allocation and on subsequent frames. If a resident hybrid later loses the ordinary safety margin, the pass retires it and marks compact admission unavailable for that field and viewport. A changed generation, viewport or sample count resets admission. A slow fallback can occur under pressure.
- [CompactReflections.inl](../../../../GEngine/src/Renderer/CompactReflections.inl) owns the cube array, native projected visibility target, geometric bounds and command buffers. Its lifetime is the enclosing compact generation. A final-use fence covers both bindless handles and the charge. A failed fence creation forces completion. The two private handles are made nonresident before deleting the backing storage.
- [Material](../../../../GEngine/include/GEngine/Assets/Shaders/compact_material.comp) writes six full-precision records per covered lane. An uncovered lane has no side and an explicit roughness sentinel. [Lighting](../../../../GEngine/include/GEngine/Assets/Shaders/compact_lighting.comp) finishes rough surfaces directly. Narrow surfaces reuse the emission slot only after the last lighting read. A barrier separates refinements from the final reflection dispatch. Each stripe completes before its records are reused.
- [Reflection kernels](../../../../GEngine/include/GEngine/Assets/Shaders/compact_reflection.comp) use the original [field reader](../../../../GEngine/include/GEngine/Assets/Shaders/pbr_cascade_shadow.frag) in memory. The [shared layout](../../../../GEngine/include/GEngine/Assets/Shaders/compact_planes.glsl) is also used by the planar [vertex](../../../../GEngine/include/GEngine/Assets/Shaders/compact_planar.vert) and [fragment](../../../../GEngine/include/GEngine/Assets/Shaders/compact_planar.frag) stages. Masks are compacted in ascending block order within each view. The 64-lane pack pass sums disjoint portions of the two bitsets. Each visible block contributes at most once per view. The largest possible list contains twice the block count. SSBO and command barriers precede the indirect draw. The result is sampled only after the draw and framebuffer transition.
- The local cache preserves eight lobes per site, 196,608 pending fills, 98,304 two-stencil contacts, eight-slot collision search and the two-ended stream of at most 32 bytes per coverage lane. The original overflow and direct refinement routes still apply. The separate Stage 2B path keeps 1,572,864 slots, 128 columns and seven record planes. The new variant changes retention and scratch dimensions only. No cache contains previous-frame camera shading.

## Checking the local results

Use Python with assertions enabled and the existing study environment, including NumPy, SciPy and Pillow. Run the following from the worktree root. The check reads existing artifacts. It does not rebuild, launch an Editor or rewrite the frozen comparison.

```powershell
$lab = 'docs/pre_editor/realtime_lighting/stage2c'
& C:/Python/venv/Scripts/python.exe -B -E -s "$lab/verify.py" --protected
```

The earlier Bistro Night protection checker intentionally diagnoses two tracked worktree differences. The Stage 2C checker requires exactly `FrameSubmission.cpp` and `tools/runtime_assets.json` in that diagnostic. It separately checks the new and untracked compact sources against the build records, exact old snapshots, packaged shader bytes, untouched field, installed products and camera evidence. The check depends on the original local worktree and observer objects. For the archived probe-only measurements, the checker keeps the original left-to-right addition of the three timestamps. The later sum grouped the same terms differently and changed 16 values by floating-point rounding. All saved timing comparisons remain exact.

To inspect the measured budgets and slow intervals directly, use the same shell and the following command.

```powershell
& C:/Python/venv/Scripts/python.exe -B -E -s "$lab/facts.py" timing rcEndurance rcTourA rcTourB rcMatched rcBaseline
```

## How the observations were made

1. [campaign.py](campaign.py) recorded the [entry snapshot](../../../../logs/pre_editor/realtime-lighting/rcEntry/snapshot.json) before changes. Do not run `entry` again. [coverage.py](coverage.py) projects the verified Stage 1 hit coordinates into the original cameras. It reports a necessary condition for direct screen-space coverage, with no depth test or interpolation claim.
2. [build.py](build.py) compiles only the Release submission unit and links the existing isolated Editor observer. Exact marker insertions occur in private copies. The source build uses `--production` for the original translation unit without insertions. [native.py](native.py) links that object to the same Editor pose and clock host with empty marker callbacks. [shaders.py](shaders.py) checks expanded specializations on the actual GL driver. The Editor link and draw check the coupled interfaces.
3. [campaign.py](campaign.py) runs an isolated warm profile on C with the existing 100 ms board monitor and 360 s limit. It requires 2 GiB beyond the 20 GiB disk floor at launch, checks another GiB of slack during the run and rejects a concurrent Editor. GPU allocation and release checks inside the engine remain independent. The 13-pair sequence writes approximately 309 MiB of raw images after timing. [storage.py](storage.py) can share verified byte-identical raw captures **only among new Stage 2C runs** and apply transparent NTFS compression. Stock DLLs and assets are linked only among private Stage 2C copies.
4. [facts.py](facts.py) checks interval denominators and reports all windows, including misses above 33.333 ms. [visual.py](visual.py) reads matched RGBA and pre-display half-float data, reproduces the native PNGs and measures connected changes, local crops, reference differences and four pan transitions. [legacy_check.py](legacy_check.py) reuses the isolated legacy projects, profiles and post-timing comparisons. The default 200 settling intervals and 1,000 timed intervals per launch are unchanged.

GPU labels are the ends of consecutive timestamp intervals. The historical label `ray` covers the narrow reflection dispatch, including the final HDR write and image barrier. It does not imply a current-frame ray trace. The sum also includes `beginViews`, `selectViews`, `project`, `setup` and `synchronized`. The broad-lobe mix inside lighting remains charged there. Per-stripe traffic and planar metadata are read only on untimed captures. The production-unit sustained run has no per-stripe markers, forced cold-cache clear or diagnostic resource readbacks during the route.

