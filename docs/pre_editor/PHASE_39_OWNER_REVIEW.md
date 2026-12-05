# Phase 39 · Owner lighting review

Open `C:/dev/GEngine-LocalProjects/RenderingShowcase/RenderingShowcase.geproject` in the ordinary Release Editor. Under **Content Browser → Scenes**, double-click a card or drop it on the viewport. If the workspace recalls another view, select the saved camera in Hierarchy and click **Pilot Camera**. For clean views, clear **Light Icons** and **Camera Icons** under **Gizmos**. Leave **View → Inspection lighting** off.

## Compare the same materials

| Lighting | Action | Expected result |
| --- | --- | --- |
| Combined | Open **Environment Showcase**. Its **IBL presentation camera** frames the four references, bench and 12 grid spheres. | Chrome and gold reflect the surroundings. The studio lights add highlights and cast shadows. |
| Direct only | Leave **Enable IBL** checked. In **World Settings → Environment**, Ctrl-click **IBL intensity**, enter **0** and press **Enter**. Undo restores the combined view. | Reflections and environment fill disappear. Direct highlights, shadows and authored emission remain. |
| IBL only | Open **Environment Showcase - IBL Only**. The same three studio lights are saved disabled. | Chrome reflects the panorama. Diffuse materials retain broad illumination. Direct-light shadows disappear. |

Clearing **Enable IBL** restores the historical ambient fill. Use that checkbox to compare with earlier scenes. Across each grid row, a sharp reflection broadens with roughness. Across the rows, increasing metallic response tints the reflection.

In the IBL-only scene, switch among the four **Environment** assets. Drag **Environment rotation** to turn sky and reflections together. **IBL intensity** changes surface lighting. **Background intensity** and **Skybox visibility** affect the sky independently. Escape cancels a drag.

## Four large-scene cards

| Scene | Saved camera | HDR environment · rotation · IBL intensity | Inspect |
| --- | --- | --- | --- |
| Sponza Day - IBL Showcase | PhysCamera001 | Sunny Country Road · 32° · 0.36 | Courtyard stone and recessed arcade columns |
| Sponza Night - IBL Showcase | PhysCamera003 | Night Bridge · −55° · 0.32 | Warm arches, bright highlights and dark bays |
| Bistro Interior - IBL Showcase | Review camera | Studio Small 03 · −28° · 0.16 | Bar fittings, furniture and patterned floor with the sky hidden |
| Bistro Exterior - IBL Showcase | Review camera | Venice Sunset · 65° · 0.50 | Blue storefront, street and recessed doorways |

In either Bistro showcase, toggle **Enable IBL** at the saved camera. Look at the floor and chair frames inside, or the blue storefront and paving outside. These two scenes neutralize the original materials’ uniformly black AO input through local material assignments. They share the original textures and meshes.

On the 8 GiB GPU, inspect Sponza Day first from a fresh session, then Sponza Night. A direct Bistro Exterior → Sponza Day transition exceeded the memory budget and kept Bistro visible. Reopening the project allowed Sponza Day to load at its authored quality.

Global IBL cannot account for walls, nearby reflections or room-by-room lighting. The existing viewport can clip bright highlights. For timing, use **Performance Profiler** at fixed **1920 × 1080**, **4× MSAA**, **16× AF** and **High** shadows. The four original **Lighting Stress** cards retain the dynamic 32-light, six-shadow-owner workload.
