# Open the integrated Showcase

Use the ordinary Visual Studio **GEngineEditor** target in **Release x64**. The [repository setup](../../../README.md#build-and-run-the-standalone-editor-in-visual-studio) covers Premake, Jolt and the locally packed AgX table. Keep the external project, its 79 scenes, textures, lighting and static visibility data together. No lighting generation is required.

## Match the project and profile

The [profile](Showcase/GEngine%20Showcase.geproject.editor.json) is an exact copy for the reviewed project ID `c1a04ce5d1a40001`. Keep the filename **GEngine Showcase.geproject.editor.json** alongside **GEngine Showcase.geproject**. The profile selects Bistro Day and a 1920 × 1080 viewport. Compact visibility remains subject to capability, compatibility and memory checks. It leaves the descriptor's original startup scene intact. Other projects retain their own settings.

The existing project already has this file. On a fresh checkout with a restored copy of the same project, run the following from the repository root to supply a missing profile. It checks the archived descriptor and profile hashes and preserves an existing local profile.

```powershell
$project = 'C:\dev\GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject'
$source = 'docs\pre_editor\realtime_lighting\Showcase\GEngine Showcase.geproject.editor.json'
$target = "$project.editor.json"
$expected = 'b6295caff7f7ee94087a9c75bd04ce89251b51cdf94cd017c3bd898ab78b0ab8'
if ((Get-FileHash -LiteralPath $project).Hash -ne '2e40a02663aa89d3a0792553d9fd77815096477852b8d03b2bcb867c0f6ce039') {
    throw 'Check the project against the reviewed descriptor before restoring its profile.'
}
if ((Get-FileHash -LiteralPath $source).Hash -ne $expected) { throw 'Check the source profile.' }
if (-not (Test-Path -LiteralPath $target)) {
    [System.IO.File]::Copy((Resolve-Path -LiteralPath $source).Path, $target, $false)
}
if ((Get-FileHash -LiteralPath $target).Hash -ne $expected) { throw 'Local profile differs and was preserved.' }
```

## Launch

Open the generated solution, build and use F5 or Ctrl+F5. Select the external project in the project browser. The [convenience launcher](../../../Open-GEngine-Showcase.cmd) passes the same descriptor to the same executable for the default sibling directory layout. The Editor loads saved VSync and frame-limit preferences from the user profile. Contact Hardening was selected in the review session. The authored Day file retains Per Light.

The [checkpoint manifest](../../../pre-editor-checkpoints/stage-3a-integrated-checkpoint.json) records source, runtime and external project identities. The [Owner record](../active/STAGE_3A_INTEGRATED_OWNER_ACCEPTANCE_01.json) identifies the reviewed executable. Earlier reports describe their original candidates. References to private executables, generated solutions, logs, images, comparison viewers, research scripts and local assets in those reports are local evidence paths. Those files are outside the development checkpoint.
