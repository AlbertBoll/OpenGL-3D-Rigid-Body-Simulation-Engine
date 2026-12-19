# Lighting Quality in the Editor

[Owner review](../STATIC_LIGHTING_VISIBILITY_OWNER_REVIEW.md) · [Field construction](SAMPLING.md) · [Details and masks](DETAILS.md) · [Resource measurements](COSTS.md)

The [World Settings control](../../../GEngineEditor/src/ProjectEditorHost.cpp) lives in **Rendering → Quality**, under Quality Profile. It selects an indirect lighting representation independently of shadows, sample count, anisotropy, resolution, exposure and camera. Changing the profile does not select a different bake. The control uses the ordinary property row, two-item combo and document history. There is no automatic choice by project, view, adapter name or frame rate.

| Choice | Data and behavior |
| --- | --- |
| **Standard** | Existing projects open here. Saving this choice omits both new fields. Existing directional maps, probes and unbaked scenes can use the original receiver programs. The approved point projection is unchanged. |
| **High Fidelity** | Requires a compatible static map and verified project-local companion. Uses the closer point projection where warranted, explicit sample addresses for mapped surfaces and an optional separate receiver for verified masked draws. Costs include extra storage, validation and shading. |

## Compatibility boundary

The [scene format](../../../GEngine/src/Project/SceneDocument.cpp) adds `view.lightingQuality` with the literal `High Fidelity` and `view.lightingSha256` with a lowercase 64-digit hexadecimal digest. An absent choice is Standard. Unknown values, a digest attached to Standard, and an unpinned High Fidelity selection are invalid. The [view type](../../../GEngine/include/GEngine/Project/SceneDocument.h) derives the companion name by replacing the project-local lightmap’s `.gelm` suffix with `.gehf`. Selecting High Fidelity explicitly discovers a pin. Opening and history replay require the recorded one. A newly built file beside a saved scene cannot silently select itself.

The first [companion writer](quality_pack.py) accepts the spatial GELM0005 layout and a supported sparse GELM0003 configuration with a separate coverage directory. The [opaque supplement writer](solid_pack.py) adds owners outside the old chart space. The existing reader continues to verify the GELM format and dependency list. Mixed-cell maps, independent irradiance fields, dense layouts and projects without the required map are outside this demonstration. No implicit conversion takes place. Older binaries should open a separately saved Standard scene, since an older reader may ignore new fields or reject the document.

[GEHF0001 reader](../../../GEngine/src/Renderer/HighFidelityLighting.inl) · [Generation and storage ownership](../../../GEngine/src/Renderer/HighFidelityLighting.h) · [Document binding](../../../GEngine/src/Project/SceneDocumentResources.cpp)

| Section in file order | Meaning |
| --- | --- |
| 56-byte header | Eight ASCII version bytes, SHA-256 of the complete approved companion base GELM, four little-endian 32-bit counts for grid words, tree words, triangle-side words and supplemental draw rows |
| 60 bytes per supplemental draw | Stable 64-bit owner, node, mesh, primitive, first triangle and triangle count, then the 32-byte indexed shape digest. The high bit of first triangle distinguishes opaque from masked. |
| Grid | Original chart offset and mapped primitive count, side masks and rank, oriented sheets, vertices, coefficients, triangles, bins and 4 × 4 rejection masks |
| Optional detail | Either a disjoint partition tree with directional values or an independent triangle-side list with plane coordinates, cuts and signed RGB SH9 taps. Zero words means no detail store. |
| 32-byte trailer | SHA-256 over everything preceding it. Selection and the saved scene pin this digest. The active file watcher checks the complete file digest, including the trailer. |

A checksum detects disagreement with the expected bytes. It provides no certification that an arbitrary third party correctly integrated light, constructed a sensible support domain or included every influence. The writer and its recorded geometry and path-tracer evidence matter. This is a prototype interchange format. Its current extent fields and single-call hash limit one file to less than 4 GiB. Physical admission, CPU staging space and GL block limits apply independently.

## Activation, undo and recovery

1. Validate the [candidate scene](../../../GEngine/src/Project/SceneDocument.cpp), effective transport inputs, project URI and base lightmap. Compare static entities and influences by identity. Camera, exposure and a change of quality alone do not invalidate transport. The selected scene and provider generation stay live.
2. Read the descriptor, check the proposed size before staging, then validate the full digest and internal graph, including ranges, ranks, record formats, finite values and tree traversal. On supplemental draws require a unique instance draw, shape digest, exact primitive, material class and index count. No branch is allowed to read a GELM address for an uncharted primitive.
3. Use the [scene-opening forecast](../../../GEngine/src/Project/SceneResourceInventory.inl) for an incoming project. Recheck current driver headroom and the shared live ledger at upload. Automatic supplemental storage has no fixed lighting tier. Retain explicit operator limits. Upload the largest store first, verify all its bytes by GL readback and wait for completion before uploading the next one. Include every still-live generation. A new file never gets credit for memory it expects a prior reader to free.
4. Prepare the appropriate [receiver programs](../../../GEngine/src/Renderer/SceneRenderResources.cpp) including their [reload interfaces](../../../GEngine/src/Renderer/SceneShaderReload.inl). Publish the edited settings and generation together on success. A refusal leaves the old document selection and data in place. The frame holds a shared generation through [submission](../../../GEngine/src/Renderer/FrameSubmission.cpp). Final release drains outstanding GPU use. This live settings transaction validates through shader preparation. It has no independent rollback for an unrelated device failure after publication. Project opening retains the existing opening and first-presentation transaction.
5. A lighting-affecting preview or stale generation displays an inactive warning. During that state the scene’s existing preview provider can be visible. The saved choice is unchanged. High Fidelity save requires current scene and dependency checks. [Watcher events](../../../GEngineEditor/src/AssetReload.inl) on either file invalidate the active pair on mismatch and recognize restoration of the exact pair. Returning to Standard does not need a usable companion. Restore a changed base before switching back. For a new bake, retain the prior project and pair, select Standard, install the matching new pair, select High Fidelity and explicitly save after inspection. A saved scene with missing or incompatible required data must refuse to open until restored.

Shading support is a separate issue from file validity. An independently supported sample uses only its assigned side and visible reconstruction links. A sample outside a new domain follows the previously defined receiver path for that surface. Whole draws without a new owner keep their original providers. These omissions remain visible in the evidence. The quality setting does not certify complete coverage.

## Scope of integration

The live path is deliberately synchronous. Hashing large projects, linking a new variant and verifying GPU stores can interrupt interaction. Scene-wide invalidation can discard too much useful lighting. A driver without a trusted pressure sample must decline the supplemental path. No user-facing bake command, background publication, streaming atlas, cross-adapter guarantee or general context-loss restoration is claimed. The five future [Lighting Production Integration requirements](../proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md#lighting-production-integration) still apply.

## What the Editor actually did

| Test | Observed result |
| --- | --- |
| [Bistro, observed Release](../../../logs/pre_editor/static-lighting-visibility/qAuditB/audit.json) | [Original scene](../../../logs/pre_editor/static-lighting-visibility/qVisits/qB1/rows.png) opened in Standard. Its complete HDR resolve matched the archived baseline byte for byte. The [choice](../../../logs/pre_editor/static-lighting-visibility/qVisits/qB1/option.png) admitted 273 registered draws with the first companion and 309 with the second, including the 127 base draws. Returning to Standard reproduced the baseline. Undo and Redo reproduced Standard and High Fidelity respectively. The saved scene comparison isolated the new keys. |
| [Bistro, ordinary Release](../../../logs/pre_editor/static-lighting-visibility/qAuditB2/audit.json) | [Reopened the saved scene](../../../logs/pre_editor/static-lighting-visibility/qVisits/qB2/restored.png). Replacing only the private supplemental file with incompatible bytes produced an [inactive warning](../../../logs/pre_editor/static-lighting-visibility/qVisits/qB2/warning.png) and [save refusal](../../../logs/pre_editor/static-lighting-visibility/qVisits/qB2/saveError.png). [Returning to Standard](../../../logs/pre_editor/static-lighting-visibility/qVisits/qB2/backLow.png) was possible. The [failed request](../../../logs/pre_editor/static-lighting-visibility/qVisits/qB2/refused.png) retained Standard. After restoring the original companion, [Undo](../../../logs/pre_editor/static-lighting-visibility/qVisits/qB2/afterUndo.png) and the [recovered scene](../../../logs/pre_editor/static-lighting-visibility/qVisits/qB2/recovered.png) show the compatible choice. These are ordinary SDL and ImGui interactions in the isolated copy. |
| [Sponza, first package](../../../logs/pre_editor/static-lighting-visibility/qRefused/audit.json) | The [allocation refusal](../../../logs/pre_editor/static-lighting-visibility/qVisits/qS1/declined.png) retained Standard. The prior HDR result, document and graphics memory records remain available. The refusal counts against this candidate even though the managed ledger itself never had to deny an allocation. |

These are tests of the first Editor generation. Subsequent changes alter the transfer size, support layout and eligibility of individual primitives. The original test results do not qualify the replacement. The [fault driver](quality_fault.py) operates only on the private companion path. [The swap driver](quality_swap.py) checks a closed session and both identities before replacing its link.

## Later layout variants

- [Compact Sponza geometry](compact_grid.py) stores repeated edge-index triples by their exact integer offsets. Exceptional faces retain an explicit pair of words. The partition tree shares identical oriented normals, preserves scalar plane offsets and reconstructs both children in preorder. The geometry round trip includes signed zeros. [The directional encoder](opponent_fit.py) has a separate error budget. Its six-word rows are specific to grid version 3 with regions. They cannot be interchanged with the earlier six-word luminance-only research model.
- [Extended Bistro coverage](submesh_append.py) binds each primitive with its own exact mesh, node, material class, shape and draw owner. The first side format stores swept barriers as segments. [The dense version](fan_pack.py) distinguishes per-tap radial tests by the high length bit in a versioned side header. It reserves four segment slots per tap for the 64 distance bounds. Lighting values remain full RGB SH9 in half precision. The independent [CPU reader controls](quality_guard.cpp) include bad lengths, inconsistent versions and a zero-length marked range.
- [Contact-aware packing](contact_pack.py) retains the base identifier while versioning the whole companion by digest. Correcting a position, coefficient, mask, tree or encoding changes the pin. Rebuilding a companion without changing the approved GELM does not authorize switching a saved scene automatically.

## Sponza after the refused switch

The original [refusal](../../../logs/pre_editor/static-lighting-visibility/qRefused/audit.json) was useful. The revised geometry and directional layout reduced the package and the transfer no longer needs a transient copy the size of the largest store. No exposure, texture, sample count, bias or reserve changed.

| Standard on entry | High Fidelity after selection |
| --- | --- |
| ![Standard with unchanged profile](../../../logs/pre_editor/static-lighting-visibility/qVisits/qS2/rows.png) | ![High Fidelity with unchanged profile](../../../logs/pre_editor/static-lighting-visibility/qVisits/qS2/choice.png) |

The [observed Editor](../../../logs/pre_editor/static-lighting-visibility/qVisits/qS2/hifi.png) displays the same 1920 × 1080 viewport in the larger desktop window. The [check](../../../logs/pre_editor/static-lighting-visibility/qAuditS/audit.json) verifies both in-memory lighting paths, Undo, Redo, saving the same scene, and a clean graphics exit. The first High Fidelity file copy, taken two seconds after invoking Save, still held Standard. I retained it under its original attempted label. I verified the later completed save after Redo, including both the pin and the absence of unrelated changes relative to the Editor-saved Standard file. Wait for the modified indicator to clear.

On entry four pixels differed from the approved archived frame, with peak absolute channel difference .00003052. Undo returned that frame exactly. Two High Fidelity captures differed at 48 pixels with peak .0004883. Both modes repeated their first frame bit-for-bit on a small motion test. These observations constrain reproducibility, without establishing it at every combination of draw order, motion, material and light.

The [camera test](../../../logs/pre_editor/static-lighting-visibility/sTracking/motion.json) follows 13,831 opaque positions along the same short 18 mm translation, then returns to the exact start. There are five poses and the return. Of 32,400 candidate tracks, the test excludes ambiguous and occluded positions. Mean absolute Y step is .001164 in Standard and .001114 in High Fidelity. The mean absolute step of their difference is .000173. Highlights, texture and sampling footprints remain free to change. See [the method](motion_points.py) for the filtering and fixed-screen results.

With the [revised Sponza support](CONTACTS.md) I repeated the [same switch, Undo, Redo and file checks](../../../logs/pre_editor/static-lighting-visibility/qAuditS3/audit.json). This time both High Fidelity saves completed before inspection. Entry differed from the archived image at three pixels by at most .0002442. Undo equalled the archived image. High Fidelity reproduced the same frame byte for byte after Redo. The [new track](../../../logs/pre_editor/static-lighting-visibility/sTracking2/motion.json) retained 13,831 positions with mean absolute steps .001164, .001115 and .000173 respectively for Standard, High Fidelity and the difference. Each return frame repeated exactly.

### Ordinary Release handoff

[Private project](../../../logs/pre_editor/static-lighting-visibility/qVisits/SeriesOwner.json) · [OpenGL startup](../../../logs/pre_editor/static-lighting-visibility/qVisits/qOwner/GEngine.log) · [Editor window](../../../logs/pre_editor/static-lighting-visibility/qVisits/qOwner/opened.png) · [Clean exit](../../../logs/pre_editor/static-lighting-visibility/qVisits/qOwner/finish.json)

![Rendering settings, ordinary Release](../../../logs/pre_editor/static-lighting-visibility/qVisits/qOwner/quality.png)

The review scene opts in explicitly. The ordinary program verified 147,416,256 additional GPU bytes in three stores. It presented this scene with no allocation refusals. The private launcher starts this same binary and descriptor without the observation probe. Closing with no edits preserves the initial High Fidelity choice. See [the exact local paths and review steps](../STATIC_LIGHTING_VISIBILITY_OWNER_REVIEW.md).
