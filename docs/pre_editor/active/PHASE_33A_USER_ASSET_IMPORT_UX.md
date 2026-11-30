# PRE_EDITOR Phase 33A — User Project & Asset Import UX

**Owner review target:** a compact, professional user-facing import workflow, consistent with the Unified Model Editor (references 77–90). This is a proposed UX supplement to the existing Project Asset Workflow and Pokemon Performance campaign, not a new rendering or physics phase. Preserve Batch A performance diagnosis as the first priority. Audit existing UI and import providers before changing them. Reuse working features; do not restart completed batches.

## 1. Common visual and behavioral contract

- Match the existing accepted dark GEngine theme, typography, spacing, icons and selection states. Use available UI assets and shared widgets. No additional executable, graphics context, renderer, web UI or GUI framework.
- Preserve Scene Editor docking: upper-left Hierarchy, lower-left Properties, center Viewport, right World Settings, bottom Content Browser / Performance Profiler / Diagnostics. Content Browser is the default selected bottom tab. Do not reset saved docking.
- One clear primary action per state; secondary actions are subdued. Align labels, fields and section headers. Use display names before IDs and paths; reveal full paths and technical identifiers via details/tooltips. Collapse uncommon settings by default.
- Use responsive splitters, scrolling within panels, readable thumbnails, keyboard navigation, focus restoration, and no clipped buttons in the minimum supported window/DPI configurations. No giant modal for a one-file import with defaults. All wireframes are layout guidance, not literal pixel coordinates or preapproved implementation of unsupported controls.
- Native file picker and supported OS file-drop use the same import request path; explicit destination and source choice. Opening a file picker must not mutate the scene. Do not assume a file extension alone establishes compatibility.
- Do not fabricate source thumbnails, geometry statistics, material bindings, texture semantics, progress, or success states. Show unavailable/pending where appropriate. Optional preview must use existing shared Preview Studio and render only on change; if preflight preview is not safely supported, show a source summary and actual preview after publication.

## 2. UX-91 — Project Browser / New Project

```
+-----------------------------------------------------------------------+
| GEngine                                              Recent / Open    |
| [Recent] [New Project]                                                |
| +--------------------+  Create Project                                |
| | Sandbox            |  Name      [ MyAdventureGame               ]  |
| | Empty 3D workspace |  Location  [ C:/dev/GEngine-LocalProjects ][…]|
| +--------------------+  Destination: .../MyAdventureGame/             |
|                         [Cancel]                    [Create Project]  |
+-----------------------------------------------------------------------+
```
Use the actual existing Sandbox template and its verified content. Display the concrete resulting folder, name/path validation, collisions and creation errors. New project is independent of the engine repository. Do not present unavailable gameplay templates. Open/recent and create use existing project persistence.

## 3. UX-92 — Content Browser / Import entry

```
+-----------------------------------------------------------------------+
| Content Browser | Performance Profiler | Diagnostics                  |
| [+ Add] [↓ Import ▾] [Refresh]    Project / Assets / Models / Props    |
|                                            [Search] [Grid/List]       |
| Project Assets        |  [Crate]  [Wagon]  [Lamp]   [Drop files here]  |
|   Models              |                                              |
|   Materials           |  Import ▾                                    |
|   Textures            |    Import Assets…                            |
|   Environments        |    Import Model…                             |
|   Scenes              |    Import Texture…                           |
| Installed Collections |    Import Folder… (if supported)             |
|                       |    Import Environment… (if supported)        |
|                       |                                              |
|                       |  [Import jobs: 2 active]                      |
+-----------------------------------------------------------------------+
```
One prominent Import entry, generic multi-file picker plus type-specific shortcuts for actually supported types. Add contains creation actions (New Folder, Create Material, etc.). Keep installed collections visibly separate and read-only; import targets a writable project folder. OS drag-drop into the browser uses the same staging flow when available. Do not conflate external file drop with existing asset-card drag into the scene. Provide explicit folder target, file filters, search and an empty-state import action. Do not expose unsupported commands as enabled.

## 4. UX-93 — Static Model import

```
+-----------------------------------------------------------------------+
| Import Model                         Source: Wagon.glb                |
| Destination [ Assets/Models/Props                         ][Browse]    |
| +-------------------------------+  Geometry                          |
| | Actual source preview         |  Import Scale [ 1.0 ]             |
| | OR source summary / pending   |  Coordinate options (supported)    |
| |                               |  Hierarchy: preserved              |
| |                               |  Materials & Textures              |
| |                               |  Dependency handling (supported)   |
| +-------------------------------+  > Advanced                         |
| Meshes / triangles / materials: actual values when available           |
| [Review dependencies]  [Cancel]                       [Import Model]  |
+-----------------------------------------------------------------------+
```
Prefer GLB/glTF 2.0 for current static workflows; list OBJ/FBX/DAE only to the extent the current production importer actually supports their data. Distinguish static geometry from skins, animations, morphs and unsupported extensions. Expose only existing normalization/import settings (scale, supported coordinate conventions and options). Preserve source hierarchy, draw identities and material bindings. Do not invent switches for behavior not supported. Importing a supported model should resolve embedded/external textures and preserve project-relative references. Show preflight limitations, not fake previews or statistics. No implicit skeletal-to-static conversion; complex character preparation remains separate.

## 5. UX-94 — Texture import

```
+-----------------------------------------------------------------------+
| Import Texture                     Source: Rock_Normal.png            |
| Destination [ Assets/Textures/Rock                         ][Browse]   |
| +-------------------------------+  Image                              |
| | Actual image / checkerboard   |  Dimensions   2048 x 2048 (actual)   |
| | optional channel inspection   |  Semantic     [ Normal Map      v]  |
| | R G B A, where supported      |  Color space  Linear (data)         |
| +-------------------------------+  Sampling                           |
|                                   Mips / Wrap / Filter (supported)    |
|                                   > Advanced (anisotropy etc.)        |
| [Cancel]                                            [Import Texture]  |
+-----------------------------------------------------------------------+
```
Use semantic choices for actual supported base color, normal, roughness, metallic, AO, packed data and emission bindings. sRGB vs linear follows the chosen semantic and actual importer contract; make auto-detection a suggestion, never silently reinterpret an ambiguous channel. Show image size, channels and validation only when known. Preserve source resolution; do not silently rescale or change normal orientation. Use compatible decoded-image/GPU/sampler caches. Existing native texture editing remains in the supported texture property workflow; no new Texture Editor needed.

## 6. UX-95 — Materials / texture-set creation and import

```
+-----------------------------------------------------------------------+
| Create Material / Import Texture Set                                  |
| Name [ StoneWall ]             Destination [ Assets/Materials/Stone ] |
| +-----------------------------+  Material type [ Standard v ]         |
| | Actual preview if supported |  Base Color  [ image ][Browse/Clear]  |
| | or existing Material Editor |  Normal      [ image ][Browse/Clear]  |
| | preview after creation      |  Roughness   [ image ][Channel v]     |
| |                             |  Metallic    [ scalar or image ]     |
| +-----------------------------+  AO / Emission (supported)            |
| Candidate bindings must be confirmed. > Advanced                       |
| [Cancel]                                    [Create and Edit Material]|
+-----------------------------------------------------------------------+
```
Creating a native material is distinct from importing an arbitrary external material format. If texture-set workflow is feasible with existing operations, prefill candidate slots from filenames, allow correction and explicit confirmation, and use actual texture references. No claim of importing UE/Unity materials or shader graphs. Open the existing Material Editor after successful creation; do not duplicate its editing UI. For a native material asset import, validate descriptor compatibility and dependent resources rather than blindly copying JSON.

## 7. UX-96 — Environment / Skybox import

```
+-----------------------------------------------------------------------+
| Import Environment                                                   |
| Source [Supported cubemap source/face set]       [Choose files…]       |
| +-----------------------------+  Environment                          |
| | Actual sky preview or       |  Name / Destination                   |
| | validated face thumbnails   |  +X -X +Y -Y +Z -Z (if face workflow) |
| |                             |  Format / size / completeness         |
| +-----------------------------+  Background use only (current scope)  |
| [Cancel]                                      [Import Environment]    |
+-----------------------------------------------------------------------+
```
Audit current environment source providers. Only enable custom environment import if the current supported pipeline can publish it safely. Otherwise keep existing installed sky selection and clearly defer unsupported import to the environment processing milestone. Skybox background is not IBL. No HDR/EXR/equirectangular conversion, IBL baking or new renderer features in Phase 33A. Match actual face orientation and compatibility requirements, do not guess.

## 8. UX-97 — Batch / Folder import review

```
+-----------------------------------------------------------------------+
| Import Assets                                  6 selected files       |
| Destination [ Assets/Models/Props                     ][Browse]       |
| [Add Files] [Remove Selected] [Preserve folder structure if supported] |
| File               Type          Destination          Status          |
| Wagon.glb          Static Model  Models/Props         Ready           |
| Crate.glb          Static Model  Models/Props         Ready           |
| Stone_Base.png     Texture       Textures/Stone        Review semantic |
| Character.fbx      Model         Models/Characters     Review support  |
| ...                                                                  |
| Selected row details / per-file errors; no global fake progress       |
| [Cancel]                                  [Import Ready Assets]       |
+-----------------------------------------------------------------------+
```
Resolve duplicate inputs, model sidecars and shared dependencies, and do not accidentally import a sidecar twice. Scope folder scans to selected paths; no automatic full-drive scans. Each independent asset/dependency group is a transaction. Clearly state whether the operation will import ready items or requires all items ready. Do not publish half a model with missing required dependencies. Expose only supported formats and import settings; reject/skip explicitly with reason.

## 9. UX-98 — Dependencies, conflicts, and validation

```
+-----------------------------------------------------------------------+
| Review Import                                                         |
| [Dependencies] [Conflicts] [Warnings]                                  |
| Dependency           Source            Proposed action       Status  |
| Wagon_BaseColor.png   embedded          Reuse compatible      Ready   |
| Wagon_Normal.png     external          Copy into project     Ready   |
| Wood.gematerial      existing          Choose resolution     Review  |
| Required texture     missing           Locate / cancel       Blocked |
| Selected conflict: [Reuse compatible] [Keep both / Rename] [Skip]     |
| [Back]                                  [Confirm Import]             |
+-----------------------------------------------------------------------+
```
Reuse only compatible identities/revisions/semantics; filenames alone are insufficient. Preserve stable asset IDs and installed immutability. Offer replacement only where existing guarded replace/reimport semantics exist, with clear affected references and confirmation. Missing required dependencies block their asset group; preserve all existing data on failure. No escaping paths, junction escapes, silent overwrites or cross-project hidden references. Use existing portable project asset rules.

## 10. UX-99 — Asynchronous import jobs

```
+-----------------------------------------------------------------------+
| Content Browser                                                       |
| ... assets remain usable ...                                          |
| Import Jobs                                     [Collapse]            |
| Wagon.glb      Preparing geometry and textures…    [Cancel]           |
| Crate.glb      Publishing resources…                                  |
| Stone.png      Completed                          [Show in Browser]   |
| Failed items: 1                                  [View details]      |
+-----------------------------------------------------------------------+
```
Use a compact, collapsible job surface integrated with existing Content Browser/Diagnostics rather than a persistent modal that freezes authoring. Stages: queued, preparing, validating, publishing, completed, failed, cancelled as actually applicable. Only show measured percentages; use indeterminate activity for indivisible work. Cancel only when safe, and clean up unpublished temporary data. Maintain bounded queue, decoded image and upload budgets; avoid repeated parse, decode, upload, cache invalidation and thumbnail regeneration. No additional worker or profiler framework unless genuinely required by existing architecture. Do not reduce resource quality to conceal FPS issues.

## 11. UX-100 — Import result / next actions

```
+-----------------------------------------------------------------------+
| Import Results                           3 succeeded / 1 failed       |
| [thumbnail] Wagon     Model       Assets/Models/Props                 |
| [thumbnail] Stone     Texture     Assets/Textures/Stone               |
| [thumbnail] Wood      Material    Assets/Materials/Props              |
| Character.fbx         Failed      Unsupported skin data [Details]     |
| [Retry failed] [Show imported assets] [Open selected asset] [Done]     |
+-----------------------------------------------------------------------+
```
Show actual native descriptors and real generated thumbnails when ready; placeholders while pending. Navigate directly to Content Browser folder, Model Editor or Material Editor as appropriate. Failed items carry actionable typed messages; retry must not duplicate successful work. Keep existing scene unchanged unless the user explicitly places assets. Preserve source originals and relative dependencies. For supported reload/replace source, use existing asset operations rather than a second pipeline.

## 12. Acceptance and delivery

- First complete the existing Pokemon FPS diagnostic batch with matched settings, continuous frame-time evidence and demonstrated root-cause corrections. Keep formal performance qualification suspended. Do not lower resolution, MSAA, texture or shadow quality to hide a regression.
- Audit current New/Open/Recent, import, texture, material and environment UI first; implement only missing behavior in the existing authorized scope. If an optional format or action lacks a real provider, visibly defer it and state the limitation. Do not create fake controls or add a new asset format pipeline solely to match a wireframe.
- Use one clean disposable project created from the actual ordinary UI. Import a real external textured model and texture, inspect dependencies, create/edit material, place two instances, save, relocate and reopen independently. Include a targeted batch/conflict/missing-dependency failure test where implemented. Reuse existing checks and perform minimal sufficient build/persistence tests. Owner performs visual and interaction acceptance.
- Deliver actual Release x64 screenshots of implemented UX views (not mockups), exact executable path, concise report of supported formats/options and remaining limitations, and before/after FPS evidence. Keep source ownership, existing 77–90 workspaces, accepted attenuation defaults, Jolt-first physics, private Pokemon restrictions and all prior performance fixes intact. Stop at READY_FOR_OWNER_QUALITY_REVIEW. Do not approve/seal/publish Phase 33 or begin Phase 33B.

The companion UI_REFERENCE 91–100 PNGs are illustrative layout references accompanying these text wireframes, not actual GEngine screenshots. The written contract controls functional scope. Use the visual intent as the implementation reference; do not treat example filenames, dimensions, counts, progress or generated art as measured values. Where a provider is not supported, disable or omit its action and document the limitation.

## Reviewing unpublished imports

Use **Import** in the project's Content Browser. Choose a model, texture, PBR set or folder. **Prepare Preview** captures the sources in private project staging. Orbit a model, inspect its bounds, view a texture channel, or check the material sphere before publishing. Model scale and axis changes require another preparation. A PBR filename supplies a suggestion. Confirm each material set after checking its maps and packed channels.

Folder review lists source folders, dependency files and actionable failures. Publish ready groups independently. To resolve a destination conflict, change the proposed name or folder, or skip the group. Cancelling discards the unpublished draft. In **Jobs**, use the recovery action for a verified abandoned import. An unrecognized staging directory requires manual inspection.

The delivered workflow, supported inputs and Release captures are recorded in the [final import review](PHASE_33A_FINAL_ASSET_IMPORT_REVIEW.md).
