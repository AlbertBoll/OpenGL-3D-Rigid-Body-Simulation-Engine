"""Make an independent, editable Bistro from the Stage 4A control and measured room capture."""

import argparse
import hashlib
import json
from pathlib import Path
import shutil


ROOT = Path(__file__).resolve().parents[3]
ARCHIVE = ROOT / "runtime/Phase43-RealismShowcase"
CONTROL = Path("Assets/Scenes/Bistro Interior - IBL Showcase.gescene")
ENVIRONMENT = Path("Assets/Environments/Bistro Dining Room/Bistro Dining Room.geenvironment")
SCENE = Path("Assets/Scenes/Bistro Interior - Box Projected Reflections.gescene")
PROJECT = "Bistro Stage 4B.geproject"


def verified(path, expected):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != expected:
        raise ValueError(f"Input differs from the measured capture: {path}")
    return data


def write_json(path, value):
    with path.open("x", encoding="utf8", newline="\n") as stream:
        json.dump(value, stream, ensure_ascii=False, separators=(",", ":"))
        stream.write("\n")


def prepare(destination):
    if destination.is_relative_to(ARCHIVE):
        raise ValueError("Choose a new project directory outside the archived showcase")
    pins = json.loads((ROOT / "logs/pre_editor/phase-43/remediation-01/showcase-inputs.json").read_bytes())
    control = verified(ARCHIVE / CONTROL, pins["controlScene"])
    scene = json.loads(control)
    project = json.loads(verified(ARCHIVE / "Bistro Realism Showcase.geproject", pins["projectSha256"]))
    env = json.loads(verified(ARCHIVE / ENVIRONMENT, pins["environment"]))
    verified(ARCHIVE / env["source"].removeprefix("project://"), pins["panorama"])
    if env["revision"] != pins["panorama"] or scene["view"]["iblIntensity"] != 0.16:
        raise ValueError("Room source or original capture normalization changed")

    # Use the measured capture geometry, independently of subsequent edits to the archived scene.
    capture = json.loads((ROOT / "logs/pre_editor/phase-43/visual-probe-01/directional-comparison/results.json").read_bytes())
    center, half = capture["probeCenter"], capture["boxHalfExtent"]
    scene["view"]["localLightingProbe"] = {
        "environment": {"id": env["id"], "uri": "project://" + ENVIRONMENT.as_posix()},
        "captureRevision": env["revision"], "captureGain": 0.16,
        "origin": center, "minimum": [x - r for x, r in zip(center, half)],
        "maximum": [x + r for x, r in zip(center, half)],
        "blendDistance": capture["edgeBlendWidth"], "enabled": True,
        "localSpecular": True, "localDiffuse": False, "boxProjection": True,
    }
    scene["sceneId"] = "4b7fdf5af7de4a90"
    project.update(projectId="4b975735ca4b4c80", name="Bistro Stage 4B", startupScene="project://" + SCENE.as_posix())
    destination.mkdir(parents=True, exist_ok=False)
    shutil.copytree(ARCHIVE / "Assets", destination / "Assets",
                    ignore=shutil.ignore_patterns("*.gescene"))
    (destination / CONTROL).write_bytes(control)
    write_json(destination / SCENE, scene)
    write_json(destination / PROJECT, project)
    return destination / PROJECT


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path, nargs="?", default=ROOT / "runtime/Stage4B-Bistro")
    print(prepare(parser.parse_args().destination.resolve()))
