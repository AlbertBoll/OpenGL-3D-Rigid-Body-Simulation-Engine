"""Check GI-1 receivers in the independently authored and frozen daylight Cycles files."""
import json
from pathlib import Path
import sys
import tempfile

import bpy
import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0,str(ROOT/"tools/irradiance_bake"))
sys.dont_write_bytecode = True
from snapshot import digest
from transport import CyclesTransport


def compare(site, temp):
    record = json.loads((ROOT/"logs/pre_editor/phase-42/daylight"/site/"blend-open.json").read_bytes())
    blend = ROOT/record["file"]
    if digest(blend) != record["sha256"]:
        raise ValueError("Changed matched Cycles source: "+str(blend))
    bpy.ops.wm.open_mainfile(filepath=str(blend),load_ui=False,use_scripts=False)
    scene = bpy.context.scene
    report = json.loads((HERE/site/"report.json").read_bytes())
    if scene.render.engine != "CYCLES" or scene.cycles.max_bounces != 6:
        raise ValueError("Unexpected daylight transport settings")
    images = [Path(bpy.path.abspath(im.filepath)) for im in bpy.data.images if im.source=="FILE" and im.filepath]
    if len(images)!=record["linkedRelativeImagesResolved"] or not all(p.is_file() for p in images):
        raise ValueError("Unresolved donor texture inputs")
    translations = json.loads((HERE/site/"inputs.json").read_bytes())
    # Project consolidation remapped URIs. Match the consumed source bytes.
    current = set(translations["files"].values())
    if any(digest(p) not in current for p in images):
        raise ValueError("A reference texture differs from the native snapshot")
    solver = CyclesTransport(scene,temp)
    rows = []
    for row in report["matchedLinearPatchChecks"]:
        ref = solver.reference(np.array(row["position"]),np.array(row["normal"]),6)
        rows.append(dict(name=row["name"],authoredCyclesRGB=ref.tolist(),snapshotCyclesRGB=row["cyclesSix"],
                         fieldRGB=row["field"],referenceMeanAbsoluteDifference=float(np.mean(abs(ref-row["cyclesSix"])))))
    return dict(source=record["file"],sourceSha256=record["sha256"],textureFiles=len(images),samples=32,
                bounces=6,panorama=[64,32],fieldSha256=report["fieldSha256"],receivers=rows)


if __name__ == "__main__":
    destination = Path(sys.argv[sys.argv.index("--")+1])
    with tempfile.TemporaryDirectory(dir=ROOT/"runtime/tmp") as temp:
        result = {site:compare(site,Path(temp)) for site in ("sponza","bistro")}
    with destination.open("x",encoding="utf8",newline="\n") as stream:
        stream.write(json.dumps(result,indent=2,allow_nan=False)+"\n")
    print("Verified original daylight references",destination,flush=True)
