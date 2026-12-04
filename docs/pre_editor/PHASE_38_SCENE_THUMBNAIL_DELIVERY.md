# Phase 38 Scene thumbnail delivery

**All 19 RenderingShowcase scenes have a verified 512 × 288 thumbnail in the ordinary Editor cache.** A fresh Release process restored every card. All 19 images were visible together while Work Lamp remained open. [Actual Content Browser screenshot](../../logs/pre_editor/phase-38/card-coverage-verify-final/scene-cards.png) · [Labelled image sheet](../../logs/pre_editor/phase-38/scene-card-delivery-01/scene-thumbnails.jpg)

| Delivery action | Count | Scenes |
| --- | ---: | --- |
| Rendered missing cards from saved cameras | 4 | Sponza Day, Sponza Night and their two Lighting Stress variants |
| Refreshed a stale card | 1 | Environment Showcase |
| Installed a previously verified production render | 1 | Bistro Exterior - Lighting Stress |
| Retained the existing cards in place | 13 | Bistro Exterior, Bistro Interior, Bistro Interior - Lighting Stress, Capacity Overflow 257, Dense Overlap 256 Lights, Distributed 256 Lights, Industrial Warehouse, Local Shadow Contact, Medieval Village, Mixed Independent Shadows, PBR Material Gallery, Shadow Contact, Work Lamp |

The production renderer used `PhysCamera001` for both Sponza Day scenes, `PhysCamera003` for both Night scenes and `Presentation camera` for Environment Showcase. The Environment Showcase card initially matched its scene key, but the stored digest for the 654-byte Sunny Country Road environment descriptor was stale. The Editor detected the mismatch and refreshed that card. The project descriptor and all 19 saved scenes retained their original SHA-256 identities. [Dependency change](../../logs/pre_editor/phase-38/scene-card-delivery-01/environment-refresh.json) · [Per-scene inventory, cameras and hashes](../../logs/pre_editor/phase-38/scene-card-delivery-01/inventory.json)

## Cache verification

The final fresh session recorded **19 hits, zero misses and zero source bytes rehashed** across 16,101 dependency references. These hits restored the checksummed pixels without opening a scene or preparing its models, materials, shadows or environment. Returning to Project Assets and reopening Scenes added **zero cache probes**. All 248 persistent raster files retained their sizes and write times across that navigation. [Fresh-process reads](../../logs/pre_editor/phase-38/card-coverage-verify-final/scene-card-reads.tsv) · [Warm navigation record](../../logs/pre_editor/phase-38/scene-card-delivery-01/navigation.json) · [Reopened folder](../../logs/pre_editor/phase-38/card-coverage-verify-final/reopened-scenes.png)

Five cache buckets were full. Each received its intended record after verifying and retaining a byte-for-byte backup of a superseded shader-revision entry. The stale Environment Showcase record was refreshed in its own slot. The other 242 slots kept their original sizes and write times. The ordinary raster cache grew by 2.71 MiB. Temporary render-profile copies were removed after verification. The largest generation session peaked at 5.79 GiB of engine-accounted GPU allocations. All sessions recorded zero admission refusals and zero live accounted bytes at exit. [Installation record](../../logs/pre_editor/phase-38/scene-card-delivery-01/installed.json) · [Generation accounting](../../logs/pre_editor/phase-38/card-coverage-generate/gpu-memory.csv) · [Temporary cache cleanup](../../logs/pre_editor/phase-38/scene-card-delivery-01/temporary-raster-cleanup.json)

## Owner inspection

1. Open [RenderingShowcase](C:/dev/GEngine-LocalProjects/RenderingShowcase/RenderingShowcase.geproject) with the [ordinary Release x64 Editor](../../bin/Release/GEngineEditor/GEngineEditor.exe). The reviewed executable was reused without a rebuild. SHA-256 `cf2848be07200c874bc29f530b6043145c91a9cda38713e1585e155f7b9923c7`.
2. In **Content Browser → Project Assets → Scenes**, scroll through the four Sponza cards, both Bistro pairs, Mixed Independent Shadows and Environment Showcase. Compare the saved-camera images with the labelled sheet above.
3. Click **Up** to return to Project Assets, then reopen **Scenes**. The same cards should reappear with the active viewport scene intact. The inspection session's temporary docking and camera settings were restored. [Preference restoration](../../logs/pre_editor/phase-38/scene-card-delivery-01/preferences-restored.json)

**Phase 38 awaits Owner acceptance.** The strict 1 ms cold-processing gate remains **FAILED**. Bistro Exterior whole-frame non-regression and OD-11 remain **INCONCLUSIVE**. Loading, CPU and process-memory findings remain unresolved. The 60 FPS objective stands, formal performance qualification remains **SUSPENDED**, and the proposed performance exceptions await Owner disposition. [Controlling review](PHASE_38_EDITOR_UX_AND_SCENE_THUMBNAIL_REVIEW.md)
