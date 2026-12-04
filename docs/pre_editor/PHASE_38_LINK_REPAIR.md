# Phase 38 Windows link repair

The ordinary Release x64 solution builds successfully. RayTracing, PhysicsTests and Breakout link in both Release and Debug. The current [Release Editor](../../bin/Release/GEngineEditor/GEngineEditor.exe) has SHA-256 `8816f4fbcd755b37d0c70272f7ec5afe1475ebe72a88f068ea776c679b526282`.

## Cause and correction

`DecodeRadiancePanorama` in `GEngine/src/Assets/AsyncTexture.cpp` calls the Windows CNG function `BCryptHash`. The original engine project omitted its import library. Source-local library directives in the Editor thumbnail cache and project texture code could satisfy the dependency when those objects participated in a link. All three failing application logs identify the same unresolved symbol in `GEngine.lib(AsyncTexture.obj)`. [RayTracing](../../logs/pre_editor/phase-38/bcrypt-link-01/owner-RayTracing.log) · [PhysicsTests](../../logs/pre_editor/phase-38/bcrypt-link-01/owner-PhysicsTests.log) · [Breakout](../../logs/pre_editor/phase-38/bcrypt-link-01/owner-Breakout.log)

The Windows block of the GEngine static-library project now declares `links { "Bcrypt" }` for all configurations. The supported Jolt-enabled Premake command regenerated the ordinary solution. MSVC's librarian read the x64 Windows SDK 10.0.26100.0 import library into both engine archives. Each archive exposes `BCryptHash` and `__imp_BCryptHash` in its public symbol index. New applications linking GEngine inherit that dependency through the archive. [Premake source](../../premake5.lua) · [Generation log](../../logs/pre_editor/phase-38/bcrypt-link-01/generate.log) · [Archive and executable verification](../../logs/pre_editor/phase-38/bcrypt-link-01/build-results.json)

## Ordinary build results

| x64 build | Completed projects | Warnings | Errors | Elapsed |
|---|---:|---:|---:|---:|
| [Release, complete GEngine.sln](../../logs/pre_editor/phase-38/bcrypt-link-01/release-solution.log) | 12 | 0 | 0 | 8.50 s |
| [Debug, six GEngine applications and their dependencies](../../logs/pre_editor/phase-38/bcrypt-link-01/debug-consumers.log) | 11 | 522 external | 0 | 73.89 s |

Both configurations relinked Breakout, GEngineEditor, PhysicsBenchmark, PhysicsTests, RayTracing and RigidBodySimulation against their ordinary configuration's GEngine archive. The Debug warnings were all MSVC C4996/STL4043 deprecations from bundled spdlog/fmt using checked iterators. There were zero actionable first-party warnings. The exact paths, SHA-256 hashes and retained CNG imports for all twelve relinked executables are recorded together. [Build and identity record](../../logs/pre_editor/phase-38/bcrypt-link-01/build-results.json)

## Acceptance evidence

All 40 source identities and ten records from the previous handoff were verified unchanged. Its runtime observations apply to the earlier Release Editor with SHA-256 `51003b43ea666189aa1fb646779c812209e6f320fcc7a3c2563594ac617ba144`. Validation of the relinked Editor covered compilation, linking and binary inspection. The cold-bake 1 ms slice gate remains **FAILED**, Bistro Exterior frame tails and OD-11 remain **INCONCLUSIVE**, loading and process-memory non-regression remains unestablished, and formal performance qualification remains **SUSPENDED**. Phase 38 remains open for Owner review. [Original handoff](PHASE_38_REVIEW.md) · [Original dispositions](../../logs/pre_editor/phase-38/handoff-01/review-status.json)
