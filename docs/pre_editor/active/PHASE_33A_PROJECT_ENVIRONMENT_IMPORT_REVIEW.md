# Phase 33A project environment import

**READY_FOR_OWNER_QUALITY_REVIEW** · Release x64

[Launch the packaged GEngineEditor](../../../bin/Release/ProjectEnvironment-x64/application/GEngineEditor.exe) · [Build and package identity](../../../logs/pre_editor/phase-33/environment-import-01/package.json) · [Environment UX contract](../EDITOR_UX_DESIGN_CONTRACT.md#project-environments)

Executable SHA-256 `746d55275bb921bbcf7534cc598a6a7fe91940c8f8d50f251e3024e7782b1dc8`.

## Owner inspection

1. Open [Harbor Gallery](<../../../runtime/tmp/phase33/env-review/Relocated/Harbor Gallery/Harbor Gallery.geproject>). Choose **Project Assets → Environments** and double-click **Courtyard Terrace**. Drag to look around and click a face to inspect its orientation. World Settings shows the saved daytime sky at 35°.
2. Open the Signal model or its Marigold material. Under **Preview Settings → Background → Skybox**, choose **Courtyard Terrace** and change its rotation. Return to the Scene Editor to compare the authored background.
3. To import your own sky, select **Import → Import Environment** in a writable project folder. Assign six faces, choose **Validate and preview**, inspect the sky, confirm the mapping and choose **Import environment**. Import creates the asset. Dragging the card into the scene or choosing it in World Settings assigns the background.

## Actual Release screenshots

| Reference | Packaged Editor |
| --- | --- |
| 105 · Project Assets | [Import menu](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/105-workspace-final.png) · [Published card and ownership](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/105-final-library.png) |
| 106 · Six-face import | [Live preview before confirmation, with PNG and JPEG sources](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/106-final-mixed.png) |
| 107 · Alternative layouts | [Selected −Z face, orientation help and offline conversion guidance](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/107-final-layout-support.png) |
| 108 · Published asset | [Environment inspector, face strip and project-relative reference](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/108-final-inspector.png) |
| 109 · Scene assignment | [Reopened daytime scene and saved rotation](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/109-final-relocated.png) · [Nighttime sky after a viewport drop](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/109-final-night-drop.png) |
| 110 · Workspace previews | [Model Editor at 160.1°](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/110-final-model-settings.png) · [Material Editor at −18.6°](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/110-final-material-settings.png) · [Return to the scene at 35°](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/109-final-return.png) |

## Verification

- The Release Editor imported two external 512 × 512 cubemaps through the native file picker. Both sets of six published face files matched their respective sources by SHA-256. The daytime import used six PNGs. The night import used five PNGs and one upright JPEG with EXIF metadata. The project retained the source bytes, dimensions and filenames. The fixtures use Greg Zaal’s CC0 Courtyard and Courtyard Night. [Isolation and source hashes](../../../logs/pre_editor/phase-33/environment-import-01/isolation-final.json) · [Packaged attribution](<../../../bin/Release/ProjectEnvironment-x64/licenses/Poly Haven.json>)
- An invalid face identified the failing axis. The reviewer could replace it and inspect the corrected mapping before publication. Repeated content required separate confirmation. An occupied destination was rejected. Explicit cancellation and switching projects each removed the unpublished group. Import left the authored scene unchanged. [Invalid face](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/invalid-face.png) · [Repeated face](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/repeat-and-cancel.png) · [Occupied destination](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/occupied-destination.png) · [Cancel](../../../logs/pre_editor/phase-33/environment-import-01/cancel.json) · [Switch](../../../logs/pre_editor/phase-33/environment-import-01/switch.json) · [Publication](../../../logs/pre_editor/phase-33/environment-import-01/published.json)
- Harbor Gallery reopened from a different directory with its external import folder offline. The two projects own different asset IDs at the same relative path. In Night Studio, Undo restored the empty scene after an environment drop. Redo restored the night sky and Save persisted the assignment. Both final Editor sessions closed normally. [Night Studio](<../../../runtime/tmp/phase33/env-review/Projects/Night Studio/Night Studio.geproject>) · [Undo](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/final-history-undo.png) · [Redo and Save](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/final-history-redo.png)
- The Model and Material Editors used the project cubemap with independent rotations and retained the existing preview lighting. Across two idle observations more than one second apart, the Model redraw counter held at 33 and Material at 6. Their last CPU submissions were 0.85 ms and 0.66 ms respectively. These are the workspaces’ own readings for this fixture. [Model first](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/110-final-model-idle-a.png) · [Model second](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/110-final-model-idle-b.png) · [Material first](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/110-final-material-idle-a.png) · [Material second](../../../logs/pre_editor/phase-33/environment-import-01/release-ui/110-final-material-idle-b.png)
- Two defects found during review were corrected before packaging. The image header probe now uses the decoder’s request allocator. Preview image retirement waits until ImGui has consumed the last draw list. The delivered executable completed import, inspector closure, scene assignment and workspace switching. [Header probe finding](../../../logs/pre_editor/phase-33/environment-import-01/candidate-171-failure.json) · [Preview lifetime finding](../../../logs/pre_editor/phase-33/environment-import-01/candidate-173-review.json)

## Input and runtime limits

The version-1 `.geenvironment` descriptor identifies the project asset and records six project-relative dependencies with byte revisions. Source preparation uses the existing worker and staging transaction. The graphics owner uploads at most one face or 4 MiB of complete rows per frame. Scene, Model and Material can share the resident cubemap. The 192-pixel face thumbnails are separate from the full-resolution background.

Supply six equal, square, upright 8-bit sRGB PNG or JPEG images in **+X, −X, +Y, −Y, +Z, −Z** order. Side faces use +Y up. The +Y face uses −Z up and the −Y face uses +Z up. Convert embedded ICC profiles or rotated EXIF images to upright plain sRGB before import. Source alpha is retained in the project files. The background displays RGB.

The decoded cubemap limit is 32 MiB, within a 64 MiB preparation budget and the active GPU face-size limit. Six 1,024² RGBA faces occupy 24 MiB and fit the cubemap limit. Six 2,048² faces occupy 96 MiB and exceed it. The shared resident cache admits up to 16 project cubemaps within 128 MiB. Over-budget images retain their original resolution and produce an error.

Cross-layout and panorama images require offline conversion to the documented six faces. The current provider handles LDR backgrounds only. HDR processing and image-based lighting remain deferred. Preview settings last for the project session. Formal performance qualification remains suspended for Owner review.

