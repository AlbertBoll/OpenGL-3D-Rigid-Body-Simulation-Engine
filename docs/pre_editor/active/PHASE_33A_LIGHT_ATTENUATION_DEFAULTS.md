# PRE_EDITOR PHASE 33A — Editable light attenuation with current defaults

Use Max reasoning effort. Execute autonomously within this bounded correction. This specification supersedes the earlier user-controlled cutoff/falloff prompt, not the separate scene-placement task. Preserve already implemented light-falloff and startup-tab corrections. Do not rerun earlier campaigns.

## 1. Controlling Owner requirement — actual current parameters are the defaults

The Owner explicitly requires the **actual currently implemented Point Light and Spot Light falloff parameters and functions** to become the defaults of the new editable attenuation controls. This is mandatory, not merely a similar-looking smooth result.

Before changing code, identify the latest Owner-reviewed working implementation containing the smooth cutoff correction. Record its revision/package identity and inspect the CPU light defaults, runtime provider bindings, shader constants, formulas and all applicable material shading paths. If the working copy contains unrelated changes, preserve them. Do not use the older hard-cutoff build as the baseline. Capture representative baseline Release views before editing.

Extract and record the actual default parameter values, units, coordinate conventions and curve definitions separately for:

- Point Light distance falloff.
- Spot Light distance falloff.
- Spot Light angular falloff.

Use these exact existing values and mathematical behavior as the canonical defaults. Preserve any type-specific differences. Do not choose new values based on aesthetic preference, the PNGs, an external engine, or illustrative examples from earlier prompts. Do not add an additional fade multiplier on top of the existing fade in default mode.

If the current formula has no independent Falloff Start, exponent, or other scalar, do not invent a value and present it as an existing default. Preserve the exact current formula under a clearly named `Default (Current)` mode. Show actual applicable parameters; expose custom-only controls when the custom curve is selected. Where the existing function can be parameterized without changing its behavior, use the extracted coefficients as the editable defaults instead. The graph must depict the actual active function and distinguish base distance attenuation from an additional range-fade multiplier if those are separate.

Newly created Point and Spot lights must use the corresponding current defaults. Existing scenes without new fields must load with the same defaults and unchanged authored intensity, range, color, direction and cone values. Explicitly saved custom values must survive reopening, duplication and subsequent edits. `Reset Falloff to Default` must restore the exact respective current distance/angular default parameters and curve, without resetting unrelated light properties or the authored range/cone angles.

If the actual smooth-falloff implementation cannot be identified, state the missing baseline explicitly. Do not claim preservation or substitute guessed defaults.

## 2. User-oriented Inspector

Use the existing shared Inspector widgets, visual system, DPI handling and property transactions. Keep normal controls directly accessible rather than hidden in technical diagnostics.

Point: one existing `Range / Cutoff Distance` property, distance falloff controls and an actual curve preview. Spot: the same distance controls plus existing inner/outer cone half-angles and angular falloff controls. Do not duplicate Range or add a second competing cutoff distance. Maintain existing units and numeric bounds; support an understandable default mode and genuinely implemented custom choices such as Smooth, Linear and Quadratic where appropriate. Use validated, finite values and strictly ordered range/angle boundaries as required by the existing provider. Do not silently clamp unrelated authored fields or change intensity when editing falloff. Use coordinated transactions where dependent values need atomic validation.

Preserve live feedback where safe, mixed multi-selection, leaf-specific batch editing, Undo/Redo, Escape/cancellation, Save/Open, existing light contribution limits and Simulation restrictions. Keep Transform direction, actual illumination, shadow projection, range and cone Gizmos consistent. Do not introduce per-light shadow quality overrides as part of this task.

## 3. Rendering behavior and scope

Connect each exposed control to the actual renderer and every applicable shading path, including Standard. Preserve base distance attenuation, intensity semantics, finite range culling, existing projection and accepted angle semantics. Lighting contribution is zero at/beyond maximum range and outside the outer cone under the applicable existing boundary policy; preserve the corrected natural transition in default mode. Do not change the recently corrected Point shadow bias/filtering, Directional Light or unrelated shadow behavior. Do not add rendering passes, textures, shadow samples, volumetrics or a new lighting architecture. Prioritize visual plausibility and runtime performance.

## 4. Visual references — subordinate to actual defaults

Read UI_REFERENCE 58–60 in `docs/pre_editor/UI_REFERENCE/` for control grouping, curve presentation and the expected visual experience. These are generated design mockups and illustrative lighting diagrams, not actual GEngine captures or measured curves. All numerical examples (including 6 m, 8 m, 0.35, 2.00 and the illustrated angles), example controls and curve shapes are non-authoritative. The 179-degree example in reference 59 is NOT an admitted cone limit; use the current half-angle constraints. Reference 58's duplicate Range row and Shadow Quality row are NOT requested features; display one range and preserve current shadow capabilities. Reference 60's visible light beams are explanatory only; do not implement volumetric lighting. The actual current implementation and this specification control all defaults and semantics.

## 5. Focused verification and delivery

Use existing tests and a small number of real Release Editor interactions, not a new validation framework. Compare current baseline and new default for both lights under matched camera, geometry, materials, light settings and shadow state. Check actual default provider/shader parameter readback and representative numerical curve evaluations, then compare rendered output. Confirm no unintended default visual change. Exercise custom cutoff/falloff values, reset to default, legacy project reopening, new light creation, Save/Open, Undo/Redo, mixed edits and invalid-input rejection. Check both distance and cone transitions; distinguish light attenuation from shadows. Record the actual extracted default values and equations, the baseline identity, affected paths, and before/after evidence; do not report invented values or claim visual acceptance.

Update the relevant sections of `EDITOR_UX_DESIGN_CONTRACT.md`. Preserve the separate scene placement work and existing startup-tab behavior; do not repeat full Phase 33A qualification. Build and package one independently deployable Release x64 Editor, provide the exact executable path and actual representative screenshots, and record any remaining limitations. Keep existing formal performance qualification policy. Exit validation processes cleanly.

Stop at `READY_FOR_OWNER_QUALITY_REVIEW`. Final visual and interaction acceptance remains the Owner's responsibility. Do not approve, seal, publish Phase 33 or begin Phase 33B.
