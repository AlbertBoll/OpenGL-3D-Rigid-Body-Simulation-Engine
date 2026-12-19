# Inspecting and verifying the lighting study

[Owner review](../LIGHTING_REPRESENTATION_TRANSPORT_OWNER_REVIEW.md) · [Viewer](index.html) · [Results](EVIDENCE.md) · [Audit](AUDIT.md) · [Reading record](LITERATURE.md)

This is a local research package dated 16 December 2026 UTC. The verification below uses the existing workspace and external licensed assets. Raw images, projects, executables, reference downloads and generated logs stay in their existing local roots. No network server, rebuild, download, rebake or launch of GEngine is necessary.

## Review and check

Open [index.html](index.html) from disk. The initial view shows the corrected Editor on the left and matched Cycles on the right. The buttons show either full image. The region control centers and magnifies the chosen rectangle with surrounding context. Its coordinates and numbers always refer to the original rectangle, even after panning. The mask excludes Temple chrome. The full-frame viewer retains that chrome. A native file link opens the whole original. The separate [wall chart](wall-profile.svg) plots linear predictions alongside the measured data. The comparison area never substitutes predicted pixels into a captured image.

The read-only verification, from `C:/dev/GEngine-pre-editor` in PowerShell, uses the local analysis environment and Node. The digest list includes this document, the main review, study sources, measurements and private-run logs. It excludes the list itself, disposable scratch and private profiles. Absolute file identities also anchor the external inputs. The check expects the unchanged review state. A later branch change or index extension can cause a deliberate mismatch.

```powershell
& 'C:/Python/venv/Scripts/python.exe' -B 'docs/pre_editor/lighting_transport/verify.py'
```

[Verification source](verify.py) · [Study file hashes](../../../logs/pre_editor/lighting-transport/study-sha256.json) · [Original identities](../LIGHTING_SIGNAL_DELIVERY_PUBLICATION_RECEIPT.md) · [Frozen controls](../../../logs/pre_editor/light-delivery/inventory.json) · [Image identities](../../../logs/pre_editor/lighting-transport/passes1/hashes.json) · [Sampling inputs](../../../logs/pre_editor/lighting-transport/rays1/times.json)

The checker verifies HEAD, branch, tree, annotated tag, parent, reviewed implementation files, installed Release, checkpoint, roadmap, seal, recovery archives and relevant frozen inputs. It checks the historical index copy, both acquisition catalogs, numeric controls, counts, measured GL timings, the offline viewer data, local links and cross-references. It parses analysis programs without importing rendering code. It does not use web access or rerun the qualification campaigns. External URLs are cited in the reading record and listed for inspection. They are not refetched by verification.

## Provenance and scope

- Repository `C:/dev/GEngine-pre-editor`. Main report under `docs/pre_editor`. Tools and derived tables here. New raw evidence under [logs/pre_editor/lighting-transport](../../../logs/pre_editor/lighting-transport/), abbreviated L below. No dependency on another worktree.
- U is [SunTemple](file:///C:/dev/GEngine-LocalProjects/SunTemple/). T is [SunTempleDelivery](file:///C:/dev/GEngine-LocalProjects/SunTempleDelivery/). The original builder recorded 385 inputs with SunTemple.geproject and Dome.gescene. The experiment used Baked.geproject and Baked.gescene with 383 identical remaining inputs. All original and observed hashes are checked. Across the corresponding scenes, excluding scene ID, camera primary flag and generated lighting bindings leaves equal geometry, materials referenced by URI, lights, environment, camera poses and scene settings. The corrected material files themselves differ as detailed in the [original reuse proof](../../../logs/pre_editor/light-delivery/reuse.json). The translated bake skips AO. All 642 T input identities were rechecked.
- F is the [light-delivery archive](../../../logs/pre_editor/light-delivery/). S is the [Sun Temple evidence](../../../logs/pre_editor/sun-temple/). The Sponza and Bistro technical references use the archived Arcade and Frontage arrays and matched camera records. A prior Sponza Fountain result in an earlier architecture trial belongs to a different lighting generation.
- [Shared library](file:///C:/dev/GEngine-References/REFERENCE_INDEX.md). [Main catalog](file:///C:/dev/GEngine-References/LightingTransport/SHA256.csv) has 41 entries and [surface supplement](file:///C:/dev/GEngine-References/LightingTransport/SurfaceSHA256.csv) has two, together 296,772,359 bytes. Acquisition scripts [library.py](library.py) and [discontinuities.py](discontinuities.py) are historical, with guarded one-time appends. The index's original SHA-256 is `4b8019f00ca078e7ad598acf28f058a5cc403e574e0779e4f50c0a8d2b2a9aa0`, preserved in [REFERENCE_INDEX.before.md](file:///C:/dev/GEngine-References/LightingTransport/REFERENCE_INDEX.before.md). The appended index is `1f9f926804199e6d7c1b90c5018f87bce9df58fa302551070a40b2baf929bb07`. Verify the old pin against that archived prefix. Never rewrite historical receipts to match a growing catalog.
- The [installed Release executable](../LIGHTING_SIGNAL_DELIVERY_PUBLICATION_RECEIPT.md#sealed-identities) and the observer are different programs. New diagnostic sessions used the earlier private Release observer `99352e7e210b1500fd4e1fcb3986208d6c931cbb5684ed4d20d24fe718fa8c91` and [extended measurement shader](../../../logs/pre_editor/lighting-transport/observed.frag) `3ce009ad9659aaf90a7607e2a2ee617d33676a1922d437d66d5a57aa1c41f3e8`. The new observer copies lived in a separate directory with a private profile. No changes to installed code, runtime project, user settings, canonical shaders or checkpoints. The sampling mask only chooses which fragments to record.

## Observation layout

[shared.py](shared.py) defines paths, hashes, parsing, the basis and Y weights. For each camera, signals.raw begins with a 16-byte header containing a count, followed by up to 16,384 records of 16 vec4 values. Read as little-endian floats unless noted. The resolved.fp16 image is bottom-up RGBA16F, converted to top-left RGB for analysis. Only Source, Passage and Grazing contain the additional local-light scalar channels. The original Hall and Contact fourth lanes at 12–15 must not be treated as light totals.

| Index | Values |
| --- | --- |
| 0–2 | GL fragment position and primitive, world position and draw offset, chart as uint bits, post-cut UV and DC |
| 3–5 | Three sampled coefficient vectors |
| 6–7 | Oriented shading normal and side lane, Q RGB and global triangle |
| 8–9 | Albedo and AO, surface normal and metalness |
| 10–11 | Indirect diffuse and roughness, indirect specular and sun visibility, with negative visibility for a non-facing sample |
| 12 | Post-material indirect RGB, plus peak local ordinal on the extended observer |
| 13–14 | Direct diffuse and specular RGB, plus respective totals of shadow-owner and non-owner local Y on the extended observer |
| 15 | Final shader RGB, plus peak local Y on the extended observer |

The sample files retain the camera, physical pixel coordinates, group, world point, geometric and test normals, original shader rows, quadrature results, projected SH and first moment. All geometric offsets, eligibility and seeds are in the scripts. No ray was aimed from a chosen camera to change the production lightmap. The local 1D probe strip uses the observed slice solely to diagnose it.

## Reproduction map

The analytical records can be checked without new output. The following is the **recorded execution order** for a future independent research copy. Writers assume fresh destinations, some with fixed labels. Do not run them on this preserved evidence tree. No publication or recovery operation is part of the sequence.

| Step | Program and environment | Saved evidence |
| --- | --- | --- |
| Preflight | Read AGENTS, [roadmap](../proposals/PHASE_42_BASELINE_REMEDIATION_AFTER_PHASE_43.md), [receipt](../LIGHTING_SIGNAL_DELIVERY_PUBLICATION_RECEIPT.md) and [plan](DESIGN.md). [space.py](space.py) monitors every five seconds. | L/space.csv |
| Capture | [observe.py](observe.py), analysis Python, setup then Source, Grazing and Passage in private Release. The original map-only, depth-only, off, combined, Hall and Contact captures are reused. | L/{Source,Grazing,Passage}, L/copies.json, L/observed.frag |
| Geometry and transport | [receivers.py](receivers.py) → rays1, [support.py](support.py) → support1, [footprints.py](footprints.py) → footprints1, [refit.py](refit.py) → refit1. Blender 4.5.17 LTS build 2f5ec98689b8, background factory startup, autoexec disabled, CPU, original OSL transport. | Per-label logs and directories. Receiver seeds 42/97/161, strip seeds 49/50/51 and grid seeds 101/102/103. Keep 2,048 directions per site per solve. |
| Compare | [angular_error.py](angular_error.py), [spatial_error.py](spatial_error.py) and [alternatives.py](alternatives.py), analysis Python 3.10.0, NumPy 1.26.4. | L/angular.json, spatial.json, spatial.npz and alternatives.json |
| Direct and material | [signal_audit.py](signal_audit.py) and [response.py](response.py), analysis Python. [floor.py](floor.py) → floor2 and [coupon.py](coupon.py) → coupon1 in background Blender. | L/signals.json, response.json, floor1 failure, floor2, coupon1 |
| Fixed-byte comparison | [Plan](PATCH_PLAN.md), [patches.py](patches.py) → patch1 in Blender, [patch_error.py](patch_error.py) in analysis Python. | L/patch1 including label and site arrays, all selected site solves and holdout results |
| Image measurements | [passes.py](passes.py) → passes1, [wall_response.py](wall_response.py), [transfer.py](transfer.py) with Blender's bundled Python, PyOpenColorIO and OpenImageIO. | L/passes1, profile.json, transfer.json and transfer.npz |
| Isolated lookup | [lookup.py](lookup.py) → gl1 via local analysis Python, installed SDL2, hidden GL 4.5 device. | L/gl1 including actual shaders, readbacks and query rows |
| Review | [figures.py](figures.py) exports the plotted data and region records. [verify.py](verify.py) rechecks them without emitting new representations. | L/view2 desktop and detail, L/view3 compact viewport, L/view4/test.log interaction checks |

For Blender scripts the label is the final argument following `--` and the script path follows `--python`. The executable root is `C:/dev/GEngineAssetLibrary/Dependencies/Blender/blender-4.5.17/blender-4.5.17-windows-x64`. Background runs used `--background --factory-startup --disable-autoexec --python-exit-code 10` and private temporary paths. The bundled Python is under `4.5/python/bin`. Use `-B` on the Python programs. Numerics and device timings can vary with software, clock and runtime state. Historical measurements stay tied to the recorded input set.

## Failures, disk and retention

The first floor calculation stopped on non-facing mapped normals. Its [log](../../../logs/pre_editor/lighting-transport/floor1.log) and Source record remain. The subsequent replay handles zero throughput explicitly. The [rejected patch](../../../logs/pre_editor/lighting-transport/patch1/result.json), negative lobes, missed contacts, both falloff controls and unsuccessful alternatives remain alongside the successful controls. No failed case became an approval.

HTTP challenges, failed download attempts and excluded responses are retained in L. The two supplemental articles used Windows HTTPS trust after Python could not verify an intermediate certificate. An initial headless preview hit a sandboxed Edge process failure. The isolated follow-up captured the [desktop](../../../logs/pre_editor/lighting-transport/view2/desktop.png), [detail](../../../logs/pre_editor/lighting-transport/view2/detail.png) and [390 px viewport](../../../logs/pre_editor/lighting-transport/view3/compact.png). The first asynchronous DOM inspection returned before decoding finished. [Preloading](../../../logs/pre_editor/lighting-transport/view4/test.html) then verified all files and ran the same comparison scripts through all eight selectors and 42 regions at 2× device scale, including alignment, native zoom, image switching and wipe. [DOM record](../../../logs/pre_editor/lighting-transport/view4/test.log). Edge logged a non-fatal enclave image warning. These are local viewer tests only.

[Free space](../../../logs/pre_editor/lighting-transport/space.csv) started at 39.85 GiB and reached 36.75 GiB, within the 40 GiB cleanup range and above the 20 GiB large-operation stop. [Verified private copies and derived cache retirement](../../../logs/pre_editor/lighting-transport/retired.json) reclaimed 3,170,765,073 bytes across 1,544 files after the observer closed. [Private browser scratch](../../../logs/pre_editor/lighting-transport/browser-retired.json) reclaimed 43,942,777 bytes in 952 newly generated files after preview. [Eligibility](../../../logs/pre_editor/lighting-transport/eligible.json) and [browser scratch inventory](../../../logs/pre_editor/lighting-transport/browser-scratch.json) retain per-file identities. The [private-copy script](retire.py) reflects the original one-time operation. No broad cleanup, removal of any original file or change to a recovery package.
