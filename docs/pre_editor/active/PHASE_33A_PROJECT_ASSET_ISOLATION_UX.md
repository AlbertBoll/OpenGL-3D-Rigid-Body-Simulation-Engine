# PRE_EDITOR Phase 33A — Project Asset Isolation UX (101–104)

**Owner requirement:** project-owned assets must be isolated from engine-provided content. This is a controlling supplement to `PHASE_33A_USER_ASSET_IMPORT_UX.md` and UI_REFERENCE 91–100; preserve the existing functionality and visual contract. The Owner provisionally passed the PokemonFPS manual review. Preserve those fixes; resume the import campaign rather than repeating the completed FPS investigation. Formal performance qualification remains suspended.

## 1. Ownership and resolution

Audit and reuse the existing project, descriptor, URI, registry and resource-cache contracts. Do not build a second asset architecture solely for this request.

- **Project Assets**: writable assets owned by the active project. Import and creation target validated project-relative folders. Other projects are not implicitly discoverable or writable. Asset identity must be qualified by project identity, and paths must be normalized and confined to their authorized roots. Reject ambiguous, escaping and unresolved references with actionable errors. Preserve existing descriptor compatibility and native project portability.
- **Engine Content**: immutable engine-provided assets and built-ins; available to compatible projects through existing supported references. A scene can use a built-in without modifying it. Expose read-only ownership clearly, including when inspected in Model or Material Editor.
- **Installed Collections**: separately browsable shared read-only library content from the existing installed catalogues. Reuse existing library locators and dependency metadata. Do not move all library content into a new project's Assets or load its geometry/textures eagerly. No other project's private assets are an installed collection by default.
- Keep authoring identity, editable state, document history, pending jobs and thumbnail namespaces separate. Reuse compatible immutable runtime data by existing content identity/revision/import semantics and safe resource lifetime. Do not share mutable descriptor state merely because filenames or project-relative paths match.
- Keep private Pokémon sources, descriptors and screenshots out of public packages, Git, engine content and unrelated projects. Do not import or publish additional copyrighted character assets in this campaign.

## 2. UI-101 — Content Browser: isolated asset sources

Keep the accepted Scene Editor topology: upper-left Hierarchy, lower-left Properties, center Viewport, right World Settings and bottom Content Browser / Performance Profiler / Diagnostics. Preserve saved docking and the Content Browser's default selection. Match the 77–100 theme and reuse widgets.

In the Content Browser tree, expose three visibly distinct roots: Project Assets, Engine Content, Installed Collections. On an initial project view select Project Assets; the shared roots are collapsed. Expand only supported categories and use actual catalog names. Restore legitimate saved view state without mixing projects. Show current project/path and scope in the breadcrumb, search field and cards. Search the active scope by default; searching other sources requires an explicit scope change. A new empty project shows a real empty state and import action, not copies of installed assets. In a writable folder show the Add and Import entry points, OS file-drop area when supported, and compact import-job status. Route external file imports to the active project's selected writable destination. A shared-root view must not write into that root: disable Add/Import there or explicitly redirect to a user-confirmed project destination. Never silently import into shared content.

## 3. UI-102 — Read-only shared content

Show visible lock/read-only indicators and owner/source path in shared asset details. Preserve selection and the scene's Properties context; inspecting a shared asset is not a scene mutation. Provide supported inspection, scene-reference/placement and Copy to Project or Make Editable Project Copy actions. Disable rename, deletion, direct material/texture writes and direct replacement in the project UI. Where an existing editor can display a shared asset, keep it read-only until the user chooses an editable project copy. Never represent unavailable actions as working controls. Apply the same principles to Installed Collections. Shared content browsing remains lazy, scoped and cache-aware.

## 4. UI-103 — Copy to Project and dependency review

Use one compact review flow with source identity and ownership, preview or source summary, active project destination, proposed display name, actual required dependencies, compatible reuse decisions, conflicts, warnings and one primary commit action.

- New editable asset descriptors get independent project identities. Copy required portable source files/dependencies into the destination or reuse already-compatible project-owned assets, using verified identity and semantics. Existing stable engine references may remain where the supported ownership/portability contract permits and the review identifies them. Do not turn an external filesystem path into a hidden project dependency.
- Determine dependency closure from actual descriptors and providers, not from a fixed illustrative list. Preserve node/material/texture references, filenames/paths where needed and the original source bytes. Missing required dependencies, unresolved collisions and unsupported formats block affected publication. Never implicitly overwrite. Offer only supported conflict resolutions. If copy support is absent for a type, explain the limitation and do not expose an enabled fake operation.
- Stage and publish safely using existing authoring transactions and async preparation. Cancellation/failure leaves no partially published assets or changes to the shared source. The resulting asset opens in the existing Model/Material Editor as a project-owned editable copy.

## 5. UI-104 — Project isolation across sessions

The PNG shows two independent project sessions side by side as a comparison, NOT a requirement for simultaneous projects, new windows, new graphics contexts or multiple live registries. On normal project switching, close/retire old preview work, selections and project-specific import jobs safely, resolve the new registry and restore only valid state. Guard completion/publication with the initiating project identity/generation. Old jobs must not publish into a new project. Preserve read-only shared content availability and compatible runtime cache reuse. Projects may use the same display names and relative paths without aliasing their independent descriptors.

## 6. Minimal sufficient validation and delivery

Continue the active 91–100 import implementation from the PokemonFPS baseline. Use existing Release infrastructure and a small pair of disposable projects created via the ordinary editor UI. Import different actual textured assets; verify each project's catalogue, scoped searches, independent identities and edits, immutable shared bytes, a supported copy-to-project dependency closure, save/reopen/relocation, and switch isolation (including a controlled stale-job or cancellation check). Check same-name assets in two projects do not alias. Confirm the original private Pokémon project remains functional and isolated without publishing its content. Verify representative import and browser interactions are responsive and preserve the earlier duplicate-decode, Transform Undo invalidation, thumbnail, placement and preview corrections. Do not restart historical qualification or introduce elaborate new harnesses.

Capture actual Release screenshots corresponding to the supported reference workflows. Report observed limitations, exact executable path, preservation checks and concise evidence. Preserve scene/physics behavior, exact accepted Point/Spot attenuation and existing Model/Material/Collision workspaces. No new decoder, IBL/HDR, skeletal animation, renderer/context, project architecture rewrite or unsupported gameplay template solely for this campaign. Stop at `READY_FOR_OWNER_QUALITY_REVIEW`. Do not approve, seal or publish Phase 33 or start Phase 33B.

## Reference interpretation

101–104 are intentionally illustrative PNG mockups (including generated asset artwork and example names/statuses), not captured GEngine UI or actual import results. They supplement rather than replace 91–100. Actual data, supported controls, dependencies, paths and ownership come from the implementation; do not hardcode sample assets, status counts or labels. Use the layout principles instead of exact pixel coordinates.
