# Phase 37 mixed-shadow inspection

Open the [ordinary Release Editor](C:/dev/GEngine-pre-editor/bin/Release/GEngineEditor/GEngineEditor.exe) and [RenderingShowcase](C:/dev/GEngine-LocalProjects/RenderingShowcase/RenderingShowcase.geproject). In **Content Browser → Project Assets → Scenes**, search for **Mixed Independent Shadows**. Double-click the dining-room thumbnail or drag it onto the viewport. This scene shares the Bistro Interior assets. The four Lighting Stress scenes remain available under their original names.

### Cameras

| Select in Hierarchy | World position (m) | What to inspect |
| --- | --- | --- |
| **Review Camera - Dining Room** | (0.05, 1.44, −1.43) | The opening view frames the table legs, chairs and floor together. Rotate slowly across the room to check moving shadow edges and cascade transitions. |
| **Review Camera - Table Contact** | (3.40, 1.55, −1.40) | Click **Pilot Camera** to inspect the bottle, tabletop and chair contacts up close. Click **Stop Piloting** to return. |

### Six independent owners

In Edit mode, expand **World Settings → Rendering → Runtime information**. The opening view should report **2 directional / 2 point / 2 spot**. Search **Hierarchy** for each name below. In **Properties**, clear **Cast Shadow**, inspect the result, then use **Undo** before selecting the next light. The light should continue illuminating the scene while its own shadow disappears. Other lights can still shade the same surface.

| Type | Exact lights to select, one at a time | Expected owner count while off |
| --- | --- | --- |
| Directional | **Directional - Window Daylight**, **Directional - Dining Room Fill** | **1 / 2 / 2** |
| Point | **Point - Moving Table Lamp**, **Point - Rear Table Lamp** | **2 / 1 / 2** |
| Spot | **Spot - Moving Table Pool**, **Spot - Rear Table Pool** | **2 / 2 / 1** |

For a seventh-owner check, enable **Cast Shadow** on **Study Spot 3**. The count should become **2 / 2 / 3**. Undo to return to the saved six-owner setup.

### Motion and performance

1. With all six owners enabled, choose **Simulation → Start** from the dining-room view. Watch **Moving reference caster**, the moving table lamp and the moving Spot pool. Orbit and pan while they move. Look for continuous contact, stable edges at cone and cube-face boundaries, and shadows from casters just outside the viewport. Stop simulation to restore the authored pose.
2. For a timing check, set the active view to **Fixed 1920 × 1080**, **4× MSAA**, **16× AF** and **High** shadows. Use the **Performance Profiler** to compare stationary and moving frames. Inspect frame P95/P99 and the Directional, Point, Spot and opaque GPU times. A stationary cached scene can have no shadow-map draws. A moving light or caster should update the affected maps.
3. The RTX 3070 Laptop objective is **60 FPS**, **P95 ≤ 16.67 ms** and **P99 ≤ 20 ms** during combined motion. The original stress scenes retain their **1 / 2 / 3** owner mix. This Editor measured about **51 FPS** in Sponza Day, **64** in Sponza Night, **68–74** in Bistro Interior and **53** in Bistro Exterior. Bistro Interior's frame tails varied between runs. These figures describe the original stress scenes.
