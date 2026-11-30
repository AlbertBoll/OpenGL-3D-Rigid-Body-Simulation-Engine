# PRE_EDITOR PHASE 33A — TARGETED LAYER, SHADOW AND LIGHT REMEDIATION

Use Max reasoning effort. Proceed autonomously within this bounded scope.

## 1. Authority and baseline

This specification consolidates and supersedes the previously unexecuted Layer UX Remediation, Shadow and Light Quality Remediation, Visual Target and Product Quality Contract, and Spot Light Inspector addendum. Do not execute those prompts separately. This is a targeted follow-up to the delivered Phase 33A AuthoringInspector package, not a rerun of the original Phase 33A authoring campaign and not Phase 33B.

Owner findings from manual review:

1. Collision Filtering / Collision Mask layer choices remain difficult to read.
2. World Settings > Rendering > Visibility Layers exposes implementation-oriented choices.
3. Shadows > Quality offers Low, Medium, High and Custom; Custom requires manually typing a resolution.
4. Four editable Advanced Cascades split fields are not user-oriented.
5. Both Directional and Spot Lights expose separate Apply Light Direction and Apply Light controls.
6. Directional and Point Light shadow quality differs substantially; the actual cause and precise visual defect are not yet established.

Baseline package reported in the latest Owner quality handoff:

`bin/Release/GEngineEditor-Phase33A-AuthoringInspector-x64/application/GEngineEditor.exe`

Reported executable SHA-256: `aba4cfc7986c7687983d179530eb8d48155e6a764d925ebaf1522ab08cab1f09`.

Read the corresponding latest Owner review, relevant sections of `docs/pre_editor/EDITOR_UX_DESIGN_CONTRACT.md`, existing authoring code, and the relevant new PNGs in `docs/pre_editor/UI_REFERENCE/`. Preserve the earlier Phase 33A specification and approved behavior; change only the affected surfaces. Verify current repository/package identity rather than assuming it.

## 2. Collision and visibility layers — shared product-oriented controls (PNG 42–44)

- In Rigid Body > Collision Filtering, label membership **Belongs To** and allowed categories **Collides With**. Explain that both bodies must permit a pair under the existing bilateral filtering and backend rules. Do not imply that a category selection guarantees physical contact.
- Replace implementation-oriented rows with compact named multi-select pickers, clear summaries, searchable checkbox rows, Everything, Nothing and mixed/tri-state editing. Render named layers first; collapse unnamed layers by default, but show how many unnamed slots exist and how many are enabled (or mixed where appropriate). Search and expansion must retain access to every bit, using recognizable stable fallback labels when necessary.
- Everything means all 32 bits; Nothing means no bits. Summaries must reflect the whole mask, including enabled unnamed bits. Use names for small sets, concise counts for larger sets, a truthful Everything except ... summary when applicable, and Mixed where values differ. Do not display bit indices, raw hexadecimal masks or implementation identifiers in ordinary authoring controls. Keep technical details in collapsed read-only diagnostics.
- In World Settings > Rendering, present **Visibility** as the object categories visible in the scene view. Reuse the same picker for renderer membership and other existing applicable consumers, while distinguishing view filters from membership. Never change object membership just by editing a view filter.
- Refine the existing two project-level layer dictionaries into one discoverable shared management surface with independent Collision Layers and Visibility Layers tabs. Provide naming and renaming of existing slots, access to unnamed slots, validated persistence and clear guidance. Reuse existing infrastructure; no new Project Settings architecture or collision matrix required. Do not introduce a 33rd bit or treat an unnamed slot as necessarily unused. Follow existing name validation and safe atomic persistence.
- Preserve stable 32-bit identities, legacy masks and values, project compatibility, separate namespaces, multi-layer membership, bilateral collision filtering, visibility intersection, history and mixed-property transaction semantics. A named-bit edit must not touch unrelated bits. Layer renaming must not modify assignments or filtering. Do not seed or rename existing slots from illustrative reference names.

## 3. Shadow quality selector (PNG 45)

- Preserve the existing Low, Medium, High and Custom profiles, including accepted High 4096 behavior. Replace unrestricted Custom Resolution input with a dropdown of genuinely admitted resolutions. Determine supported choices from the existing provider, resource admission and hardware constraints; reference values are illustrative. Preserve legacy valid nonstandard settings without silent rounding or migration; explain unavailable settings using existing failure policy.
- Audit actual quality-profile bindings for Directional, Point and Spot Lights. Clearly distinguish requested quality/resolution from effective allocations. Report actual per-cascade, per-face or per-map semantics where applicable. Do not imply equal effective resolution across light types or display fictitious readbacks. Collapse detailed runtime information; show compact understandable summaries. Preserve transactional resource replacement and last valid state on failure.
- Do not invent new presets, change accepted defaults, or redesign the renderer merely to expose a control.

## 4. Visual Cascade Distribution (PNG 46)

- Replace four implementation-oriented split rows with a user-oriented visualization of the existing five directional shadow regions. Show distance coverage, clearly identified boundaries, understandable labels, units and graphical distribution feedback. Provide direct boundary adjustment where safely practical and a precise numeric editing alternative; both operate on the same draft. Reset to Default and one validated Apply remain available.
- Preserve the actual four ordered reference distances, the existing numeric limits, camera adaptation, and fifth effective end at active camera far clip. Show reference and effective results distinctly, including any active-camera adaptation. A logarithmic visualization is acceptable if clearly labeled and mapped correctly. Use the actual reference range/clip semantics rather than assuming the example zero or 1000 m endpoints. Do not mislabel the fourth split or final far clip as an independently supported shadow distance. Invalid ordering must not publish a partial state.
- Do not introduce an automatic split/distribution algorithm, new unsupported quality presets, or a new shadow technique for this UI correction. If graphical direct adjustment is not safely supported, explain and retain a useful graphical preview with precise controls.

## 5. Unified Light Inspector (PNG 47A–47C)

- Correct the separate Apply Light Direction and Apply Light controls for **both Directional and Spot Lights**. Apply a shared user-oriented property-editing model to Directional, Point and Spot Lights. Show only applicable supported properties. Remove the duplicated direction-specific and general Apply actions; use existing committed field editing and Undo/Redo for ordinary safe changes, with live preview where supported. Keep one unified explicit Apply only for genuinely coordinated validation/resource changes.
- Audit actual direction, entity Transform rotation, light Gizmo and runtime publication ownership. Edit the existing authoritative source; if direction is derived from Transform, do not add a competing independently editable direction. Keep the actual light/shadow direction and viewport visualization consistent with the accepted Transform semantics.
- Directional: direction, color, intensity, shadow controls and other applicable fields. Point: position through Transform, range, color, intensity, shadow controls and other applicable fields; no directional vector. Spot: applicable direction, range, inner and outer cone controls, color, intensity and shadow controls. Use source-defined units and cone conventions. Validate coupled cone parameters atomically when required and synchronize lighting, shadow projection and the viewport cone.
- Preserve mixed editing, per-field changes, atomic multi-entity operations, invalid-input rejection, existing contributing-light limits, serialization, Undo/Redo and simulation restrictions. Escape cancels an uncommitted preview. One committed gesture/property operation creates one history entry. Do not implement three incompatible transaction systems or weaken accepted safety behavior.

## 6. Shadow quality root-cause audit (PNG 48–49)

Owner reports a substantial Directional versus Point shadow quality difference; do not assume its exact cause or which technical change will fix it. Inspect the actual existing implementation and establish a reproducible baseline before modification.

- Use a single representative disposable Release Editor scene: plane, box, sphere, cylinder and optionally a small farther blocker. Keep geometry, materials, camera, quality profile and relevant display settings fixed; compare Directional, Point and Spot independently with sensible type-specific poses/ranges/intensities and one contributing light at a time. Capture real comparable screenshots and inspect brief ordinary camera motion. The synthetic PNGs describe desired visual qualities and defect types, not target pixel values, screenshots or engine measurements.
- Trace requested/effective resolutions, provider bindings and actual GPU resources, depth encoding/comparison and precision, sampling/filtering, depth/normal/slope bias, projection near/far and light range, and cubemap faces/seams where applicable. Inspect excessive edge aliasing, acne, peter-panning, contact quality, temporal instability and seams. Record what is observed, what source/runtime evidence supports the cause, and what remains unknown.
- Prefer localized corrections within the existing shadow architecture. Prioritize visually plausible, stable shadows and high runtime performance, not identical shadow appearance across light types or a universally higher resolution. Use the existing Performance Profiler for an ordinary representative before/after observation of affected GPU cost; do not perform a new formal qualification campaign or invent benchmark results. Compare actual output, not only parameter readback or a successful build.
- Preserve accepted Directional shadow behavior and existing defaults unless a demonstrated localized bug requires correction. Do not introduce VSM, PCSS, ray-traced shadows, major CSM redesign, HDR/IBL or unrelated later-phase features. If the root cause requires substantial architecture/algorithm expansion, document the evidence, limitation and appropriate later rendering scope; do not silently expand the current phase or claim the visual concern has been resolved.

## 7. Visual contract and context management

Use the existing Inter typography, persistent UI scale, dark shared Editor widgets, restrained menu/docking styles, responsive Inspector layout and existing transactions. New references supersede conflicting presentation details in earlier PNGs only for the affected surfaces. Numeric values, names, controls and light poses in mockups are illustrative; the Owner's requirements, source semantics and supported runtime capabilities are authoritative. Do not create placeholder/fake operational controls.

Use one coordinating Agent and focused sequential batches (adjust order for actual dependencies):

- A: shared layer picker, summaries and management (Sections 2; PNG 42–44).
- B: shadow selector/distribution and light Inspector (Sections 3–5; PNG 45–47C).
- C: actual shadow root-cause comparison and localized fixes (Section 6; PNG 48–49). Establish baseline before changing affected shadow code; an early baseline audit is allowed.
- D: integration, relevant design-contract updates, minimal validation, Release packaging and handoff.

Read only the relevant source, existing review evidence and PNGs for the active batch. Inspect real current UI against each reference; capture actual changed surfaces and compare material discrepancies within scope. Maintain a concise persistent existing progress record with completed/pending items, key decisions, affected files, evidence and next step. After context compaction or restart, recover from this specification and the progress record rather than loading all old conversations or rerunning completed batches. No overlapping parallel modifications or routine Owner round-trips.

## 8. Focused validation and delivery

Use existing tests and ordinary actual Release Editor interactions. Verify representative layer selection including unnamed and mixed bits, renaming independence, Save/Open, and unrelated-property preservation; supported resolution choices and resource failure behavior; valid/invalid cascade edits and actual effective coverage; Directional/Point/Spot updates, Spot cone validity and Gizmo synchronization, Undo/Redo and applicable multi-edit; and the actual comparable shadow images and observed GPU cost. Preserve previous accepted functionality, first-character numeric input correctness, existing authoring transactions, Jolt-first Physics, accepted simulation behavior and current phase governance. Use minimal necessary builds and regression tests; do not reopen completed Physics qualification, repeat the entire Phase 33A campaign, introduce elaborate UI/visual test frameworks or new monitoring infrastructure.

Update relevant sections of `docs/pre_editor/EDITOR_UX_DESIGN_CONTRACT.md` and the existing review/progress documentation. Preserve previous candidates, actual evidence and packages. Deliver a new independently deployable Release x64 Editor with its required assets/licenses, exact executable path and package identity. Capture actual screenshots of corrected Layer, Shadow and all three Light Inspector surfaces plus actual Directional/Point/Spot comparison results. Clearly report each Owner finding, implementation outcome, validation evidence, diagnosed shadow causes, remaining limitations and deferred items. Ensure owned validation processes exit cleanly.

Final visual and interaction acceptance belongs to the Owner. Stop at `READY_FOR_OWNER_QUALITY_REVIEW` only when the new review package is ready; explicitly mark unresolved items instead of presenting them as passed. If delivery is blocked, report the blocker accurately. Do not approve, seal or publish Phase 33 or begin Phase 33B. Formal performance qualification remains suspended.
