"""Prepare the isolated Bistro bar and floor candidate from the published Stage 4C project."""
import gzip
import hashlib
import json
from pathlib import Path
import shutil
import sys


ROOT = Path(__file__).resolve().parents[4]
SOURCE = ROOT / "runtime/Stage4C-Integrated-Showcases/Bistro Interior"
DESTINATION = ROOT / "runtime/Stage4D-Bistro-Bar"
PROJECT = "Bistro Interior Stage 4C.geproject"
SCENE = Path("Assets/Scenes/Bistro Interior - Spatial Diffuse.gescene")


def digest(path):
    with path.open("rb") as stream:
        value = hashlib.sha256()
        for block in iter(lambda: stream.read(1 << 20), b""):
            value.update(block)
        return value.hexdigest()


def prepare(destination):
    with gzip.open(ROOT / "docs/pre_editor/stage_4a/reference-inputs.json.gz", "rt", encoding="utf8") as stream:
        files = json.load(stream)["bistro"]["files"]
    for name, expected in files.items():
        if digest(SOURCE / name) != expected:
            raise ValueError(f"Cycles input changed: {name}")
    scene = json.loads((SOURCE / SCENE).read_bytes())
    probe = scene["view"]["localLightingProbe"]
    environment = SOURCE / probe["environment"]["uri"].removeprefix("project://")
    panorama = SOURCE / json.loads(environment.read_bytes())["source"].removeprefix("project://")
    expected = {
        SOURCE / PROJECT: "05e9925701ce630f84611f6152eeb428053875ba139eb19dc69ba91d37c5e57e",
        SOURCE / SCENE: "ba864a7d09fb629c2722bc64e4bacd90618787bb73508fa237ac14c6f8620e07",
        environment: "3db50698a92758f3ee79af707fe99e20a2cff48bdbcdccd63f628443b6b77d5c",
        panorama: probe["captureRevision"],
    }
    for path, pin in expected.items():
        if digest(path) != pin:
            raise ValueError(f"Published input changed: {path}")
    destination = destination.resolve()
    if destination.is_relative_to(SOURCE):
        raise ValueError("Choose an independent destination")
    destination.mkdir(parents=True, exist_ok=False)
    shutil.copytree(SOURCE / "Assets", destination / "Assets")
    shutil.copyfile(SOURCE / PROJECT, destination / PROJECT)
    # Keep the measured capture position. Include the bar front and bucket with
    # the original 0.5 m fade before the wall behind the counter.
    probe["maximum"][0] = 7.25
    probe["minimum"][2] = -6.15
    (destination / SCENE).write_bytes((json.dumps(scene, ensure_ascii=False, separators=(",", ":")) + "\n").encode("utf8"))
    return destination / PROJECT


if __name__ == "__main__":
    print(prepare(Path(sys.argv[1]) if len(sys.argv) > 1 else DESTINATION))
