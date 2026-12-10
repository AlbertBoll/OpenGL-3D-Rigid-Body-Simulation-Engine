"""Install the three editable pilot scenes beside the pinned Showcase daylight controls."""
import hashlib
import json
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
PROJECT = Path("C:/dev/GEngine-LocalProjects/GEngineShowcase")
SCENES = {
    "Sponza/Atrium": ("sponza", "d142000000000201",
        "cfcef3f474f264d9a81af382a80414a6199b86ef951fc692862220f82b2cfc81"),
    "Bistro/Shaded Terrace": ("bistro", "d142000000000202",
        "1e0e0d02f8ad1396a1338c993a61a57de254ee0df4a25fd73ffa1382d9e91ed7"),
    "Bistro/Cafe Frontage": ("bistro", "d142000000000203",
        "369d3917fd8a729726f18fafea46d1fa40470f3d73e1d906030ac27fe41f7e73"),
}

def prepare(project, rooms):
    root = project / "Assets/Scenes"
    descriptor = json.loads((project/"GEngine Showcase.geproject").read_bytes())
    assert descriptor["projectId"] == "c1a04ce5d1a40001"
    members = {}
    for path in root.rglob("*.gescene"):
        key = json.loads(path.read_bytes())["sceneId"]
        members.setdefault(key,set()).add(path)
    prepared = []
    for name,(site,identifier,pin) in SCENES.items():
        source = root / (name + " - Daylight.gescene")
        data = source.read_bytes()
        if hashlib.sha256(data).hexdigest() != pin:
            raise ValueError(f"The daylight control changed: {source}")
        scene = json.loads(data)
        probe = scene["view"]["localLightingProbe"]
        room = json.loads((rooms/(site+"-room.json")).read_bytes())["room"]
        if site == "bistro":
            # End the lobe before the adjoining shop trim. Blocked witnesses on
            # both cameras lay at Z=2.75..2.85 m in the surveyed awning box.
            room["minimum"][2] = 3.05
        probe["roomDiffuse"] = dict(room, enabled=True, parentCaptureRevision=probe["captureRevision"])
        scene["sceneId"] = identifier
        target = root / (name + " - Visibility Pilot.gescene")
        content = (json.dumps(scene,ensure_ascii=False,separators=(",",":"),sort_keys=True)+"\n").encode("utf8")
        if members.get(identifier,set()) - {target}:
            raise ValueError(f"Scene ID already in use: {identifier}")
        if target.exists() and target.read_bytes() != content:
            raise FileExistsError(target)
        prepared.append((target,content))
    for target,content in prepared:
        if not target.exists():
            with target.open("xb") as stream:stream.write(content)
        print(target,hashlib.sha256(content).hexdigest())

if __name__=="__main__":
    prepare(PROJECT, Path(sys.argv[1]) if len(sys.argv)>1 else HERE)
