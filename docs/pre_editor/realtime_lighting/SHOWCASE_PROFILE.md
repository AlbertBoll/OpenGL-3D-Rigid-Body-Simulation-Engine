# Open the integrated Showcase

Use the ordinary Visual Studio **GEngineEditor** target in **Release x64**. The [repository setup](../../../README.md#build-and-run-the-standalone-editor-in-visual-studio) covers Premake, Jolt and the locally packed AgX table. Keep the external project, its 79 scenes, textures, lighting and static visibility data together. No lighting generation is required.

## Match the project and profile

The [profile](Showcase/GEngine%20Showcase.geproject.editor.json) matches project ID `c1a04ce5d1a40001`. Keep **GEngine Showcase.geproject.editor.json** beside **GEngine Showcase.geproject**. With `startupSandbox` set to `true`, each project open creates an editable **Untitled Sandbox** in memory. The camera, axes, construction grid and inspection light belong to the Editor. Nothing is written to the scene library until you save.

Use the [ordinary Stage 3B Release](GLOBAL_SHADOW_FILTER_REMEDIATION_REPORT.md). The profile keeps the 1920 × 1080 viewport and compact preference. The descriptor retains its original startup scene. Choose one startup policy per profile, either `startupSandbox` or `startupScene`. An explicit scene request takes precedence. Projects without an Editor override keep their authored startup scene.

## Author a scene

The Content Browser opens at **Engine Content / Basic Shapes**. Drag a shape onto the grid or choose **Lights** to place a light. Expand **Project Assets** to find Models, Materials, Textures and Scenes. Drop a model to place an instance, or drop a material on a compatible mesh. **Save** (Ctrl+S) asks for a name on first use. **Save As** (Ctrl+Shift+S) writes a new file under **Project Assets / Scenes**. Use a new name to keep existing files intact.

**New Scene** (Ctrl+N) makes another empty Sandbox. The profile's `startupFolder` pins **Project Assets / Scenes / Showcase** to the browser toolbar. Double-click a scene, choose **Open Scene** from its menu, drag its card onto the viewport, or use **File → Open Scene** (Ctrl+O). Each opens the complete document. Save, discard or cancel when prompted about unsaved edits.

### Set shadows

Enable **Cast Shadow** on a light. In **World Settings → Rendering → Shadow Filter**, choose **PCF**, **Contact Hardening** or **Hard** to change all lights set to **Use World**. **Per Light** restores their original filters. New lights start with Profile in this mode. Contact Hardening needs a nonzero source angle for a Directional light or a nonzero source radius for a Point or Spot light.

In Properties, choose a **Force** option to keep one light independent. **Effective filter** shows the result. **Advanced → Submitted filter** reports the filter sent for an active shadow map. Choose **Use World** to follow later world changes again.

## Restore a missing project profile

The existing project already has this file. On a fresh checkout with a restored copy of the same project, run the following from the repository root to supply a missing profile. It checks the archived descriptor and profile hashes and preserves an existing local profile.

```powershell
$project = 'C:\dev\GEngine-LocalProjects\GEngineShowcase\GEngine Showcase.geproject'
$source = 'docs\pre_editor\realtime_lighting\Showcase\GEngine Showcase.geproject.editor.json'
$target = "$project.editor.json"
$expected = 'ad7ec5664bf494509acbddf07cca523d1bf88f2d06d29cd76219f988e955cf90'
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

The [checkpoint manifest](../../../pre-editor-checkpoints/stage-3b-integrated-checkpoint.json) records source, runtime and external project identities. The [Owner record](../active/STAGE_3B_INTEGRATED_OWNER_ACCEPTANCE_01.json) distinguishes the historical builds and the final correction. Earlier reports describe their original candidates. References to private executables, generated solutions, logs, images, comparison viewers, research scripts and local assets in those reports are local evidence paths. Those files are outside the development checkpoint.
