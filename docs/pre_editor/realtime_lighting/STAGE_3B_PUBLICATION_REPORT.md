# Stage 3B publication report

**20 December 2026 · Integrated development checkpoint · Remote verification passed**

[Commit `c964bbc036161a7319d43874813bb4966210a93e`](https://github.com/AlbertBoll/OpenGL-3D-Rigid-Body-Simulation-Engine/commit/c964bbc036161a7319d43874813bb4966210a93e) is the verified Stage 3B checkpoint on [pre-editor/refactor](https://github.com/AlbertBoll/OpenGL-3D-Rigid-Body-Simulation-Engine/tree/pre-editor/refactor). The [annotated tag](https://github.com/AlbertBoll/OpenGL-3D-Rigid-Body-Simulation-Engine/tree/pre-editor-stage-3b-integrated-checkpoint) points to this same commit.

| Item | Verified identity |
| --- | --- |
| Repository | [AlbertBoll/OpenGL-3D-Rigid-Body-Simulation-Engine](https://github.com/AlbertBoll/OpenGL-3D-Rigid-Body-Simulation-Engine) |
| Single parent | `001c7a0380805bbc09252a4e901cfaed816f366c` |
| Tree | `7fe129d7e5a10d092b116917710e213ca499e606` |
| Tag | `pre-editor-stage-3b-integrated-checkpoint` |
| Annotated tag object | `094dfcfa89a6e591e6594e18f5d19ad69afec0b7` |
| Ordinary GEngineEditor Release x64 SHA-256 | `cc014c3996b44496ac64c930f816f1d423ae4728ceaebdf38a2dc7113ca4937e` |
| Executable code section SHA-256 | `aad7b5a9b57da7074dab0fef1fdfe6b8aea46671d7edecaae0142df4b8a6e8d2` |
| Independent origin check, UTC | `2026-12-20T20:04:24.7558842Z` |

## Remote verification

Before publication, the local and remote branch tips matched the Stage 3A predecessor. The Stage 3B tag was absent. An atomic push advanced only the branch and created the annotated tag. It used no force. A separate `git ls-remote origin` request returned the following refs. Both older tag objects and their targets match the [Stage 3A receipt](STAGE_3A_PUBLICATION_REPORT.md).

```text
c964bbc036161a7319d43874813bb4966210a93e	refs/heads/pre-editor/refactor
de818fbb8d5447f4dc2f4f83d8f365413dbf2477	refs/tags/pre-editor-bistro-night-integrated-checkpoint
d4a473bc5f2f5a5860588bf5fe36487434e02a81	refs/tags/pre-editor-bistro-night-integrated-checkpoint^{}
0a5d36c61c59d14a90b95b0eac8d531646b64f67	refs/tags/pre-editor-stage-3a-integrated-checkpoint
001c7a0380805bbc09252a4e901cfaed816f366c	refs/tags/pre-editor-stage-3a-integrated-checkpoint^{}
094dfcfa89a6e591e6594e18f5d19ad69afec0b7	refs/tags/pre-editor-stage-3b-integrated-checkpoint
c964bbc036161a7319d43874813bb4966210a93e	refs/tags/pre-editor-stage-3b-integrated-checkpoint^{}
```

The local remote-tracking ref also matches the commit. This post-push receipt is a local record beside the Stage 3A report. It contains the resulting commit and tag object IDs, so it is outside the single commit it describes.

## Included and verified

- The commit contains 40 files, including 23 production and project-profile inputs. The [checkpoint manifest](../../../pre-editor-checkpoints/stage-3b-integrated-checkpoint.json) records the tested inputs, local evidence hashes, runtime dependencies and external scene and field identities. All staged bytes matched the worktree after Git line-ending conversion. The committed tree matched the checked index. The tracked worktree and index were clean after publication.
- [Scene switching](SCENE_SWITCHING_REMEDIATION.md), [lossless incident packing and lighting performance](STAGE_3B_REPORT.md), [editable Sandbox and Content Browser](SHOWCASE_EDITABLE_SANDBOX_REPORT.md), the [canonical profile](SHOWCASE_PROFILE.md) and [global shadow filtering](GLOBAL_SHADOW_FILTER_REMEDIATION_REPORT.md) are included. The [acceptance record](../active/STAGE_3B_INTEGRATED_OWNER_ACCEPTANCE_01.json) separates prior review builds and final agent verification.
- The ordinary solution build passed with zero errors and zero warnings. The three light types followed each world setting. One forced light remained independent, survived save and reopen, and immediately followed the world again when cleared. Day retained finite-sun masked replay and Night retained compact visibility, High Fidelity, VDC3 and hybrid reflections. All 79 protected scenes and 20 lighting and visibility files matched their previous hashes.
- The external project, local executables, test captures, caches, generated solutions, unrelated work and large asset payloads remain outside the commit. The temporary scene and preview were removed. One ordinary Editor remained open in the [fresh editable Sandbox](../../../logs/pre_editor/unified-showcase/stage3b/shadowReview/owner.png), ID `9cb16b6264ae8e12`, with Basic Shapes visible.

## Continuing requirements

The [roadmap](ARCHITECTURE_PLAN.md) retains renderer generalization, hybrid reflection expansion, stable cross-view lighting, the 8.5 ms complete lighting design target, frame-time tails, PBR correctness, surface fidelity, Lighting Production Integration, final integration and qualification. The previous demanding-view lighting result was 23.49 ms. Performance qualification was not repeated. There is no performance waiver or final production approval.

Stage 3C has not started. **Phase 43 remains REJECTED & UNPUBLISHED.**
