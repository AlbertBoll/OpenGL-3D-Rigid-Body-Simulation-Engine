# Stage 3A publication report

**20 December 2026 · Owner manual review PASS · Remote publication verified**

The integrated development checkpoint is the entry baseline for Stage 3B. No later stage has started. Final production approval, performance qualification and Phase 43 are outside this acceptance. **Phase 43 remains REJECTED & UNPUBLISHED.**

## Published identities

| Item | Verified value |
| --- | --- |
| Repository | [AlbertBoll/OpenGL-3D-Rigid-Body-Simulation-Engine](https://github.com/AlbertBoll/OpenGL-3D-Rigid-Body-Simulation-Engine) |
| Branch | [pre-editor/refactor](https://github.com/AlbertBoll/OpenGL-3D-Rigid-Body-Simulation-Engine/tree/pre-editor/refactor) |
| Commit | [`001c7a0380805bbc09252a4e901cfaed816f366c`](https://github.com/AlbertBoll/OpenGL-3D-Rigid-Body-Simulation-Engine/commit/001c7a0380805bbc09252a4e901cfaed816f366c) |
| Tree | `b98081c345f4602435970dc8c8099e12cfd7646c` |
| Parent | `d4a473bc5f2f5a5860588bf5fe36487434e02a81` |
| Annotated tag | [pre-editor-stage-3a-integrated-checkpoint](https://github.com/AlbertBoll/OpenGL-3D-Rigid-Body-Simulation-Engine/releases/tag/pre-editor-stage-3a-integrated-checkpoint) |
| Tag object | `0a5d36c61c59d14a90b95b0eac8d531646b64f67` |
| Reviewed ordinary Release x64 SHA-256 | `771a9fd46709fd2d63a6d3ebb0fb0c551c34a8a3d1a975075aabcdf14b3be3f5` |

The remote branch started at the single parent and the new tag was absent. Git pushed only the branch and annotated tag atomically, without force. An independent post-push `git ls-remote` query to origin returned these refs.

```text
001c7a0380805bbc09252a4e901cfaed816f366c  refs/heads/pre-editor/refactor
de818fbb8d5447f4dc2f4f83d8f365413dbf2477  refs/tags/pre-editor-bistro-night-integrated-checkpoint
d4a473bc5f2f5a5860588bf5fe36487434e02a81  refs/tags/pre-editor-bistro-night-integrated-checkpoint^{}
0a5d36c61c59d14a90b95b0eac8d531646b64f67  refs/tags/pre-editor-stage-3a-integrated-checkpoint
001c7a0380805bbc09252a4e901cfaed816f366c  refs/tags/pre-editor-stage-3a-integrated-checkpoint^{}
```

The remote branch and peeled tag match the local commit. The remote tag object matches the local annotated tag. The earlier six-pass Night tag and its commit are unchanged. This local receipt follows the push so it can record the final identifiers. The [formal acceptance](../active/STAGE_3A_INTEGRATED_OWNER_ACCEPTANCE_01.json) and [development manifest](../../../pre-editor-checkpoints/stage-3a-integrated-checkpoint.json) are in the tagged commit.

## Published scope and audit

- Stage 2A compact visibility and material evaluation, Stage 2B VDC3 efficient lighting, Stage 2C hybrid reflections, lighting and reflection stability, up to four current-frame planar views, and adaptive 96/64-column memory handling.
- FPS limiting, VSync, preference persistence, frame pacing, scene switching, resource retirement, Stage 3A masked ownership and replay, and the full finite-sun Contact Hardening receiver.
- Ordinary Visual Studio Release x64 Editor integration, shared launcher, [project profile and restoration instructions](SHOWCASE_PROFILE.md), runtime manifest, eight new shader files and the [consolidated roadmap](ARCHITECTURE_PLAN.md). The existing tracked Premake and build tools generate the solution. The external project, AgX table and baked content stay local.
- All 29 production paths matched the recorded input hashes. Git checkout filtering reproduced those bytes and all 74 shader identities. The Release package contained 312 asset entries and 16 runtime libraries. The 79 external scenes, 20 lighting and visibility files and [immutable six-pass reference](../BISTRO_NIGHT_OWNER_VISUAL_ACCEPTANCE.md) matched their records. There was no rebake or repeated qualification.

The later local build at the same ordinary executable path has SHA-256 `86ddc2bfc212ff11acea3a30ee4c74ac94389a763e90276531424772d9c4a83c`. Both its file and code-section hashes differ from the reviewed output. No review result transfers to that later binary. The source inputs are pinned independently. No executable was committed.

## Working tree

The commit contains 60 paths and no deleted files. The workspace shows a clean index and no tracked changes after publication. Untracked files remain, including this report, prior research and recovery material, private builds, caches, videos and unrelated work. The separate publication account lacked read access to nine older GI files and displayed them as absent. All nine were accessible and matched Git in the workspace. The GI subtree remained `15ceb86eebf53608698d1bbeb79871641721badd` in parent and child. Permissions and unrelated files were left alone.

The whitespace check flagged CRLF on the runtime manifest additions, an intentional Markdown line break in the hash-bound frame-pacing report and a final blank line in the historical Stage 2C guide. Original bytes were preserved.

## Stage 3B entry and open requirements

Use **`001c7a0380805bbc09252a4e901cfaed816f366c`** or its annotated tag as the development baseline under separate authorization. The [shadow report](CONTACT_HARDENING_PERFORMANCE_REMEDIATION.md), [progress](PROGRESS_REPORT.md), [objectives](OBJECTIVES.md) and [decisions](ARCHITECTURE_DECISIONS.md) carry the remaining work without waiver.

- **3B** retains the 8.5 ms lighting design target and the mandatory 30 FPS stationary and navigation objectives separately. Bistro Night with Contact Hardening recorded 29.36 FPS opening, 27.87 demanding stationary and 32.45 moving. The stationary objective remains unmet. Preserve cache, lighting and reflection continuity.
- **3C** retains generalization beyond the eight eligible baked groups and compatible High Fidelity resources, opaque and masked costs, shadow filtering, residency, settings and frame pacing. Bistro Day Contact P95 fell from 50.11 to 18.99 ms in matched testing. The 16.67 ms aspiration and a 105.77 ms presentation-related stall in the longer run remain open.
- **3D** retains PBR correctness, architectural surface fidelity, depth, normal and bump detail, filtering, roughness, specular stability and evidence-based parallax and displacement evaluation.
- **4A–4C** retain reusable Editor lighting production, ordinary Release integration and final qualification on the Showcase and a previously unoptimized compatible scene through save and reopen. Final Owner review remains separate.

Preserve cross-view and temporal stability, legitimate view-dependent response, native 1080p, 4× MSAA by default and other supported options, 16× AF, Full detail, High shadows, scene policies, the 1,024 MiB reserve, admission margins and the 20 GiB disk floor.
