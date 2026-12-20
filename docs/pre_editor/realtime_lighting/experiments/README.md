# Stage 1 experiment guide

[Feasibility report](../ARCHITECTURE_FEASIBILITY_REPORT.md) · [Frame comparison](../COMPARE.html) · [Local measurements](../../../../logs/pre_editor/realtime-lighting/)

These files are research probes outside the engine build. Keep the archived results, ordinary installation and matched scene data in this worktree. All paths below assume C:\dev\GEngine-pre-editor. No step needs the external drive or a lighting solve.

## Read-only verification

From PowerShell in the worktree, the following commands compare the saved records, rebuild the summary statistics in memory and verify the protected installation. They do not start an Editor or change the evidence.

~~~powershell
$python = 'C:/Python/venv/Scripts/python.exe'
$study = 'docs/pre_editor/realtime_lighting/experiments'
& $python -B -E -s "$study/verify.py"
& $python -B -E -s docs/pre_editor/bistro_night/review.py check
~~~

The study used Python 3.10, NumPy 1.26.4, Pillow 11.1, SciPy 1.15.3, psutil 7.0, the local SDL/GL context helper, VS 2022 Release objects and tlogs, and Vulkan SDK 1.3.250.1 with glslangValidator, spirv-val and validation layers. Use assertions. The workstation was an RTX 3070 Laptop with driver 610.88. The viewer reads sibling files and local images directly, without a server, upload or generated preview. Use 1∶1 or 2× to inspect fine detail.

## Evidence map

All run names below resolve within [the local study directory](../../../../logs/pre_editor/realtime-lighting/). Direct links in the main report address its raw records. Preserve these ignored results alongside the ignored Night captures. Copying just the Markdown or cloning the repository will not reproduce the images.

| Inputs and operations | Retained output | Scope |
| --- | --- | --- |
| [Frame observer](observer.inl), [private builds](private_probe.py), [route runner](run_probe.py), [reduction](ledger.py) | field1, n1, n2 | Six central intervals in each of six original route windows. Full-quality draws, normal Editor UI, separate capture poses. |
| [Address and camera checks](surfaces.py) | field3 | 14 poses × 4 bands × 34 rows × 15 blocks × 64 pixels × 4 samples. Every stratum includes a position check. The second window midpoint is byte-identical. |
| [Full shader inputs](model.py), [work lists](queue.glsl), [frequency study](compare_gpu.py) | queue1 | 13 distinct poses. Dispatch groups hold 64 pixels. Each comparison has one warm-up plus five GPU timings. No frozen color or secondary term is supplied. |
| [Per-site reuse](stencil.py) | basis1 | Six poses, direct terms only. The common stencil and support preserve tap weights. Compare a representative BRDF against per-lane evaluation with the same current-frame secondary. |
| [Native layers](strata.inl), [SMAA](spatial.py), [steady timings](spatial_times.py), [image analysis](spatial_metrics.py) | spatial1, postTiming, aaMetrics | Ten full views, actual 1× and 2× inputs. Warm timings eliminate PNG work between cases. [Original shader, lookup tables and license](../../../../logs/pre_editor/realtime-lighting/smaa/) match the blob IDs in spatial.py from [iryoku/smaa](https://github.com/iryoku/smaa). |
| [Real rays](rays.py), [Vulkan runner](hardware.py), [device harness](query.cpp), [query shader](query.comp) | rays1, vk2, native4, boxes1 | Horizon-valid directions from the frozen surfaces. Input hashes bind both variants. All geometry is present. Isolated timestamps exclude interop. |
| [Separate radiance check](posthit.py), [double-precision scan](check_hits.py) | post1, oracle1 | Test every returned ray's hit radiance against the software reference. Scan every triangle only for rays with a face or side disagreement. |

In the queue test the strict guard requires four matching positive side IDs, roughness ≥0.48, no fine-contact site or blend, identical site IDs, interpolation L1 change ≤0.10, normal angle ≤1°, roughness change ≤0.005 and per-component F0 and diffuse changes ≤0.002 and 0.003. The site-coefficient test replaces the weight limit with equal positive-tap support and evaluates each lane's own weights. The two- and one-stratum queue rows select subsets of a 4× pattern. Only n1 and n2 measure true native sample counts.

### Diagnostic exclusions

- The first timing copy completed. Its later sample readback repeated rows, so only its ordered timing data are used. The next [private capture failed](../../../../logs/pre_editor/realtime-lighting/field2/exit.json) with exit 3221226505. Its cause remains unresolved. It supplied no performance or quality result. A small independent GL test reproduced stale buffer data. Rebinding the buffer and validating every address produced [field3](../../../../logs/pre_editor/realtime-lighting/field3/samples.json), whose maximum resolved linear discrepancy was 0.0009765625 and maximum displayed difference one code. No ordinary Editor failure is inferred.
- Earlier private source versions were retained with their build identities. The original timing reducer was extended for native 1× and 2×. The current version recomputes the exact field1 frames and groups from CSV. The archived observer and private builder match historical hashes where they differ from current helpers.
- Initial GPU and one-view SMAA checks are retained separately. The first ten-view filter series included long idle gaps around file encoding. Use postTiming for costs and spatial1 for images. The second pass verifies every original output by digest.
- The first three hardware runs failed before executing any queries during physical-device enumeration. The successful runs use a child-only loader setting and validation. Their output logs showed no VUID diagnostic. No shared GL/Vulkan resources were created.

## Local storage

The original application DLLs and assets remain installed. The study retired only its own 320 byte-identical DLL and asset copies per private build. The [first manifest](../../../../logs/pre_editor/realtime-lighting/study-scratch.json) also binds the first invalid readbacks to their lossless repeated-row encodings. The [second manifest](../../../../logs/pre_editor/realtime-lighting/study-copies.json) records the last two copies. The probe executables, generated units, build logs, response files and objects remain. The [copy checker](../../../../logs/pre_editor/realtime-lighting/study_copies.py) supports `verify` and `restore nprobe` or a specific probe number such as `restore probe3`. Restore uses exclusive creation. The [row decoder](../../../../logs/pre_editor/realtime-lighting/scratch.py) can expand the invalid readbacks in memory. Use fresh builds for replay with the current runner. Do not repurpose a retired directory or run cleanup commands again.

## Reproduction on an independent run

For future investigation only. These examples describe the dependency order with new output names. They have no effect on the recorded study. Use the preserved inputs, original working drive and dedicated GPU. Close other Editors first. Keep capacity for the selected outputs and at least 20 GiB free. Allow the private cache to warm. The runner checks input identity, free space and GPU headroom and uses its own preferences. Stop on any failed assertion or nonzero exit. No checkpoint, settings edit or installation step is part of the study.

~~~powershell
function Invoke-LightingProbe([string]$File, [string[]]$Arguments) {
    & $python -B -E -s "$study/$File" @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Probe failed in $File" }
}
Invoke-LightingProbe private_probe.py build,local4
Invoke-LightingProbe run_probe.py local4,newRoute,timing
Invoke-LightingProbe ledger.py newRoute
Invoke-LightingProbe run_probe.py local4,newSurface,capture
Invoke-LightingProbe surfaces.py newSurface
Invoke-LightingProbe compare_gpu.py newSurface,newQueues
Invoke-LightingProbe stencil.py newBasis,newSurface
Invoke-LightingProbe private_probe.py build,localAA,native
Invoke-LightingProbe run_probe.py localAA,newOne,native1
Invoke-LightingProbe run_probe.py localAA,newTwo,native2
Invoke-LightingProbe ledger.py newOne
Invoke-LightingProbe ledger.py newTwo
Invoke-LightingProbe spatial.py newSpatial,newOne,newTwo
Invoke-LightingProbe spatial_times.py newFilter,newSpatial
Invoke-LightingProbe spatial_metrics.py newMetrics,newSpatial
Invoke-LightingProbe rays.py newRays,newSurface
Invoke-LightingProbe hardware.py build,newDevice
Invoke-LightingProbe hardware.py newTriangles,newRays,newDevice,tri
Invoke-LightingProbe hardware.py newBoxes,newRays,newDevice,box
Invoke-LightingProbe posthit.py newRadiance,newRays,newTriangles,newBoxes
Invoke-LightingProbe check_hits.py newHits,newRays,newTriangles,newBoxes
~~~

Use the existing [review protocol](../../bistro_night/PERFORMANCE.md) for future performance qualification. None of these short studies can replace that test.
