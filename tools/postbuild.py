"""Copy optional application overlays and verify the checked-in Windows runtime."""

from pathlib import Path, PurePosixPath
import filecmp
import hashlib
import json
import os
import shutil
import stat
import subprocess
import sys
import tempfile

from build_paths import output_root


# The bundled import library names this DLL in both configurations. Keep the
# existing tracked Editor copy as the source; never discover it through PATH.
ASSIMP_RUNTIME_SOURCE = "bin/Release/GEngineEditor/assimp-vc140-mt.dll"
ASSIMP_RUNTIME_SHA256 = "eb1afc667fc94b961be3a3c058960cbbedbcdf6d850fbb9395b22771e3f7411b"
ASSIMP_IMPORT_LIBRARY_SHA256 = "d6e82cad3f705ce86bf3da2f472461d183c39d1e4a86559df587143a10d33d0a"
EDITOR_ASSIMP_REVISION = "19769eef8b9612a82fdb55c245db871476e7f178"
EDITOR_ASSIMP_SOURCE_SHA256 = "0fc30923b00d8e41db4701bd382ad93fdf45b4e4828411c32542485a640bab6f"


def build_packaged_editor_decoder(archive, build, notices):
    """Build the two admitted legacy readers with the Release static CRT."""
    import re
    import tarfile

    digest = hashlib.sha256()
    with archive.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    if digest.hexdigest() != EDITOR_ASSIMP_SOURCE_SHA256:
        raise ValueError("The Assimp source archive must match upstream v3.3 at " + EDITOR_ASSIMP_REVISION)
    src = build / "source"
    with tarfile.open(archive, "r:gz") as source:
        for member in source:
            parts = PurePosixPath(member.name).parts
            if len(parts) < 2 or parts[1] in ("test", "doc", "samples", "port", ".github"):
                continue
            if parts[0] != "assimp-" + EDITOR_ASSIMP_REVISION or ".." in parts or not (member.isfile() or member.isdir()):
                raise ValueError("Unexpected path in pinned Assimp archive")
            target = src.joinpath(*parts[1:])
            if member.isdir():
                target.mkdir(parents=True, exist_ok=True)
            else:
                target.parent.mkdir(parents=True, exist_ok=True)
                with source.extractfile(member) as reader, target.open("xb") as writer:
                    shutil.copyfileobj(reader, writer)

    # Use the VS2022 CMake 3.x installation. Upstream 3.3's zlib uses CMP0048 OLD.
    where = Path(os.environ["ProgramFiles(x86)"]) / "Microsoft Visual Studio/Installer/vswhere.exe"
    cmake = subprocess.check_output([str(where), "-latest", "-version", "[17.0,18.0)", "-products", "*",
        "-find", r"Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"], text=True).strip()
    if not cmake:
        raise RuntimeError("Packaging requires the CMake component of Visual Studio 2022.")
    out = build / "objects"
    importers = re.findall(r"^ADD_ASSIMP_IMPORTER\(\s*(\w+)", (src / "code/CMakeLists.txt").read_text(), re.M)
    if not {"FBX", "OBJ"}.issubset(importers):
        raise ValueError("Pinned Assimp sources lack the Editor's FBX and OBJ readers.")
    subprocess.run([cmake, "-S", str(src), "-B", str(out), "-G", "Visual Studio 17 2022", "-A", "x64",
        "-DCMAKE_POLICY_DEFAULT_CMP0091=NEW", "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded",
        "-DLIBRARY_SUFFIX=-vc140-mt", "-DASSIMP_BUILD_ZLIB=ON", "-DASSIMP_BUILD_ASSIMP_TOOLS=OFF",
        "-DASSIMP_BUILD_SAMPLES=OFF", "-DASSIMP_BUILD_TESTS=OFF", "-DASSIMP_NO_EXPORT=ON",
        *["-DASSIMP_BUILD_" + name + "_IMPORTER=OFF" for name in importers if name not in ("FBX", "OBJ")]], check=True)
    subprocess.run([cmake, "--build", str(out), "--target", "assimp", "--config", "Release", "--",
        "/m:2", "/p:CL_MPCount=3", "/v:minimal"], check=True)
    for name in ("LICENSE", "contrib/openddlparser/LICENSE", "contrib/poly2tri/LICENSE",
                 "contrib/clipper/License.txt", "contrib/rapidjson/license.txt", "contrib/zlib/README"):
        dest = notices / "Assimp" / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src / name, dest)
    return out / "code/Release/assimp-vc140-mt.dll"


def package_editor(destination, archive, asset_library):
    """Build the Editor dependency graph and assemble a new Release installation."""
    from rendering_validation import toolchain

    repo = Path(__file__).resolve().parents[1]
    release = repo / "bin/Release"
    destination = Path(destination).resolve()
    if destination.exists():
        raise FileExistsError(f"Choose an unused Editor installation path: {destination}")
    archive = Path(archive).resolve(strict=True)
    library = Path(asset_library).resolve(strict=True)
    manifest = json.loads((repo / "tools/runtime_assets.json").read_bytes())
    include = manifest["editor_package"]
    template_key = "Templates/Sandbox/template.json"
    seed = json.loads((repo / manifest["files"][template_key]).read_bytes())
    profile = seed.pop("distributionProfile")
    if set(profile) != {"installedImages", "materials", "entityNames"}:
        raise ValueError("The Sandbox distribution profile is incomplete.")
    seed.update(profile)
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=destination.parent, prefix="ge-package-") as work:
        temporary = Path(work)
        package = temporary / "install"
        app = package / "application"
        app.mkdir(parents=True)
        # Give each referenced project its own fresh intermediates and products.
        # A cached ordinary archive may have come from a diagnostic build.
        props = temporary / "delivery.props"
        props.write_text(
            '<Project xmlns="http://schemas.microsoft.com/developer/msbuild/2003"><PropertyGroup>'
            '<IntDir>$(MSBuildThisFileDirectory)obj\\$(MSBuildProjectName)\\</IntDir>'
            '<OutDir>$(MSBuildThisFileDirectory)bin\\$(MSBuildProjectName)\\</OutDir>'
            '</PropertyGroup></Project>', encoding="utf-8")
        env = {k:v for k,v in os.environ.items() if k.upper() not in
               {"CL", "_CL_", "LINK", "_LINK_", "INTDIR", "OUTDIR", "FORCEIMPORTAFTERCPPTARGETS"}}
        subprocess.run([repo/"vendor/bin/premake/premake5.exe", "--with-jolt", "vs2022"], cwd=repo, env=env, check=True)
        msbuild, _ = toolchain()
        subprocess.run([msbuild, repo/"GEngineEditor/GEngineEditor.vcxproj", "/t:Build", "/m:2", "/nr:false",
            "/p:Configuration=Release", "/p:Platform=x64", "/p:BuildProjectReferences=true",
            "/p:MultiProcessorCompilation=true", "/p:CL_MPCount=3", "/v:minimal",
            "/p:ForceImportBeforeCppTargets="+str(props)], cwd=repo, env=env, check=True)
        shutil.copyfile(temporary/"bin/GEngineEditor/GEngineEditor.exe", app/"GEngineEditor.exe")
        for name in ("SDL2.dll", "SDL2_ttf.dll"):
            shutil.copyfile(release / "GEngineEditor" / name, app / name)
        notices = package / "licenses"
        decoder = build_packaged_editor_decoder(archive, temporary / "decoder", notices)
        shutil.copyfile(decoder, app / decoder.name)
        for title, license_path in include["notices"].items():
            shutil.copyfile(repo / license_path, notices / (title + ".txt"))
        keys = set(include["files"]) | set(manifest["startup"]["GEngineEditor"])
        keys.update(key for key in manifest["files"] if key.startswith(tuple(include["prefixes"])))
        if not keys <= manifest["files"].keys():
            raise ValueError("Editor package references an undeclared runtime asset.")
        for key in sorted(keys - {template_key}):
            dest = package / "assets" / key
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(repo / manifest["files"][key], dest)
        startup = package / "assets/startup/GEngineEditor.txt"
        startup.parent.mkdir(parents=True, exist_ok=True)
        startup.write_bytes(("GENGINE_STARTUP_ASSETS_V1 GEngineEditor\n" +
            "\n".join(manifest["startup"]["GEngineEditor"])+"\n").encode("utf-8"))
        def copy_verified_image(key, credit):
            source = (library / credit["libraryPath"]).resolve(strict=True)
            dest = (package / "assets" / key).resolve()
            if not source.is_relative_to(library) or not dest.is_relative_to(package / "assets") or dest.exists():
                raise ValueError("Invalid installed image source or destination: " + key)
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, dest)
            if hashlib.sha256(dest.read_bytes()).hexdigest() != credit["sha256"]:
                raise ValueError("Shared texture content changed: " + str(source))
        for item in seed["installedImages"]:
            copy_verified_image(item["source"], item["credit"])
        for cube in include["cubemaps"]:
            for face in cube["faces"]:
                copy_verified_image(face["install"], face)
        credits = {
            "surfaces": [item["credit"] for item in seed["installedImages"]],
            "skies": include["cubemaps"],
            "licenseURL": "https://polyhaven.com/license"
        }
        (notices / "Poly Haven.json").write_text(json.dumps(credits, indent=2) + "\n", encoding="utf-8")
        (package / "assets" / template_key).write_text(json.dumps(seed, indent=2) + "\n", encoding="utf-8")
        package.rename(destination)
    print("Packaged Release x64 GEngineEditor at " + str(destination))


def stage_assimp_runtime(repo, destination):
    """Repair the selected consumer's app-local Assimp closure, or fail build."""
    repo, destination = Path(repo).resolve(), Path(destination).resolve()
    source = repo / ASSIMP_RUNTIME_SOURCE
    library = repo / "external/assimp/lib/assimp.lib"
    target = destination / source.name
    temporary = target.with_name(target.name + f".{os.getpid()}.stage-tmp")
    try:
        for path, expected in ((source, ASSIMP_RUNTIME_SHA256), (library, ASSIMP_IMPORT_LIBRARY_SHA256)):
            if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
                raise RuntimeError(f"Bundled Assimp identity mismatch: {path}. Restore the selected dependency and rebuild.")
        if not target.is_file() or hashlib.sha256(target.read_bytes()).hexdigest() != ASSIMP_RUNTIME_SHA256:
            destination.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, temporary)
            # The checked-in reference can belong to a read-only installation.
            temporary.chmod(stat.S_IWRITE | stat.S_IREAD)
            if hashlib.sha256(temporary.read_bytes()).hexdigest() != ASSIMP_RUNTIME_SHA256:
                raise RuntimeError(f"Assimp staging verification failed: {source} -> {target}")
            os.replace(temporary, target)
    except OSError as error:
        raise RuntimeError(f"Cannot stage bundled Assimp: {source} -> {target}: {error}. Restore the selected dependency or fix destination access and rebuild.") from error
    finally:
        if temporary.is_file():
            temporary.unlink()
    print(f"Assimp runtime verified: {source} -> {target}; SHA-256 {ASSIMP_RUNTIME_SHA256}", flush=True)


def runtime_dlls(config, project):
    names = [
        "SDL2.dll", "SDL2_ttf.dll", "assimp.dll",
        "fmod64.dll", "fmodL64.dll", "fmodstudio64.dll", "fmodstudioL64.dll",
        "libfreetype-6.dll", "zlib1.dll",
    ]
    if config == "Debug":
        names.append("assimp-vc140-mt.dll")
    else:
        names.extend(["assimp-vc143-mt.dll", "assimp-vc143-mtd.dll"])
        if project in ("GEngineEditor", "RigidBodySimulation"):
            names.append("assimp-vc140-mt.dll")
    return names


def profile_destination(repo, config, project, profile):
    """Only the admitted RBS qualification profile can redirect the ordinary pipeline."""
    if profile != 'phase27-qualification' or project != 'RigidBodySimulation' or config not in ('Debug', 'Release'):
        raise ValueError('Unsupported runtime build profile')
    repo = Path(repo).resolve()
    destination = repo / 'bin' / profile / config / project
    for path in (destination, *destination.parents):
        if path.exists() and (path.is_symlink() or
                getattr(path.lstat(), 'st_file_attributes', 0) & getattr(stat, 'FILE_ATTRIBUTE_REPARSE_POINT', 0)):
            raise ValueError('Runtime profile path has a reparse/symlink ancestor: ' + str(path))
        if path == repo:
            break
    if not destination.resolve().is_relative_to(repo):
        raise ValueError('Runtime profile escapes the workspace')
    return destination


def stage_profile_runtime(repo, config, destination):
    """Copy tracked third-party runtime prerequisites, never ordinary build products."""
    repo = Path(repo).resolve()
    names = runtime_dlls(config, 'RigidBodySimulation')
    sources = [repo / 'bin' / config / 'RigidBodySimulation' / name for name in names]
    relative = [source.relative_to(repo).as_posix() for source in sources]
    tracked = subprocess.check_output(['git', '--no-optional-locks', '-c', 'safe.directory='+repo.as_posix(),
        '-C', str(repo), 'ls-files', '-z', '--', *relative]).decode('utf-8').split('\0')
    if not set(relative) <= set(tracked):
        raise RuntimeError('Qualification runtime prerequisite must be a tracked DLL')
    destination.mkdir(parents=True, exist_ok=True)
    identities = {}
    for source in sources:
        if source.is_symlink() or not source.resolve().is_relative_to(repo):
            raise RuntimeError('Invalid runtime prerequisite source: '+str(source))
        expected = hashlib.sha256(source.read_bytes()).hexdigest()
        target = destination / source.name
        if not target.is_file() or hashlib.sha256(target.read_bytes()).hexdigest() != expected:
            temporary = target.with_name(target.name + f'.{os.getpid()}.stage-tmp')
            try:
                shutil.copy2(source, temporary)
                if hashlib.sha256(temporary.read_bytes()).hexdigest() != expected:
                    raise RuntimeError('Runtime prerequisite copy identity mismatch')
                os.replace(temporary, target)
            finally:
                if temporary.is_file(): temporary.unlink()
        identities[source.relative_to(repo).as_posix()] = expected
    # This describes copied dependency identities; it never establishes Physics qualification.
    data = (json.dumps(identities, indent=2)+'\n').encode('utf-8')
    record = destination / 'runtime-dependencies.json'
    if not record.exists() or record.read_bytes() != data:
        record.write_bytes(data)
    print(f'Qualification runtime copied/verified by SHA-256: {len(identities)} tracked DLLs', flush=True)



def stage_runtime_assets(repo, destination, *, link_media=False):
    """Separate graph invocations may verify the same destination concurrently."""
    destination = Path(destination)
    destination.parent.mkdir(parents=True, exist_ok=True)
    with (destination.parent / ("." + destination.name + ".lock")).open("a+b") as lock:
        lock.seek(0)
        if os.name == "nt":
            import msvcrt
            msvcrt.locking(lock.fileno(), msvcrt.LK_LOCK, 1)
        else:
            import fcntl
            fcntl.flock(lock.fileno(), fcntl.LOCK_EX)
        _verify_runtime_assets(repo, destination, link_media=link_media)


def _verify_runtime_assets(repo, destination, *, link_media=False):
    repo, destination = Path(repo).resolve(), Path(destination).resolve()
    manifest = repo / "tools/runtime_assets.json"
    try:
        package = json.loads(manifest.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        raise RuntimeError(f"Cannot read runtime asset manifest {manifest}: {error}") from error

    def relative(value):
        path = PurePosixPath(value)
        if not value or path.is_absolute() or ".." in path.parts or ":" in value or "\\" in value or path.as_posix() != value:
            raise RuntimeError(f"Invalid runtime asset manifest path: {value!r}")
        return path

    if package.get("schema") != 1 or set(package.get("startup", {})) != {"GEngineEditor", "RigidBodySimulation", "Breakout", "RayTracing"}:
        raise RuntimeError(f"Invalid runtime asset package schema/profiles: {manifest}")
    files = package["files"]
    if not files:
        raise RuntimeError(f"Empty runtime asset manifest: {manifest}")
    for name, source_name in files.items():
        relative(name)
        source = repo / relative(source_name)
        if not source.resolve().is_relative_to(repo) or not source.is_file():
            raise RuntimeError(f"Missing runtime staging source: {source}; resource {name}; destination {destination}. Restore that tracked asset and rebuild.")
    for application, required in package["startup"].items():
        if not required or len(set(required)) != len(required) or not set(required) <= files.keys():
            raise RuntimeError(f"Invalid startup asset list for {application}: {manifest}")

    copied = 0
    for name, source_name in files.items():
        source, target = repo / source_name, destination / name
        temporary = target.with_name(target.name + f".{os.getpid()}.stage-tmp")
        try:
            if link_media and name.split("/", 1)[0] in {"Images", "AnimatedModels", "Models", "Audio"}:
                if target.is_file() and target.samefile(source):
                    continue
                target.parent.mkdir(parents=True, exist_ok=True)
                try:
                    os.link(source, temporary)
                except OSError:
                    pass  # A filesystem without hard links uses the ordinary copy path.
                else:
                    os.replace(temporary, target)
                    continue
            info = source.stat()
            if target.is_file() and target.stat().st_size == info.st_size and target.stat().st_mtime_ns == info.st_mtime_ns:
                with source.open("rb") as left, target.open("rb") as right:
                    if all(block == right.read(len(block)) for block in iter(lambda: left.read(1024*1024), b"")):
                        continue
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, temporary)
            os.replace(temporary, target)
            copied += 1
        except OSError as error:
            raise RuntimeError(f"Runtime asset copy failed: {source} -> {target}: {error}. Fix access/disk space and rebuild.") from error
        finally:
            if temporary.is_file():
                temporary.unlink()
    for application, required in package["startup"].items():
        target = destination / "startup" / (application + ".txt")
        temporary = target.with_name(target.name + f".{os.getpid()}.stage-tmp")
        data = ("GENGINE_STARTUP_ASSETS_V1 " + application + "\n" + "\n".join(required) + "\n").encode("utf-8")
        try:
            if target.is_file() and target.read_bytes() == data:
                continue
            target.parent.mkdir(parents=True, exist_ok=True)
            temporary.write_bytes(data)
            os.replace(temporary, target)
        except OSError as error:
            raise RuntimeError(f"Cannot publish startup asset list for {application} at {target}: {error}") from error
        finally:
            if temporary.is_file():
                temporary.unlink()
    print(f"Runtime assets staged: {destination} ({len(files)} files; {copied} copied)", flush=True)


def stage_release_dlls(repo, destination, project):
    destination.mkdir(parents=True, exist_ok=True)
    for name in runtime_dlls("Release", project):
        if name == Path(ASSIMP_RUNTIME_SOURCE).name:
            continue  # stage_assimp_runtime verifies the pinned DLL and import library.
        source = repo / "bin/Release" / project / name
        target = destination / name
        if target.is_file() and filecmp.cmp(source, target, shallow=False):
            continue
        temporary = target.with_name(name + f".{os.getpid()}.stage-tmp")
        try:
            shutil.copyfile(source, temporary)
            os.replace(temporary, target)
        finally:
            temporary.unlink(missing_ok=True)


def main(project_dir, arguments):
    project_dir = Path(project_dir).resolve()
    args = dict(arg.split("=", 1) for arg in arguments)
    config = args.get("config", "Debug")
    project = args.get("prj", project_dir.name)
    if config not in ("Debug", "Release") or project != project_dir.name:
        raise ValueError("Expected config=Debug|Release and prj=" + project_dir.name)

    profile = args.get('profile')
    repo = project_dir.parent
    dest = (profile_destination(repo, config, project, profile) if profile is not None
            else output_root(repo, config) / project)
    private_release = os.name == "nt" and config == "Release" and profile is None
    if profile is not None:
        stage_profile_runtime(repo, config, dest)
    elif private_release:
        stage_release_dlls(repo, dest, project)
    sources = [project_dir / "PostBuildCopy"]
    windows = sys.platform == "win32"
    if windows:
        sources.append(project_dir / "PostBuildCopy_windows")

    for source in sources:
        if not source.exists():
            print("Optional post-build directory absent: " + str(source), flush=True)
            continue
        if windows:
            result = subprocess.run(["robocopy", str(source), str(dest), "/E", "/R:0", "/W:0"])
            # Robocopy codes 0-7 are successful; 8 and above indicate failure.
            if result.returncode >= 8:
                raise RuntimeError(f"robocopy failed ({result.returncode}): {source} -> {dest}")
        else:
            shutil.copytree(source, dest, dirs_exist_ok=True)

    if profile is not None or args.get("solution", "").lower() != "true":
        stage_runtime_assets(repo, dest.parent / "assets", link_media=private_release)

    if windows:
        if project in ("RigidBodySimulation", "GEngineEditor"):
            stage_assimp_runtime(repo, dest)
        missing = [name for name in runtime_dlls(config, project) if not (dest / name).is_file()]
        if missing:
            raise RuntimeError(
                f"Missing tracked runtime DLLs in {dest}: {', '.join(missing)}. "
                "Restore the repository baseline from its root with: "
                f"git restore --source=HEAD --worktree -- bin/{config}/{project}"
            )
        print(f"Runtime baseline verified: {config}/{project}", flush=True)


if __name__ == "__main__":
    import argparse
    if sys.argv[1:2] == ["--stage-shared"]:
        if len(sys.argv) != 3 or sys.argv[2] not in ("Debug", "Release"):
            raise ValueError("Expected --stage-shared Debug|Release")
        repository = Path(__file__).resolve().parents[1]
        config = sys.argv[2]
        stage_runtime_assets(repository, output_root(repository, config) / "assets",
                             link_media=os.name == "nt" and config == "Release")
        sys.exit(0)
    cli = argparse.ArgumentParser(description="Package the Release x64 standalone Editor.")
    cli.add_argument("--package-editor", type=Path, required=True, metavar="NEW_INSTALL_DIRECTORY")
    cli.add_argument("--assimp-source", type=Path, required=True, metavar="PINNED_V3_3_TAR_GZ")
    cli.add_argument("--asset-library", type=Path, default=Path("C:/dev/GEngineAssetLibrary"))
    options = cli.parse_args()
    package_editor(options.package_editor, options.assimp_source, options.asset_library)
