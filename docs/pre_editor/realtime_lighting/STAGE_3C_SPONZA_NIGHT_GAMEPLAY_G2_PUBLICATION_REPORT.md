# Sponza Night Gameplay G2 publication report

**GAMEPLAY G2 — OWNER APPROVED, INTEGRATED AND PUBLISHED WITH DOCUMENTED EXCEPTIONS**

**STAGE 3C — OPEN.**

**PHASE 43 — NOT APPROVED.**

On 27 December 2026 the Owner confirmed manual inspection, accepted this G2 checkpoint and explicitly authorized final Release integration, one commit, one annotated tag and a push of those two refs. [Commit `6a2295d5d3c8dd39dfa6de72f7eb9aeb081f8f31`](https://github.com/AlbertBoll/OpenGL-3D-Rigid-Body-Simulation-Engine/commit/6a2295d5d3c8dd39dfa6de72f7eb9aeb081f8f31) is on [pre-editor/refactor](https://github.com/AlbertBoll/OpenGL-3D-Rigid-Body-Simulation-Engine/tree/pre-editor/refactor). The [annotated G2 checkpoint](https://github.com/AlbertBoll/OpenGL-3D-Rigid-Body-Simulation-Engine/tree/pre-editor-stage-3c-sponza-night-gameplay-g2-checkpoint) resolves to the same commit.

This post-push receipt is **local and untracked**, following the [Stage 3B convention](STAGE_3B_PUBLICATION_REPORT.md). It records identities assigned after the checkpoint was written. The commit contains the [Owner acceptance](../active/STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G2_OWNER_ACCEPTANCE_01.json), [project review](STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G2_REVIEW.md), and [checkpoint manifest](../../../pre-editor-checkpoints/stage-3c-sponza-night-gameplay-g2-checkpoint.json). There is no second commit.

## Publication evidence

| Item | Verified value |
| --- | --- |
| Repository | [AlbertBoll/OpenGL-3D-Rigid-Body-Simulation-Engine](https://github.com/AlbertBoll/OpenGL-3D-Rigid-Body-Simulation-Engine) |
| Branch | `origin/pre-editor/refactor` |
| Single parent | `c964bbc036161a7319d43874813bb4966210a93e` |
| Local commit | `6a2295d5d3c8dd39dfa6de72f7eb9aeb081f8f31` |
| Commit tree | `868983c0a18eb7dd8966cc9c6650e870afde970f` |
| Remote branch commit | `6a2295d5d3c8dd39dfa6de72f7eb9aeb081f8f31` |
| Local remote-tracking commit | `6a2295d5d3c8dd39dfa6de72f7eb9aeb081f8f31` |
| Annotated tag | `pre-editor-stage-3c-sponza-night-gameplay-g2-checkpoint` |
| Tag object, local and remote | `657562f3779f880db5f444c1090cdf374ed9d5ec` |
| Peeled commit, local and remote | `6a2295d5d3c8dd39dfa6de72f7eb9aeb081f8f31` |
| Push | Exit 0. Atomic fast-forward and new tag, no force, no other ref updates |
| Independent remote verification | 2026-12-27 16:03:29 UTC |
| Local transaction receipt SHA-256 | `5eb65e0a82744af87cd41ffa9363db471dcb4eb5b80e6ffa41e1770384612914` |

The initial branch and remote tip matched the Stage 3B checkpoint. The proposed tag was absent locally and on origin. The pre-push query found the same remote state. The [transaction receipt](../../../logs/pre_editor/gameplay-g2-publication/remote-receipt.json) retains the exact commands, output and ref comparisons. The push used `--atomic --porcelain --no-follow-tags` and explicit branch and tag refspecs. Git reported `c964bbc..6a2295d` and `[new tag]`. A separate `git ls-remote origin` call returned the following five entries, including the unchanged Stage 3B tag and target.

```text
6a2295d5d3c8dd39dfa6de72f7eb9aeb081f8f31	refs/heads/pre-editor/refactor
094dfcfa89a6e591e6594e18f5d19ad69afec0b7	refs/tags/pre-editor-stage-3b-integrated-checkpoint
c964bbc036161a7319d43874813bb4966210a93e	refs/tags/pre-editor-stage-3b-integrated-checkpoint^{}
657562f3779f880db5f444c1090cdf374ed9d5ec	refs/tags/pre-editor-stage-3c-sponza-night-gameplay-g2-checkpoint
6a2295d5d3c8dd39dfa6de72f7eb9aeb081f8f31	refs/tags/pre-editor-stage-3c-sponza-night-gameplay-g2-checkpoint^{}
```

## Accepted result and standard build

The accepted scene is `96dcf5ea39ca73fb` in GEngine Showcase. Its 23 hanging lanterns, six votives, 29 paired Points, authored materials, moon, sky, exposure and 1024² stationary Point depths remain frozen. The OpenGL renderer uses the connected, occluder-aware directional field with independent signed front and reverse illumination. The original static preview stays inactive. The G2 performance work and normal renderer integration are included.

Visual Studio 2022 MSBuild 17.14.51+25f168cee completed the incremental [Release build](../../../logs/pre_editor/gameplay-g2/buildpublication/msbuild.log) with zero warnings and errors. Compilation and linking were up to date. Normal deployment checked 318 assets and copied zero. The [337 product hashes](../../../logs/pre_editor/gameplay-g2/buildpublication/products.json) match the reviewed Release, including the executable. Verification covered 313 shared identities. All 80 deployed shader hashes are in the committed checkpoint manifest.

```text
MSBuild.exe GEngine.sln /t:GEngineEditor /p:Configuration=Release /p:Platform=x64 /m:2 /nr:false
```

| Release product | Actual SHA-256 |
| --- | --- |
| `bin/Development/Release/GEngine/GEngine.lib` | `bbd617842f703cbef0c3692bef94205921c8de36421b2cba5d25846d7de5b3b5` |
| `bin/Development/Release/GEngineEditor/GEngineEditor.exe` | `3793d7fdd0e1c476137c1a830543deb88d80fe33df1a88f8704a6c4b04fd24db` |
| `bin/Development/Release/assets/Shaders/pbr_cascade_shadow.frag` | `9d6af19e9769371b4848c368f2ba014565eb11bc659ea4fb8d6f6f846b65f9db` |

One [ordinary Editor smoke check](../../../logs/pre_editor/gameplay-g2-publication/smoke.json) opened Untitled Sandbox, selected the Gameplay scene independently through the Showcase Content Browser and returned to empty Sandbox. High Fidelity was active with 176 entities and 436 bound draws. No runtime OptiX or CUDA module was loaded. Minimum free GPU memory was 1,719 MiB, above both 1,260 and 1,024 MiB. The Editor exited with code 0, zero managed bytes live and zero allocation refusals. Five current preference files were restored. No new GI generation or visual or performance campaign ran.

To reopen, build **GEngineEditor** in `GEngine.sln` with **Release x64**, launch the ordinary Editor and open `C:\dev\GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject`. In **Content Browser → Project Assets → Scenes → Showcase**, double-click **Sponza Night Gameplay**. The existing [Showcase command](../../../Open-GEngine-Showcase.cmd) opens the same project.

## Local lighting and recovery

| Project member | File bytes | SHA-256 |
| --- | ---: | --- |
| `Assets/Scenes/Showcase/Sponza Night Gameplay.gescene` | 126,002 | `521d1e32ca5e3bf9266a050d904be44e56e15102ca9a3b408c31ecee36edb1d9` |
| `Assets/Directional Lightmaps/Sponza Night Gameplay.gelm` | 164,996,399 | `6615ee63a6519ffad37a0c6c7b959344a5eb5ff17ba7189e4c1f2de84c244b34` |
| `Assets/Directional Lightmaps/Sponza Night Gameplay.gehf` | 508,346,460 | `65af1ab6b0a13e6937041829f7a87c3545d3dd86c57b054095d9dd941ab3de59` |
| `Assets/Reflection Visibility/Sponza Night Gameplay.gerv` | 92,275,240 | `40eea1da1274c160bd65b3c4707f3acf93b844f4dd9f0dc042015b785f580c23` |
| `Assets/Irradiance Fields/Sponza Night Gameplay.geirr` | 4,339,960 | `00108f84afc889086997256e8abe150754f7f68086ffe06cdbdf8833643a09b0` |
| `Assets/Environments/Sponza Night Gameplay/Moon Court return.geenvironment` | 612 | `d8e11e1888fc0a948bed96208fd3ce3dddb3d9a29e89c4b328ba1822dc810e2f` |
| `Assets/Environments/Sponza Night Gameplay/Night sky.geenvironment` | 586 | `627aa9209d3ee9b5d62a9a6b303751c97cf08eab93fec9706e7464231fa3645a` |
| `Assets/Environments/Sponza Night Gameplay/Source/Moon Court return.hdr` | 2,115,634 | `3d8e6182fdf25179f7669ccecdd569ec81910b106e7cba0d29661fd3d21ce973` |
| `Assets/Environments/Sponza Night Gameplay/Source/Night sky.hdr` | 11,351 | `7860c8fc1744588c12b8b528829ffc5c39d94195f5f105220c96bf8163268ce9` |
| GEHF payload | See companion above | `a9f9f3f2e9b3e27bd1622d7cf70818494e6fd2badbd6153a9305938272429a4c` |

The retained [G2 install manifest](../../../logs/pre_editor/gameplay-g2/install02/manifest.json) has SHA-256 `138b2b43e917951e7dfbca0bb52b58f77e74583cff65ec60a84a1ce68d96626d`. It binds 188 installed files and 214 shared inputs. [Preservation checks](../../../logs/pre_editor/gameplay-g2-publication/integrity.json) covered the full 12,355-file Showcase membership, 157 protected paths, all **1,933 G2** and **1,783 Day** blocks, the 186-member G1 recovery archive and the G1 Release recovery set. Sponza Day Cinematic, both Bistros, original Sponza Night and Q6, Night Cinematic research and controls, Emerald R4A and Gameplay G1 remain intact.

Licensed assets, the separate Showcase project, generated lighting, binaries, solver blocks, recovery archives and capture evidence remain local. The [recovery instructions](STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G2_REVIEW.md#reopening-and-recovery) describe restoring the shared base, G1 archive, G2 bound scene and final GELM0009 and GEHF0001 streams alongside GERV0004 and the inactive GEIRF003. Use a fresh destination. The installed GELM and GEHF share their file identities with `package02`. Keep both link names intact. Exact Release recovery uses the retained G1 set plus the verified three-member delta.

## Documented exceptions

- Reflected fixture outlines remain incomplete.
- Warm reflections are missing away from the probe, particularly on Silk Arcade paving.
- The original measurements met 30 FPS in the reported windows. Sustained 60 FPS remains unresolved.
- Bistro Night received a focused GL test of the complete lighting pair. A full-scene revisit projected 1,142 MiB free, below the 1,260 MiB guard. Full-scene rendering and timing coverage remain limited.

No performance waiver, G3 completion, final Stage 3C acceptance or Phase 43 approval was granted.

## Commit scope and remaining local work

The initial inventory recorded 79 modified and 45,381 untracked paths, with nothing staged. The checkpoint contains 73 modified and 183 added paths. These cover 84 production inputs, 156 selected tool and supporting source files, 13 lineage and review records, the exact checkout rules for six shader paths, the Owner acceptance and the checkpoint manifest. The 4,503-byte Owner record was the sole ignored path explicitly added under the repository's active records convention.

The verified tree matches the reviewed working bytes after the recorded line-ending conversions. For the six new shader paths Git checkout produced the deployed bytes exactly. Raw `git diff --check` flagged 52 CRLF endings in `Texture.cpp`, `_Scene.cpp` and `tools/runtime_assets.json`. Checking all 52 found only the existing carriage-return convention, without trailing spaces or tabs. Their accepted bytes were preserved.

The final index is empty of changes. **Seven modified and 45,201 untracked paths** remain, counting this receipt and all individual untracked files. The other 45,200 untracked paths predate publication. The seven modifications are `ARCHITECTURE_DECISIONS.md`, `ARCHITECTURE_PLAN.md`, `CURRENT_STAGE.md`, `OBJECTIVES.md` and `PROGRESS_REPORT.md` in this directory, plus `tools/directional_lightmap/bake.py` and `tools/directional_lightmap/charts.py`. They retain their entry hashes. Existing build output, research and unrelated work stayed outside this commit.

## Disk Cleanup

| C: capacity | Bytes | GiB |
| --- | ---: | ---: |
| Task entry | 43,518,824,448 | 40.530 |
| Before telemetry compression | 43,470,295,040 | 40.485 |
| After telemetry compression | 43,478,994,944 | 40.493 |
| Post-publication closeout | 43,468,845,056 | 40.484 |

The final sample was taken at 2026-12-27T16:05:22.327006+00:00. [Lossless compression of four new single-link telemetry CSVs](../../../logs/pre_editor/gameplay-g2/allocation-publicationsmoke.json) reclaimed **8,699,904 allocated bytes (8.30 MiB)** with unchanged hashes. The volume-wide change of -47.66 MiB also reflects the new recovery delta, local evidence, Git objects and other volume activity. Only 0.48 GiB remains above the 40 GiB study entry guard. The 35 GiB running guard and 20 GiB absolute floor remain in force.

| Retained worktree | Branch | Final HEAD |
| --- | --- | --- |
| `C:/dev/GEngine` | `feature/imgui_editor` | `2829cfa7fa9e22e096c5b72ab1fd4e9ce5100aef` |
| `C:/dev/GEngine-physics` | `physics/refactor` | `89030282c1b2fd21a55eae2934e7f080eff7950d` |
| `C:/dev/GEngine-pre-editor` | `pre-editor/refactor` | `6a2295d5d3c8dd39dfa6de72f7eb9aeb081f8f31` |
| `C:/dev/GEngine-rendering` | `rendering/refactor` | `9995074e7af161db76c5bf79a5ede030702fb4ca` |

No worktrees were removed. No salvage was necessary (0 bytes). No accepted resources, research, solver data or recovery dependencies were removed. The external SSD was untouched.

**STOP.** The authorized G2 checkpoint publication is complete. Stage 3C remains open and Phase 43 remains unapproved.
