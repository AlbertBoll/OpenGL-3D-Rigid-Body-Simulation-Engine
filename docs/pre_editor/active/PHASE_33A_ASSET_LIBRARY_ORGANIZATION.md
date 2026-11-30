# Phase 33A — Asset library organization

Read alongside the consolidated Owner acceptance and asset expansion prompt. The following logical taxonomy is authoritative for the asset expansion. Reuse the existing Project Assets and Installed Collections mechanisms. Resolve physical paths from the existing project format rather than introducing a new asset database. Preserve the existing Editor dock layout, resource cache, thumbnail rendering, and default empty Sandbox.

## Public StarterAssetLibrary

```text
StarterAssetLibrary/
├── Assets/
│   ├── Models/
│   │   ├── Architecture/
│   │   ├── Props/
│   │   ├── Nature/
│   │   ├── Furniture/
│   │   └── Industrial/
│   ├── Materials/PBR/
│   │   ├── Metal/
│   │   ├── Wood/
│   │   ├── Stone/
│   │   ├── Brick/
│   │   ├── Ground/
│   │   ├── Concrete/
│   │   ├── Fabric/
│   │   ├── Leather/
│   │   ├── Plastic/
│   │   ├── Ceramic/
│   │   └── Emissive/
│   ├── Textures/
│   └── Scenes/Examples/
│       ├── MedievalVillage/
│       ├── IndustrialWarehouse/
│       └── MaterialGallery/
├── Licenses/
└── AssetManifest.json
```

Install the public shared collection once where existing mechanisms permit. Do not copy the complete collection into every project or eagerly load every model. Verify actual per-asset permissions before distribution.

## Local PokemonBattleSandbox

```text
C:/dev/GEngine-LocalProjects/PokemonBattleSandbox/
├── Assets/
│   ├── Models/
│   │   ├── Charizard/
│   │   ├── Pikachu/
│   │   ├── Lucario/
│   │   ├── Dragonite/
│   │   ├── Garchomp/
│   │   ├── Greninja/
│   │   ├── Blaziken/
│   │   ├── Gengar/
│   │   ├── Mewtwo/
│   │   ├── Gyarados/
│   │   ├── Rayquaza/
│   │   └── Eevee/
│   ├── Materials/
│   ├── Textures/
│   └── Scenes/
│       ├── PokemonGallery/
│       ├── BattleArena/
│       └── CharacterLighting/
├── SourceAssets/
│   ├── OriginalModels/
│   ├── Skeletons/
│   ├── Animations/
│   └── OriginalTextures/
├── Licenses/
└── AssetManifest.json
```

Use lawfully obtained assets only. Keep restricted assets and source data outside the tracked engine repository and public packages. SourceAssets is not a runtime content root. Preserve original skeletal data; use separate static display variants for the existing importer. Do not create empty catalog entries for unavailable assets.

## Ownership and delivery

Engine Assets are built-in; Shared Asset Library is installed once and resolved on demand where supported; Project Assets are independently owned. Preserve stable asset identities, relative references, shared dependencies, and existing caches. Report actual category counts, paths, directory tree, real thumbnails, license provenance, storage footprint and representative actual Release screenshots. Do not start Phase 33B or change accepted attenuation defaults.

## Controlling layout clarification — bottom dock only

The Owner explicitly clarifies that the current Content Browser is at the bottom of the main Editor workspace. This clarification supersedes every conflicting aspect of the earlier PNG 61–63 full-window layouts. The accepted `EDITOR_UX_DESIGN_CONTRACT.md` and actual accepted Editor are authoritative for docking, typography, control behavior and supported features.

- Preserve Hierarchy at upper left, Properties at lower left, Viewport in the center, World Settings on the right, and Content Browser, Performance Profiler and Diagnostics in the existing bottom dock.
- Content Browser is the initially active bottom tab on workspace startup. Preserve ordinary tab switching, saved docking positions, panel resizing and user-defined arrangements. Do not force focus every frame.
- Keep asset folder navigation, breadcrumbs, search/filter/sort, thumbnail sizing and previews inside the existing Content Browser. Reuse the existing Project Assets and Installed Collections mechanisms. Keep browsing responsive at the existing available dock width and height; scroll rather than creating permanent additional panels.
- Inspect or edit selected assets through existing Properties workflows. Do not add a fullscreen asset browser, new permanent Asset Inspector, duplicate asset panels, new window system or docking topology.
- The asset expansion does not authorize changes to the accepted menu, toolbar, simulation transport, viewport snapping, selection, undo/redo or light attenuation defaults. Example scenes may contain authored entities; new Sandbox must remain empty.
- The local PokemonBattleSandbox is a separate project, not an installed public collection. Show only actual admitted runtime assets. Keep SourceAssets and other non-runtime files outside normal Content Browser enumeration. The planned character folder names in the reference are not an instruction to create empty or fake assets.
- The only intended UI changes are necessary internal Content Browser integration for real acquired assets and category navigation, using existing layout and providers. Do not treat the images as a new UI redesign campaign.

## PNG references 61–64 (revised)

- 61: Public model browsing within the bottom Content Browser of the existing workspace.
- 62: PBR materials in the bottom Content Browser; reuse the lower-left Properties panel.
- 63: Local character library, folder-only concept; no character mesh renders or proof of acquisition.
- 64: Original resource ownership and sharing diagram, retained unchanged. It is not a docking reference.

These are illustrative UI references, not actual Editor screenshots or implementation evidence. The three revised images are crops of generated concept boards at their native resolution. Model/material thumbnails, names, fields, numerical values, scene appearance, icon placement and toolbar controls are illustrative only. The written contract overrides visual discrepancies and unsupported features. Do not reuse the artwork as imported models, textures, thumbnails or public promotional material. Use actual admitted models and material previews from the engine. Verify the actual Release package and report screenshots of the existing workspace with its bottom Content Browser. The older full-window versions of 61–63 are superseded; retain all other historical records and UI_REFERENCE 00–60.

### Editing starter materials in a project

Double-click a starter material to inspect its actual surface and bindings. Use **Save As** in the Material Editor to make an editable project copy. The existing collection installer resolves its portable dependencies. Assign the copy to a primitive in Properties or to a model draw through **Edit instance materials**. In the Model Editor, **Edit Material** opens the referenced asset, **Make unique** stages a project material copy, and **Reset override** restores the current model default. **Save model** publishes default remaps on an editable project model. The bottom Content Browser can show the draft’s referenced textures or the saved materials using a texture. [Material Editor workflow](../EDITOR_UX_DESIGN_CONTRACT.md#material-editing-and-model-assignments)

The Model Editor's **Materials** page groups bindings by effective material and can also show them by source node. Expand a group to inspect its draws before applying a shared assignment. **Dependencies** shows the imported package, effective materials and their bound textures. Material and Model previews have independent studio settings. Select a scene instance's **Open Collision Editor** to inspect or fit its collider. [Model workspace and editing ownership](../EDITOR_UX_DESIGN_CONTRACT.md#model-inspection-and-material-remapping)
