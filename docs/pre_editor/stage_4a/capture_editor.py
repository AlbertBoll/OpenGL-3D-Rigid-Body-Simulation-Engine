"""Capture the two authored IBL views in the published Editor, in a private profile."""
import argparse
import ctypes
from ctypes import wintypes
import gzip
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
from rbs_editor_capture import capture_visible_client, user, window_for

TITLES = {"sponza": "Sponza Day", "bistro": "Bistro Interior"}
SOURCE = ROOT / "runtime/tmp/phase43-reference-02/Showcase"
CANONICAL = Path("C:/dev/GEngine-LocalProjects/RenderingShowcase")
EXE = ROOT / "bin/Release/GEngineEditor/GEngineEditor.exe"


def digest(path):
    with path.open("rb") as stream:
        value = hashlib.sha256()
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            value.update(block)
    return value.hexdigest()


def prepare(project, source_root, pins):
    # Isolate writable descriptors from the retained project. The Editor only
    # reads the source payloads. Its caches, logs and preferences are private.
    (project / "Assets").mkdir()
    for key, title in TITLES.items():
        expected = pins[key]
        for name, sha in expected["files"].items():
            assert digest(source_root / name) == sha, name
        (project / (title + ".geproject")).write_bytes(expected["descriptorUTF8"].encode("utf8"))
    for source in (source_root / "Assets").rglob("*"):
        target = project / source.relative_to(source_root)
        if source.is_dir():
            target.mkdir(exist_ok=True)
        elif source.suffix.lower() in {".glb", ".png", ".bmp", ".hdr", ".jpg"}:
            os.link(source, target)
        else:
            shutil.copyfile(source, target)


def capture(key, project, prefs, out, mode, pins):
    title = TITLES[key]
    descriptor = project / (title + ".geproject")
    scene = project / "Assets/Scenes" / (title + " - IBL Showcase.gescene")
    source = pins[key]
    assert digest(scene) == source["sceneSha256"] and digest(descriptor) == source["descriptorSha256"]
    if mode != "combined":
        variant = json.loads(scene.read_bytes())
        if mode == "direct":
            # An unchecked IBL box selects the old ambient fallback.
            assert variant["view"]["iblEnabled"]
            variant["view"].update(iblIntensity=0.0, skyIntensity=0.0)
        elif mode == "environment":
            # Keep authored energy present so the Editor does not install its
            # inspection light. Black radiance contributes exactly zero.
            for e in variant["entities"]:
                if "light" in e:
                    e["light"]["color"] = [0.0, 0.0, 0.0]
        else:
            raise ValueError(mode)
        variant_name = "environment black" if mode == "environment" else mode
        scene = scene.with_name(scene.stem + " Stage4A " + variant_name + ".gescene")
        descriptor_data = json.loads(descriptor.read_bytes())
        descriptor_data["startupScene"] = "project://Assets/Scenes/" + scene.name
        descriptor = descriptor.with_name(title + " Stage4A " + variant_name + ".geproject")
        for path, data in ((scene, variant), (descriptor, descriptor_data)):
            if path.exists():
                assert json.loads(path.read_bytes()) == data
            else:
                with path.open("x", encoding="utf8") as stream:
                    json.dump(data, stream, ensure_ascii=False)
        key += "-" + mode
    for name, contents in pins["editorProfile"].items():
        (prefs / name).write_bytes(contents.encode("utf8"))
    (prefs / "scene-views.txt").write_text('2 0 1 0 0\n"" ""\n0 0 0 2 100 1 1920 1080\n0 0 10 0 0 0 1 0 0 0 0 0 10 0 10\n')
    profile = prefs.parents[3]
    trace = out / (key + "-opening.csv")
    env = {k: v for k, v in os.environ.items() if not k.startswith(("GENGINE_", "GE43_", "JPH_"))}
    env.update(USERPROFILE=str(profile), LOCALAPPDATA=str(prefs.parents[1]), TEMP=str(profile / "Temp"),
               TMP=str(profile / "Temp"), GENGINE_ASSET_ROOT=str(ROOT / "bin/Release/assets"),
               GENGINE_REVIEW_LOADING_TRACE=str(trace))
    record = dict(mode=mode, originalSceneSHA256=source["sceneSha256"],
                  executableSHA256=digest(EXE), descriptorSHA256=digest(descriptor),
                  sceneSHA256=digest(scene), primary=source["camera"],
                  preferences={p: digest(prefs / p) for p in ("display.txt", "imgui.ini", "ui-scale.txt", "scene-views.txt")})
    if mode == "environment":
        record["analyticIsolation"] = "black-radiance-preserve-authored-energy"
    handle = None
    with (out / (key + "-editor.log")).open("xb") as log:
        app = subprocess.Popen([str(EXE), "--project", str(descriptor)], env=env, cwd=profile,
                               stdout=log, stderr=log, creationflags=subprocess.CREATE_NO_WINDOW)
        try:
            until = time.monotonic() + 240
            while time.monotonic() < until and app.poll() is None:
                if not handle:
                    handle = window_for(app.pid)
                    if handle:
                        user.ShowWindow(handle, 9)
                        user.SetWindowLongW(handle, -16, (user.GetWindowLongW(handle, -16) & ~0x00cf0000) | 0x80000000)
                        user.SetWindowPos(handle, wintypes.HWND(-1), 0, 0, 1920, 1080, 0x60)
                marks = trace.read_text(errors="replace").splitlines() if trace.exists() else []
                if any("refused-or-cancelled" in m for m in marks):
                    raise RuntimeError("Scene opening refused")
                if handle and any(m.startswith("mark,scene-presented,") and m.endswith(scene.name) for m in marks):
                    break
                time.sleep(.25)
            else:
                raise RuntimeError(f"Scene presentation unavailable (exit {app.poll()})")
            time.sleep(1)
            rect = wintypes.RECT()
            user.GetClientRect(handle, ctypes.byref(rect))
            assert (rect.right, rect.bottom) == (1920, 1080)
            image = out / (key + "-editor.png")
            until = time.monotonic() + 20
            while time.monotonic() < until:
                caller = ctypes.windll.kernel32.GetCurrentThreadId()
                threads = {user.GetWindowThreadProcessId(w, None) for w in (handle, user.GetForegroundWindow()) if w}
                attached = [t for t in threads if t != caller and user.AttachThreadInput(caller, t, True)]
                try:
                    user.BringWindowToTop(handle)
                    user.SetForegroundWindow(handle)
                    if user.GetForegroundWindow() == handle:
                        capture_visible_client(handle, image, settle=False)
                        break
                finally:
                    for thread in attached:
                        user.AttachThreadInput(caller, thread, False)
                time.sleep(.4)
            else:
                raise RuntimeError("Private Editor window could not be brought to the foreground")
            record.update(client=[rect.right, rect.bottom], dpi=user.GetDpiForWindow(handle),
                          imageSHA256=digest(image), draws=[m for m in marks if m.startswith("draw-size,")][-1:])
        finally:
            if handle and app.poll() is None:
                user.PostMessageW(handle, 0x10, 0, 0)
            try:
                app.wait(timeout=20)
            except subprocess.TimeoutExpired:
                app.terminate()
                app.wait(timeout=10)
                record["forcedClose"] = True
            record.update(exit=app.returncode, sceneAfter=digest(scene), descriptorAfter=digest(descriptor),
                          savedView=(prefs / "scene-views.txt").read_text())
            (out / (key + "-editor.json")).write_text(json.dumps(record, indent=2))
    assert record["exit"] == 0 and "forcedClose" not in record
    assert record["sceneAfter"] == record["sceneSHA256"] and record["descriptorAfter"] == record["descriptorSHA256"]


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("out", type=Path)
    parser.add_argument("scratch", type=Path)
    parser.add_argument("--project", type=Path, default=SOURCE if SOURCE.is_dir() else CANONICAL)
    views = [f"{k}/{m}" for k in TITLES for m in ("combined", "direct", "environment")]
    parser.add_argument("--views", nargs="+", choices=views, default=views)
    parser.add_argument("--reuse-scratch", action="store_true", help="Reuse this recipe's private project and derived cache.")
    args = parser.parse_args()
    out, scratch = args.out.resolve(), args.scratch.resolve()
    assert out.is_relative_to(ROOT / "logs/pre_editor/phase-42") and scratch.is_relative_to(ROOT / "runtime/tmp")
    with gzip.open(Path(__file__).with_name("reference-inputs.json.gz"), "rt", encoding="utf8") as stream:
        pins = json.load(stream)
    checkpoint = json.loads((ROOT / "pre-editor-checkpoints/phase-42-remediation-stage-3e.json").read_bytes())
    assert digest(EXE) == checkpoint["reviewedReleaseSha256"] == "998c3bfd045cfcae3549e2b5d508f809240778e1dd4b68effcfcddc067f9fa83"
    receipt_path = ROOT / "logs/pre_editor/stage-3e/publication-01/publication-receipt.json"
    if receipt_path.is_file():
        receipt = json.loads(receipt_path.read_bytes())
        assert receipt["commit"] == "096c09ab26885f885942c7b91050c91109ae8c64"
        assert receipt["installedExecutableSha256"] == checkpoint["reviewedReleaseSha256"]
    out.mkdir(parents=True, exist_ok=False)
    project = scratch / "Showcase"
    profile = scratch / "Profile"
    prefs = profile / "AppData/Local/GEngine/Editor"
    if args.reuse_scratch:
        assert scratch.parent == ROOT / "runtime/tmp" and scratch.name.startswith("stage-4a-")
        assert prefs.is_dir() and all(digest(project / (title + ".geproject")) ==
                                      pins[key]["descriptorSha256"] for key, title in TITLES.items())
    else:
        scratch.mkdir(parents=True, exist_ok=False)
        project.mkdir()
        prepare(project, args.project.resolve(), pins)
        prefs.mkdir(parents=True)
        for name in ("Temp", "Documents", "Desktop", "Pictures", "Downloads"):
            (profile / name).mkdir()
    for view in args.views:
        key, mode = view.split("/")
        capture(key, project, prefs, out, mode, pins)
        print(key, mode, "captured", flush=True)
