"""Bake one bounded, static UV2 lightmap using GI-1's scene translator and six-bounce Cycles solver."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile
import time

import bpy
import numpy as np
from mathutils import Vector

HERE = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path[:0] = [str(HERE), str(HERE.parent / "irradiance_bake")]
from charts import AXES, generate, pack, raster
from snapshot import Snapshot, digest
from transport import CyclesTransport, basis
from angular import HemisphereTransport, direction_count, project


class LightmapSnapshot(Snapshot):
    def object(self, name, data, matrix):
        obj = super().object(name, data, matrix)
        obj["bakeOwner"] = name
        return obj

    def material(self, uri, asset_id):
        mat = super().material(uri, asset_id)
        record = self.document(self.path(uri))
        mat["receiver"] = record["kind"] == "Standard"
        mat["twoSided"] = record.get("doubleSided", False)
        mat["sourceUri"] = uri
        return mat


def receiver_charts(snapshot, bounds, density, min_area, material=None):
    draws, charts = [], []
    lo, hi = np.asarray(bounds, dtype=float).reshape(2, 3)
    for obj in snapshot.geometry:
        owner = obj["bakeOwner"]
        entity = snapshot.entities[owner]
        mat = obj.material_slots[0].material
        if not mat["receiver"] or "modelInstance" not in entity:
            continue
        if material is not None and mat["sourceUri"] != material:
            continue
        corners = np.array([obj.matrix_world @ Vector(v) for v in obj.bound_box])
        if (corners.max(0) < lo).any() or (corners.min(0) > hi).any():
            continue
        ref = entity["modelInstance"]["model"]
        key = next(key for key, mesh, _, _ in snapshot.model(ref["uri"], ref["id"]) if mesh == obj.data)
        xyz = np.empty(3*len(obj.data.vertices), dtype="<f4")
        indices = np.empty(len(obj.data.loops), dtype="i4")
        obj.data.vertices.foreach_get("co", xyz)
        obj.data.loops.foreach_get("vertex_index", indices)
        xyz[xyz == 0] = 0
        local = xyz.reshape(-1, 3)[indices].reshape(-1, 3, 3)
        m = np.asarray(obj.matrix_world)
        tri = local @ m[:3, :3].T + m[:3, 3]
        if np.linalg.det(m[:3, :3]) < 0:
            tri = tri[:, ::-1]
        new = generate(len(draws), tri, lo, hi, density, bool(mat["twoSided"]), min_area)
        if new:
            charts.extend(new)
            draws.append((int(owner, 16), *key, len(tri), hashlib.sha256(local.tobytes()).digest()))
    if not charts:
        raise ValueError("No eligible static receiver charts inside the bake region")
    print("Chart rectangles", len(charts), "texels", sum(int(np.prod(c.size)) for c in charts),
          "maximum dimensions", np.max([c.size for c in charts], axis=0), flush=True)
    return draws, charts


def layout(snapshot, bounds, density, min_area):
    draws, charts = receiver_charts(snapshot, bounds, density, min_area)
    return draws, charts, pack(charts)


def write_ids(out, indices, charts, paired):
    if indices.ndim!=2 or indices.shape[1]!=2 or indices.dtype.kind not in "iu":
        raise ValueError("Expected two integer chart IDs per triangle")
    if not 0<charts or (paired and charts>65535) or indices.min()<0 or indices.max()>charts:
        raise ValueError("Directional chart index outside the table")
    out.write(indices.astype("<u2" if paired else "<u4").tobytes())
    # An odd offset identifies packed storage without a second GPU binding.
    if paired and len(indices)%2==0:
        out.write(bytes(4))


def write_asset(path, snapshot, scene, draws, indices, chart_rows, coeff, width, height, *,
                mip_base=None, paired=False):
    # The scene snapshot is normalized by the same native reader as the live
    # scene. This admits both review cameras, including after a native save.
    scene_bytes = json.dumps(snapshot.doc, ensure_ascii=False, separators=(",", ":"), allow_nan=False).encode()
    files = {k:v for k,v in snapshot.inputs.items() if k.startswith("Assets/") and snapshot.root/k != scene}
    levels = 3
    header = struct.pack("<8s8I", b"GELM0002" if paired else b"GELM0001", width, height, levels, len(draws),
                         len(indices), len(chart_rows), len(scene_bytes), len(files))
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("xb") as out:
        out.write(header)
        out.write(scene_bytes)
        for name, sha in sorted(files.items()):
            uri = ("project://" + name).encode()
            out.write(struct.pack("<I", len(uri)) + uri + bytes.fromhex(sha))
        start = 0
        for owner, node, mesh, prim, count, shape in draws:
            out.write(struct.pack("<Q5I32s", owner, node, mesh, prim, start, count, shape))
            start += count
        write_ids(out,indices,len(chart_rows),paired)
        for axis, scale, u, v in chart_rows:
            out.write(struct.pack("<I3f", axis, scale, u, v))
        texture_bytes = 0
        for lod in range(levels):
            texels = coeff.reshape(height >> lod, width >> lod, 7, 4).transpose(2, 0, 1, 3).astype("<f2")
            if not np.isfinite(texels).all():
                raise ValueError("Lightmap cannot be represented in binary16")
            out.write(texels.tobytes())
            texture_bytes += texels.nbytes
            if lod+1 < levels:
                if lod == 0 and mip_base is not None:
                    coeff = mip_base
                h, w, _ = coeff.shape
                coeff = coeff.reshape(h//2, 2, w//2, 2, 28).mean((1, 3))
    return texture_bytes, files


def bake(args):
    begin = time.perf_counter()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    snap = LightmapSnapshot(args.project.resolve(), args.scene.resolve())
    snap.build()
    print("Static snapshot", dict(snap.counts), flush=True)
    draws, charts, (width, height) = layout(snap, args.bounds, args.texels_per_metre, args.min_chart_area)
    ids = [np.zeros((d[4], 2), dtype="<u4") for d in draws]
    rows, positions, normals, patches = [], [], [], []
    total = 0
    for index, chart in enumerate(charts):
        pos, n, nearest = raster(chart, args.texels_per_metre)
        ids[chart.draw][chart.faces, int(chart.back)] = index+1
        rows.append((AXES.index(chart.axes), args.texels_per_metre, *(chart.offset - chart.origin)))
        positions.append(pos)
        normals.append(n)
        patches.append(nearest + total)
        total += len(pos)
    positions = np.concatenate(positions)
    normals = np.concatenate(normals)
    packed = time.perf_counter()
    report = dict(width=width, height=height, levels=3, chartCount=len(charts), drawCount=len(draws),
                  geometricTriangles=sum(np.count_nonzero(i[:, 0]) for i in ids),
                  sourceTriangles=snap.counts["triangles"], twoSidedTriangles=sum(np.count_nonzero(i[:, 1]) for i in ids),
                  sites=total, occupiedRectTexels=sum(int(np.prod(c.size)) for c in charts),
                  bounds=args.bounds, texelsPerMetre=args.texels_per_metre, minimumChartAreaM2=args.min_chart_area,
                  layoutSeconds=packed-begin)
    report = {k: v.item() if isinstance(v, np.generic) else v for k, v in report.items()}
    print("UV2", report, flush=True)
    if args.layout_only:
        return
    values = sample_transport(snap.scene, positions, normals, args.samples, args.output.parent)
    atlas = np.zeros((height, width, 28), dtype="f4")
    for c, nearest in zip(charts, patches):
        x, y = c.offset
        w, h = c.size
        atlas[y:y+h, x:x+w, :27] = values[nearest].reshape(h, w, 27)
    indices = np.concatenate(ids)
    texture_bytes, files = write_asset(args.output, snap, args.scene.resolve(), draws, indices, rows, atlas, width, height)
    report.update(sha256=digest(args.output), fileBytes=args.output.stat().st_size, textureBytes=texture_bytes,
                  uv2Bytes=indices.nbytes + 16*len(charts), bakedSides=sum(np.count_nonzero(i) for i in ids),
                  sourceScene=digest(args.scene), project=digest(args.project), hashedInputs=len(files),
                  directionsPerSite=direction_count(args.samples), samplesPerDirection=1, maxBounces=6,
                  primaryPaths=total*direction_count(args.samples), bakeSeconds=time.perf_counter()-begin,
                  blender=bpy.app.version_string)
    with args.output.with_suffix(".json").open("x", encoding="utf8") as f:
        json.dump(report, f, indent=2, default=int)
    print("Baked", args.output, report["bakeSeconds"], flush=True)


def sample_transport(scene, positions, normals, samples, directory, *, seed=42):
    count = direction_count(samples)
    batch = max(1, min(256, 262144 // count))
    rng = np.random.default_rng(seed)
    values = np.empty((len(positions), 9, 3), dtype="f4")
    with tempfile.TemporaryDirectory(dir=directory) as scratch:
        solver = HemisphereTransport(scene, Path(scratch))
        scene.cycles.seed = seed
        for start in range(0, len(positions), batch):
            sl = slice(start, start+batch)
            n = np.asarray(normals[sl], dtype=float)
            n = n / np.linalg.norm(n, axis=1)[:, None]
            rays, radiance, solid = solver.trace(positions[sl] + normals[sl]*.0004, n, count, rng)
            values[sl] = project(n, rays, radiance, solid)
            if start % 4096 == 0:
                print("Transport", start, "/", len(positions), flush=True)
    return values


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--project", type=Path, required=True)
    p.add_argument("--scene", type=Path, required=True)
    p.add_argument("--bounds", type=float, nargs=6, required=True, metavar=("X0","Y0","Z0","X1","Y1","Z1"))
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--texels-per-metre", type=float, default=5.)
    p.add_argument("--min-chart-area", type=float, default=.5)
    p.add_argument("--samples", type=int, default=6)
    p.add_argument("--layout-only", action="store_true")
    args = p.parse_args(sys.argv[sys.argv.index("--")+1:])
    if (not np.isfinite(args.bounds).all() or np.any(np.array(args.bounds[:3]) >= args.bounds[3:]) or
        not 0 < args.texels_per_metre <= 64 or not 0 < args.min_chart_area or args.samples < 1):
        p.error("Invalid bake bounds, density, area or samples")
    args.output = args.output.resolve()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    bake(args)
