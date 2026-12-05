# Post-Phase-39 collider shape replacement

## Reproduction

The previous ordinary Release Editor, SHA-256 `13975315e5c7b363b0251153faf2deeb9f3e13960ae527309f03de5c56e34650`, requested overlap confirmation for two contained replacements. One was a 1 m radius sphere inscribed in a scaled box with 1 m effective half-extents. The other was a box with 0.5 m half-extents inside a 1 m radius sphere on a body rotated 30°. Both were exercised in Properties in the same private scene with nearby colliders. [Box to Sphere](../../logs/pre_editor/post-phase-39/collider-replacement/before/contained-box-to-sphere-refused.png) · [Sphere to Box](../../logs/pre_editor/post-phase-39/collider-replacement/before/contained-sphere-to-box-refused.png)

The existing Native safety calculation used an expanded sphere enclosure and could establish containment only against an old box or an identical shape. An eligible neighbor could therefore make the result indeterminate even when the new solid lay entirely inside the old one. The first correction also exposed a false rejection on Undo. Restoring the box failed because the conservative sphere bound reached it from 3 m away. [Intermediate Undo observation](../../logs/pre_editor/post-phase-39/collider-replacement/after/undo-box.png)

## Production change

On an explicit Box/Sphere edit, admission reads the published Jolt primitive and constructs the proposed primitive using the same effective dimensions and world pose as the commit. It checks the sphere against the six box faces or the eight box corners against the sphere. It accepts proven tangency. Offset cases use outward-rounded bounds. If containment cannot be established, the existing neighbor assessment can now prove strict separation using the actual Jolt Box/Sphere bounds. A positive gap is required for separation. The sharp box uses its published zero convex radius and the sphere its full radius. [Jolt shape construction and readback](../../GEngine/src/Physics/JoltBackend.cpp) · [Private provider interface](../../GEngine/src/Physics/WorldBackend.h) · [Admission checks](../../GEngine/include/GEngine/Physics/PhysicsSystem.cpp)

Pending consent is discarded when the draft changes. Confirm checks the descriptor, target and world state at the transaction boundary. Cancel leaves the published shape and history intact. Properties previously rechecked every body's snapshot on each frame while consent was pending. The new geometry reads run only during an explicit assessment or edit, including history replay. The depth-aware debug pass, its draws and attachments, and the physics step receive no new work. [Properties](../../GEngineEditor/src/ProjectEditorHost.cpp) · [Document publication](../../GEngine/src/Project/SceneDocumentPhysics.cpp)

## Ordinary Release results

| Action | Observed result |
|---|---|
| Apply the 1 m sphere on the scaled box | Both viewports immediately drew the sphere. Saving recorded radius 1 and preserved Transform scale 2. [Editor](../../logs/pre_editor/post-phase-39/collider-replacement/delivery/contained-box-to-sphere.png) · [Saved data](../../logs/pre_editor/post-phase-39/collider-replacement/delivery/saved-sphere.json) |
| Undo and Redo | Undo restored the 2 m box and its authored 0.5 m half-extents. Redo restored the sphere. [Undo](../../logs/pre_editor/post-phase-39/collider-replacement/delivery/undo-box.png) · [Redo](../../logs/pre_editor/post-phase-39/collider-replacement/delivery/redo-sphere.png) |
| Apply the 0.5 m half-extents box on the rotated sphere | The box retained the body's pose. The original sphere already overlapped a neighbor. Containment established that the edit could add no overlap. [Editor](../../logs/pre_editor/post-phase-39/collider-replacement/delivery/contained-sphere-to-box.png) |
| Attempt a 1.75 m radius sphere at the scaled box | The Editor displayed “RejectRisk: proven new or worsened overlap” and kept drawing the box. Cancel dismissed consent and kept the radius editable as a draft. Saving produced the same scene bytes as before the attempt. Explicit confirmation on a fresh attempt published the larger sphere. [Warning](../../logs/pre_editor/post-phase-39/collider-replacement/delivery/actual-overlap.png) · [Cancelled](../../logs/pre_editor/post-phase-39/collider-replacement/delivery/cancelled.png) · [Explicit confirmation](../../logs/pre_editor/post-phase-39/collider-replacement/reopened/explicit-consent.png) |
| Save and open in a fresh process | The perspective and orthographic views drew the saved sphere and rotated box together. Both final Editor sessions exited with code 0. [Saved descriptors](../../logs/pre_editor/post-phase-39/collider-replacement/delivery/saved-final.json) · [Reopened scene](../../logs/pre_editor/post-phase-39/collider-replacement/reopened/saved-colliders.png) |

The ordinary Release x64 Editor and PhysicsTests targets built with **0 warnings and 0 errors**. The focused `PhysicsTests.exe --collider-replacement` run passed **29 checks**, including exact face and corner tangency, one representable step beyond the face, offset shapes, uncertain contacts and expired confirmation after a neighboring body moved. Certified containment used zero pair queries. The saved scene checks, SDK geometry checks and wireframes all agreed. [Build](../../logs/pre_editor/post-phase-39/collider-replacement/build-delivery-release.log) · [Focused test results](../../logs/pre_editor/post-phase-39/collider-replacement/delivery-tests.log) · [Test cases](../../PhysicsTests/src/main.cpp)

Whole-frame performance was not remeasured for this authoring-only change. The stationary Bistro CPU/P99 and box-stack frame-time findings remain **INCONCLUSIVE**, as does OD-11. Formal qualification remains **SUSPENDED**. Default primitive dimensions also still matter. A 1 m radius sphere extends outside a default unscaled box with 0.5 m half-extents. An unresolved or demonstrated overlap can still require confirmation. [Previous occlusion and performance review](POST_PHASE_39_COLLIDER_OCCLUSION_REVIEW.md)

## Owner inspection

[Ordinary Release x64 Editor](../../bin/Release/GEngineEditor/GEngineEditor.exe) · SHA-256 `c0293926dce345c778f05f181f086e9d214bec4f357daf1275d814b84df7f961`. [Verified session identity](../../logs/pre_editor/post-phase-39/collider-replacement/delivery/session.json)

1. Open the [private project with the original shapes](<../../runtime/tmp/post39-shape/before/Review/Collider Replacement.geproject>). Choose **Gizmos → Collider outlines → All** if the wires are hidden.
2. In **Properties → Collider**, change **A - Scaled box** to **Sphere**, leave **Radius** at **1 m**, and choose **Apply collider**. Use **Ctrl+Z** and **Ctrl+Y** to compare both outlines. On **B - Rotated sphere**, apply **Box** with **0.5 m** half-extents on all axes.
3. With A back in its original box state, try a **1.75 m** sphere. **Cancel replacement** should keep the box visible. **Revert** restores the authored values in Properties.
