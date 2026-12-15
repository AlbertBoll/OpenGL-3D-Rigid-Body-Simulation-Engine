# Editor interaction and collider regression

**Private Release x64 · 14 December 2026 · Scoped Owner PASS**

## Owner decision

The Owner completed manual review and approved the Editor interaction regression candidate. This closes the interaction campaign for [Release `608bab41a0c7…`](editor_interaction/review.json) and its [private archive](../../logs/pre_editor/editor-interaction/review.zip). The original [submitted review](../../logs/pre_editor/editor-interaction/submitted-review.txt) retains the exact bytes recorded in the [evidence index](../../logs/pre_editor/editor-interaction/review-inputs.json). The manifest records the pre-decision state. This section records the subsequent Owner PASS. All candidate files and recovery dependencies remain unchanged.

The Owner accepts the current switch to scene lighting after incompatible static-object edits as a **temporary limitation**. Keep validity checks and stale warnings in force. The [Lighting Production Integration requirements](proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md#lighting-production-integration) mandate regional invalidation where appropriate, incremental baking, stable and visually reasonable editing previews, an Editor **Build Lighting** workflow with progress and cancellation, and restoration of valid baked lighting after Undo.

The PASS leaves the recorded performance misses, reflection limitations, residual light leaks and large-scene collision integration requirements open. The isolated Jolt column result below stands. Phase 43 remains **rejected and unpublished**. The Owner granted no publication authority. No interaction tests were repeated for this decision.

## Reviewed scope

The Editor saved actual transforms through mouse handles, T/R/S and Properties. It retained a two-object edit and the changed display preference across restart. The original Jolt box landed on the edited floor at both tested heights. The 64 MiB Sponza scene still showed both selection contours. No Owner project, installed Editor, lighting asset or earlier checkpoint was replaced. Nothing was published.

**Important scope limit.** The seven review scene files have zero authored physics bodies. The Editor has no triangle-mesh collider or Character Controller binding in this build. Findings for those features come from an isolated Jolt library check. Its column stopping-position assertion failed. The retained trace and geometry explain that result below.

## Open the review build

From the worktree root, run

```powershell
python -B docs/pre_editor/editor_interaction/open_editor.py --site replay
```

The [launcher](editor_interaction/open_editor.py) creates a fresh writable project and profile under `runtime/tmp/interact/review`. The first launch verifies the inherited files and builds a private texture cache. Use `--site owner` instead on the first visit to start at the saved Owner camera. Later launches with either option keep edits and preferences. Use `--resume` to reopen explicitly or `--check` to verify the package without starting the Editor. The test copies are separate. The installed Editor and earlier launchers still open their respective versions.

1. Pick the lion in the recess. Try a Move handle or T, type `0.2`, then press Enter. Escape leaves the tool. Try R after maximizing the viewport and S after restoring it, without picking again.
2. Edit Translation Y in Properties. Shift-click the decal on the left wall to add it. Move both, then use Ctrl+Z and Ctrl+Y. Incompatible edits switch to visibly brighter scene lighting. Undoing back to the matching geometry restores the original bake.
3. Save with Ctrl+S, close and reopen with `--resume`. Check the values and lighting status. An explicit change to **Gizmo visibility → Transform gizmos** persists. Turning it off deliberately hides the tools and disables their shortcuts.

For a manual physics check, save first, then use **File → Project Browser** to open `runtime/tmp/interact/box/Box Motion Review.geproject`. This is the disposable edited copy with the raised floor. Set **Gizmo visibility → Collider outlines → All**. Select Box in the hierarchy, switch to Simulation, start and stop, then reset. The box should rest near Y 1.3224 m and reset to 3.5 m. The project switch is an optional manual route. The automated physics visits opened this copy directly.

## What prevented editing

* The [working input review](../../logs/pre_editor/phase-33/gizmo-input-01/OWNER_QUALITY_REVIEW.md) exercised actual edits with [Transform gizmos on](../../logs/pre_editor/phase-33/gizmo-input-01/initial-preferences/display.txt). The normal host defaults to on. The rejected [launcher](selection_outline/open_candidate.py) reapplied the measurement profile on every launch. The fifth value on line two of [the saved profile](../../logs/pre_editor/editor-interaction/original/display.txt) was zero. That value controls drawing, toolbar activation and T/R/S through `display.transform` and `canActivate`. The preceding Stability and Outline builds shared the same host source. The outline allocator did not change that gate.
* In the rejected ordinary executable `e3afcc1d`, the [selected lion](../../logs/pre_editor/editor-interaction/baseline/selected.png) remained [unchanged after T](../../logs/pre_editor/editor-interaction/baseline/blocked.png). [Disabled Move picked the ceiling behind it](../../logs/pre_editor/editor-interaction/baseline/toolbar.png). The active entity changed. An initial coordinate-based Properties attempt made no transform change. After reselecting the lion, [Properties saved Y = 0.38 m](../../logs/pre_editor/editor-interaction/baseline/lionEdited.gescene) with tools still off. Turning on [the unchecked setting](../../logs/pre_editor/editor-interaction/baseline/settings.png) in the **same process** enabled T and [saved a 0.20 m move](../../logs/pre_editor/editor-interaction/baseline/translated.gescene). This isolated the cause before source changes. No general input outage, static-object edit lock or read-only scene was observed.
* The previous materializer also refused a modified scene on a subsequent visit. Its guard protected frozen inputs. The new launcher uses that verifier for initial creation only, sets the transform preference once and then reopens the writable copy. It continues to verify the supplement, executable, DLLs and shader. It never silently replaces a changed project with a benchmark copy.
* A [first correction](../../logs/pre_editor/editor-interaction/editing/actions.csv) exposed a separate focus loss. The maximized ImGui window appeared while keyboard focus stayed on the docked viewport. [R had no effect](../../logs/pre_editor/editor-interaction/editing/rtool.png) until a viewport click. The final host transfers focus once on maximize and restore. Disabled viewport buttons now consume their own rectangles, including for picking. [Clicking disabled Move kept the lion](../../logs/pre_editor/editor-interaction/final/shielded.png). Existing text-field, navigation, simulation, capture and tool restrictions remain in force.

## Final ordinary Editor evidence

The [host patch](../../logs/pre_editor/editor-interaction/review.patch) is the only production source delta from Outline. The [source](editor_interaction/source/GEngineEditor/src/ProjectEditorHost.cpp) and [final manifest](editor_interaction/review.json) identify the tested Release `608bab41a0c7529dd2e0e0209a9aa9987551e7ec1c1b918cb19cdd1c8857f991`. The first isolated build stopped in recipe argument preparation. The corrected x64 Release engine, core and Editor compiled with zero warnings or errors. The focus change recompiled only the host and relinked the same dependencies. The [initial package](editor_interaction/candidate.json) remains diagnostic history. The final launcher check verified 5,304 recovery inputs.

The [action trace](../../logs/pre_editor/editor-interaction/final/actions.csv) uses ordinary window input. The checks below use saved entity IDs and transforms. Saving expands floats and defaults, so a file hash change alone does not establish a transform.

| Operation | Observed result |
| --- | --- |
| Maximize and restore | [R, 10°](../../logs/pre_editor/editor-interaction/final/focused.png) changed the quaternion without a second click. [S, 1.1×](../../logs/pre_editor/editor-interaction/final/restored.png) changed all scale components from 0.469963 to 0.516959. Two Undos restored all 157 transforms. |
| Numeric move, handle and Properties | T moved X from −15.945751 to −15.745751 m. [Dragging the handle](../../logs/pre_editor/editor-interaction/final/handle.gescene) moved Y from 0.228044 to 0.561010 m. [Properties](../../logs/pre_editor/editor-interaction/final/properties.gescene) set Y to 0.38 m. |
| Multi-selection and history | [Lion and decal](../../logs/pre_editor/editor-interaction/final/group.png) both moved +0.10 m on X. Only those two IDs changed transform. Undo reproduced the Properties save byte for byte. Redo reproduced the group save. |
| Reopen | [The same ordinary executable](../../logs/pre_editor/editor-interaction/resumed/run.json) loaded that exact group save and retained the changed selected-light-bounds preference. [Properties and the stale warning](../../logs/pre_editor/editor-interaction/resumed/reopened.png) were visible. A further +0.04 m moved the lion. Undo and Save restored the reopened bytes. |

### Lighting validity

The old [live preview](../../logs/pre_editor/editor-interaction/baseline/preview.png) moved geometry before the document revision advanced. The renderer could still sample the previous directional bake. During a staged transform the host now clears the directional binding and its draw and receiver spans for that submission, and marks the associated reflection geometry noncurrent. The document and cached bake stay intact. [Preview feedback](../../logs/pre_editor/editor-interaction/final/draft.png) identifies the scene-lighting fallback. After commit the existing input and geometry match checks decide validity. [Undo rebound all 401 draws](../../logs/pre_editor/editor-interaction/final/console.log). [Reopening the edited scene](../../logs/pre_editor/editor-interaction/resumed/console.log) reported stale and never bound those draws. No rebake, lighting architecture change or reflection qualification was performed.

## Physics and colliders

The [inventory and preservation checks](../../logs/pre_editor/editor-interaction/verification.json) cover the supplied Sponza, Bistro and Warehouse scene variants. Their visual geometry does not imply a physics body. No colliders were assigned. The existing `SceneDocumentPhysics.cpp` initializes Jolt. The engine's `CollisionShapeDesc` admits boxes, spheres, capsules and convex hulls. The integration sample uses the two existing box shapes in a copy of **Box Motion Review**. Other shapes were outside that sample.

The [Phase 33 motion observation approach](../../logs/pre_editor/phase-33/p0-new-body-motion-01/observe-frame.inc) was adapted in a [separate read-only link](editor_interaction/observe.inc) of the final host. It sampled committed frames and simulation, without driving state. The review executable contains no observer. The [comparison](editor_interaction/check_motion.py) independently transformed the saved centers and extents, compared the effective Jolt body with current scene state, and checked the draw basis and wire vertices against the interpolated presentation pose. The two poses intentionally differ in motion. Draft manipulations were checked at commit.

| Check | Result from real input and simulation |
| --- | --- |
| [Initial configuration](../../logs/pre_editor/editor-interaction/bodies/before.gescene) | Box was dynamic, mass 1, local half-extents (0.5, 0.5, 0.5) m and zero center offset. Plane was static, local half-extents (0.5, 0.0002278423, 0.5) m with Y offset −0.0002278423 m. Its 43.89 scale gives 21.945 m horizontal half-extents, a center 0.01 m below the origin and 0.02 m total thickness. Both retained Collider and Rigid Body. |
| Mouse gizmos | [X drag](../../logs/pre_editor/editor-interaction/bodies/dragT.gescene) moved −0.165668 to 0.749472 m. [Ring drag](../../logs/pre_editor/editor-interaction/bodies/dragR.gescene) changed quaternion Z from 0 to −0.289665. [Center drag](../../logs/pre_editor/editor-interaction/bodies/scaled.png) scaled uniformly to 1.29. |
| Keyboard and Properties | [T +0.30 m, R 12°, S 1.12×](../../logs/pre_editor/editor-interaction/bodies/keyS.gescene) changed pose and scale to 1.4448. Properties set Y to 3.5 m, Euler X to 0° and scale X to 1.8. The [result](../../logs/pre_editor/editor-interaction/bodies/propS.gescene) had effective half-extents (0.9, 0.7224, 0.7224) m. |
| Lifetime and groups | [Duplicate](../../logs/pre_editor/editor-interaction/bodies/copy.png), Delete, Undo and Redo gave 2 → 3 → 2 → 3 → 2 bound bodies. The copy had a distinct ID and handle. [Box and Plane](../../logs/pre_editor/editor-interaction/bodies/multi.png) both moved +0.20 m. Group undo and redo reproduced the exact saved states. Reload reconstructed both edited bodies. |
| Start, Stop and Reset | The box fell from 3.5 m, reached −5.886 m/s in the samples, and [stopped at 0.722400 m](../../logs/pre_editor/editor-interaction/bodies/stopped.png) with zero vertical speed and its bottom at the floor. Stop held the working pose. [Reset](../../logs/pre_editor/editor-interaction/bodies/reset.png) restored the authored pose and tick zero. The saved scene was unchanged. |
| Collision after reload | In the [reopened copy](../../logs/pre_editor/editor-interaction/reloaded/reloaded.png), Properties [raised the static floor](../../logs/pre_editor/editor-interaction/reloaded/newFloor.png) to 0.60 m. The falling box [settled at 1.322400 m](../../logs/pre_editor/editor-interaction/reloaded/landed.png) with bottom 0.5999999 m and zero vertical speed. The 0.60 m change in resting height demonstrates contact with the moved body. |

Across [121 sampled frames and 244 body records](../../logs/pre_editor/editor-interaction/motion.json), the largest absolute coordinate error in world bounds or visible collider corners was below 0.000001 m. No physics regression was demonstrated in this workflow. Physics sources, serialization and backend selection are unchanged. A separate Native fixed-step box drop using the existing PhysicsTests recipe settled at 0.500000 m with zero vertical velocity. This is a compatibility sample only.

### Triangle meshes and character movement

The standalone [library probe](editor_interaction/provider.cpp) used the linked Jolt SDK and [four existing GLB surfaces](editor_interaction/triangles.py) at their Sponza transforms, including the floor and steps, wall, columns and arch. It created only in-memory test bodies. No scene gained a collision component. The SDK box fell to Y 0.480 m at rest. A 0.30 m radius `CharacterVirtual` capsule climbed from supported Y 0.0994 to 0.7500 m, then a separate route hit the wall at Z 5.7057 m and remained supported.

**[The probe exited 1](../../logs/pre_editor/editor-interaction/provider.log).** It expected the capsule to stop in front of a column. Jolt reported collision with that column. With continued forward input the capsule slid sideways from X 8.25 to 7.5431 m and stopped at the wall beyond. [Horizontal sections of the original column](../../logs/pre_editor/editor-interaction/column.json) put its surface 0.3207–0.3241 m from the capsule center at steps 75, 90, 105 and 120. By step 90 the forward centerline cleared the column. These samples support sliding around the edge. They cannot establish continuous clearance at every step. The failed endpoint prediction is retained without a replacement run. Neither this SDK test nor viewport navigation establishes an Editor Character Controller or authored mesh collision workflow.

## Selection, resources and preserved limits

The first pick followed Windows maximize to 2560 × 1360. [Lion](../../logs/pre_editor/editor-interaction/final/fullLion.png) and [decal](../../logs/pre_editor/editor-interaction/final/fullDecal.png) retained 2,394 and 12,288 measured gold pixels. The foreground lamp stayed clear. [Target records](../../logs/pre_editor/editor-interaction/final/opening.csv) retained physical 1920 × 1080, 4× MSAA, five 4096 shadow layers and one viewport storage identity through resizes. The ceiling remained 64 MiB, with 65,915,596 live lighting bytes and the 1 GiB reserve. [Peak managed GPU allocation](../../logs/pre_editor/editor-interaction/final/gpu-memory.csv) was 6,432,559,752 bytes. All six Editor processes exited cleanly with zero refusals and zero managed bytes at exit.

The [same Outline reduction](../../logs/pre_editor/editor-interaction/selection.json) found 9,763 consecutive selected frames plus 1,116 on reopen. CPU and GPU intervals overlap. Values include the external shared stencil stamp when present and omit two unavailable closing GPU queries per visit. These are selection costs from interactive visits, separate from submission timing.

| Final path | CPU / GPU samples | CPU median / P95 ms | GPU median / P95 ms |
| --- | ---: | ---: | ---: |
| Shared solid | 8,442 / 8,442 | 0.197 / 0.253 | 1.557 / 2.107 |
| Single projected decal | 281 / 281 | 0.282 / 0.350 | 5.421 / 5.729 |
| Lion plus decal | 1,040 / 1,038 | 0.465 / 0.567 | 11.264 / 11.876 |

The two-owner path remains expensive. Its GPU P95 in the rejected binary was 11.984 ms. Selection CPU peaks reached 22.668 ms on the shared path and 19.309 ms on the single decal. Visits differ in pose, duration and edit mix. No speedup or new performance qualification is claimed. The selection workspace, shader, renderer, memory accounting, refusal and retry logic were carried forward unchanged. The prior forced-pressure observation remains historical.

The [Selection Outline Recovery review](SELECTION_OUTLINE_RECOVERY_OWNER_REVIEW.md) and [Stability review](RENDERING_STABILITY_AND_VISIBILITY_OWNER_REVIEW.md) retain all earlier results, quality differences, exceptions, budgets and thresholds. Five of eight strict Recovery windows passed there. Moving Frontage P99, parked Terrace P99 and moving Terrace P95/P99 remain misses. No submission campaign was repeated. The [scoped Owner decision](#owner-decision) leaves all Phase 43 gates in force.
