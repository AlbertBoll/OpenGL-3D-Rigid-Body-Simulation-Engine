"""Blender background entry point for a GI-1 bake from an ordinary GEngine scene."""
import argparse
from collections import Counter
import ctypes
import json
import os
from pathlib import Path
import sys
import tempfile
import time

import bpy
import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
sys.dont_write_bytecode = True
from field import ERROR_LIMIT, MAX_DEPTH, Field
from geometry import Geometry, sphere
from snapshot import REFERENCE_TRANSLATOR, Snapshot, digest
from transport import CyclesTransport


def json_bytes(data):
    return (json.dumps(data,indent=2,ensure_ascii=False,sort_keys=True,allow_nan=False)+"\n").encode()


def working_set_peak():
    if os.name != "nt":
        return None
    class Counters(ctypes.Structure):
        _fields_ = [("size",ctypes.c_ulong),("faults",ctypes.c_ulong),
                    ("peak",ctypes.c_size_t),("rest",ctypes.c_size_t*7)]
    value = Counters()
    value.size = ctypes.sizeof(value)
    if not ctypes.windll.psapi.GetProcessMemoryInfo(ctypes.c_void_p(-1),ctypes.byref(value),value.size):
        return None
    return value.peak


def inspect(field, snap, receivers):
    geo, solver = field.geo,field.solver
    points,normals = geo.surface_samples(512,60703)
    held = [("scene surface",p,n) for p,n in zip(points,normals)]
    views = geo.camera_samples(snap.cameras)
    held.extend(views)
    rng = np.random.default_rng(5039)
    for p,n in zip(rng.uniform(geo.lo,geo.hi,(192,3)),sphere(192)):
        if geo.valid_air(p):
            held.append(("free space",p,n))
    coverage,unsupported = {},[]
    for group,p,n in held:
        counts = coverage.setdefault(group,Counter())
        counts["witnesses"] += 1
        usual = field.gather(p,n,False)
        counts["blockedUnfilteredSegments"] += sum(not geo.clear(p,field.points[i]) for i,_ in usual)
        valid = field.gather(p,n)
        counts["supported"] += bool(valid)
        counts["acceptedSegments"] += len(valid)
        counts["blockedAcceptedSegments"] += sum(not geo.clear(p,field.points[i]) for i,_ in valid)
        if not valid:
            unsupported.append(dict(group=group,position=p.tolist(),normal=n.tolist(),reason="no visible front-side candidate"))
    # These points are read only after placement and final coefficient baking.
    # They cannot change a split, a position or a sample budget.
    probes = []
    if receivers:
        rows = json.loads(receivers.read_bytes()).get(snap.doc["sceneId"],[])
        for row in rows:
            n = np.asarray(row["normal"],dtype=float)
            n /= np.linalg.norm(n)
            probes.append((row["name"],np.asarray(row["world"])+n*.01,n))
    if not probes and views:
        for i in (len(views)//3,2*len(views)//3):
            name,p,n = views[i]
            probes.append((f"{name} witness {i}",p,n))
    if not probes:
        probes = held[:2]
    patches = []
    for name,p,n in probes:
        ref = solver.reference(p,n,6)
        single = solver.reference(p,n,0)
        value = field.evaluate(p,n)
        raw = field.evaluate(p,n,False)
        coarse = field.evaluate(p,n,coarse=True)
        patches.append(dict(name=name,position=p.tolist(),normal=n.tolist(),cyclesSix=ref.tolist(),
                            cyclesZero=single.tolist(),field=None if value is None else value.tolist(),
                            coarseVisible=None if coarse is None else coarse.tolist(),
                            unfiltered=None if raw is None else raw.tolist()))
    if any(q["blockedAcceptedSegments"] for q in coverage.values()):
        raise ValueError("An obstructed contribution survived exact offline validation")
    return dict(coverage=coverage,unsupportedWitnesses=unsupported,matchedLinearPatchChecks=patches)


def bake(args):
    out = args.out.resolve()
    if out.exists():
        raise FileExistsError(out)
    out.parent.mkdir(exist_ok=True,parents=True)
    begin = time.perf_counter()
    src = sorted(HERE.glob("*.py"))+[HERE.parents[1]/"docs/pre_editor/stage_4c/bake_irradiance.py",REFERENCE_TRANSLATOR]
    source_pins = {p.name:digest(p) for p in src}
    with tempfile.TemporaryDirectory(dir=out.parent,prefix=".gi1-") as workspace:
        temp = Path(workspace)
        # Blender/OSL transient files share the destination's disposable workspace.
        tempfile.tempdir = str(temp)
        bpy.ops.wm.read_factory_settings(use_empty=True)
        snap = Snapshot(args.project.resolve(),args.scene.resolve())
        snap.build()
        print("SNAPSHOT",dict(snap.counts),flush=True)
        geo = Geometry(snap)
        prepared = time.perf_counter()
        print("GEOMETRY",geo.lo,geo.hi,flush=True)
        solver = CyclesTransport(snap.scene,temp)
        field = Field(geo,solver,args.max_probes)
        field.build()
        arrays = field.arrays()
        finished = time.perf_counter()
        print("BAKED",len(field.points),len(field.splits),flush=True)
        result = temp/"complete"
        result.mkdir()
        artifact = result/"irradiance.npz"
        np.savez(artifact,**arrays)
        with np.load(artifact,allow_pickle=False) as stored:
            if any(not np.array_equal(stored[k],v) for k,v in arrays.items()):
                raise ValueError("Field round-trip failed")
        checks = inspect(field,snap,args.receivers)
        if source_pins != {p.name:digest(p) for p in src}:
            raise ValueError("Baker source changed during execution")
        if any(digest(snap.root/n)!=pin for n,pin in snap.inputs.items()):
            raise ValueError("A consumed project input changed during the bake")
        closure = dict(project=snap.project["projectId"],scene=snap.doc["sceneId"],assets=snap.assets,
                       files=snap.inputs,excluded=snap.excluded,tools=source_pins,
                       blender=bpy.app.version_string,blenderBuild=bpy.app.build_hash.decode())
        manifest = result/"inputs.json"
        manifest.write_bytes(json_bytes(closure))
        report = dict(format="GEngineOfflineIrradiance",version=1,scene=args.scene.name,sceneId=snap.doc["sceneId"],
                      inputSha256=digest(manifest),fieldSha256=digest(artifact),counts=snap.counts,
                      units="right-handed native Y-up metres; scene-linear RGB irradiance / pi; SH9 bands 1, 2/3, 1/4",
                      parameters=dict(maxProbes=args.max_probes,depth=MAX_DEPTH,relativeError=ERROR_LIMIT,
                                      scout=[16,8,6],surfaceScout=[12,6,6],final=[24,12,16],reference=[64,32,32],maxBounces=6),
                      boundsMetres=[geo.lo.tolist(),geo.hi.tolist()],baseDimensions=field.dims.tolist(),
                      baseCellMetres=field.step,baseProbes=sum(key[0]==0 and role<2 for key,role in zip(field.owners,field.roles)),
                      totalProbes=len(field.points),byRole=Counter({k:field.roles.count(i) for i,k in enumerate(("centre","relocated","coverage","surfaceError"))}),
                      splits=len(field.splits),refinement=field.stats,splitEvidence=field.history,
                      paths=solver.probe_paths,fileBytes=artifact.stat().st_size,
                      arrayBytes={k:v.nbytes for k,v in arrays.items()},inputManifestBytes=manifest.stat().st_size,
                      snapshotSeconds=round(prepared-begin,2),coldBakeSeconds=round(finished-begin,2),
                      verificationSeconds=round(time.perf_counter()-finished,2),processPeakWorkingSetBytes=working_set_peak(),
                      validationWitnessSha256=None if args.receivers is None else digest(args.receivers),
                      **checks)
        (result/"report.json").write_bytes(json_bytes(report))
        # Publish a whole offline generation only after the bake and verification complete.
        result.rename(out)
    print("GI-1 COMPLETE",out,report["fieldSha256"],flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project",type=Path,required=True)
    parser.add_argument("--scene",type=Path,required=True)
    parser.add_argument("--out",type=Path,required=True)
    parser.add_argument("--max-probes",type=int,default=4096)
    parser.add_argument("--receivers",type=Path,help="Optional held-out surface witnesses used only for validation")
    bake(parser.parse_args(sys.argv[sys.argv.index("--")+1:]))
