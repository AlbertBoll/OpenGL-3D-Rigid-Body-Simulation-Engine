"""Bake exterior first-hit depths and optional local capture depth from a static Showcase scene.

Run inside Blender, passing -- --project <.geproject> --scene <.gescene> --output <.gerv>.
No camera, lighting value, room partition or irradiance field enters the depth calculation.
"""
import argparse
import hashlib
import itertools
import json
import math
import struct
import sys
import time
from functools import lru_cache
from pathlib import Path

import bpy
import numpy as np
from mathutils import Vector

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "irradiance_bake"))
from geometry import Geometry
from snapshot import Snapshot


class OpaqueGeometry(Snapshot):
    # Omit cutouts and transmissive material rather than turning their holes into
    # blockers. Reuse the native snapshot's transforms, instancing and overrides.
    def material(self, uri, asset_id):
        if uri not in self.visibility_materials:
            _, record = self.asset(dict(uri=uri, id=asset_id))
            material = bpy.data.materials.new(str(asset_id))
            material["opaque"] = record.get("kind", "Standard") == "Standard"
            self.visibility_materials[uri] = material
        return self.visibility_materials[uri]

    def light(self, entity, matrix):
        pass

    def sky(self, environments):
        pass

    def object(self, name, data, matrix):
        obj = super().object(name, data, matrix)
        obj["owner"] = name
        return obj

    @lru_cache(None)
    def model(self, uri, asset_id):
        parts = super().model(uri, asset_id)
        if parts:
            _, model = self.asset(dict(uri=uri, id=asset_id))
            for (node, _, _), mesh, _, _ in parts:
                chain = bytearray()
                while node is not None:
                    item = model["nodes"][node]
                    matrix = floats(item["localMatrix"])
                    if matrix != IDENTITY_MATRIX:
                        chain.extend(b"M" + matrix)
                    node = item["parent"]
                mesh["nodeChain"] = chain.hex()
        return parts


def floats(values):
    values = np.array(values, dtype="<f4")
    values[values == 0] = 0
    return values.tobytes()


IDENTITY_MATRIX = floats(np.eye(4))
IDENTITY_TRS = floats([0,0,0,0,0,0,1,1,1,1])


def static_geometry_key(snap):
    """Hash each opaque draw's indexed XYZ and placement, independent of entity order."""
    @lru_cache(None)
    def shape(mesh):
        xyz = np.empty(len(mesh.vertices) * 3, dtype="<f4")
        mesh.vertices.foreach_get("co", xyz)
        indices = np.empty(len(mesh.loops), dtype=np.int32)
        mesh.loops.foreach_get("vertex_index", indices)
        xyz[xyz == 0] = 0  # canonical signed zero
        return hashlib.sha256(xyz.reshape(-1, 3)[indices].tobytes()).digest()

    rows = []
    for obj in snap.geometry:
        entity = snap.entities[obj["owner"]]
        if "modelInstance" in entity:
            row = shape(obj.data) + bytes.fromhex(obj.data["nodeChain"])
        else:
            mesh = entity["meshRenderer"]
            g = mesh["geometry"]
            if mesh.get("bakedScale", [1, 1, 1]) != [1, 1, 1] or g.get("pivot", "Center") != "Center":
                raise ValueError("Depth baker requires centered, unbaked procedural geometry")
            dims = [g.get(k, 1) for k in (("width","height","depth") if g["kind"] == "Box" else ("width","depth"))]
            row = hashlib.sha256(g["kind"].encode("ascii") + floats(dims)).digest()
        while entity:
            t = entity["transform"]
            trs = floats(t["position"] + t["rotationXYZW"] + t["scale"])
            if trs != IDENTITY_TRS:
                row += b"T" + trs
            entity = snap.entities.get(entity["parent"])
        rows.append(hashlib.sha256(row).digest())
    return hashlib.sha256(b"".join(sorted(rows))).digest()


def normalized(a):
    return a / np.linalg.norm(a, axis=-1, keepdims=True)


def bake(project, scene, destination, size=512, previous=None):
    start = time.monotonic()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    snap = OpaqueGeometry(project, scene)
    snap.visibility_materials = {}
    snap.build()
    snap.geometry = [obj for obj in snap.geometry if obj.material_slots[0].material["opaque"]]
    key = static_geometry_key(snap)
    if previous:
        # Migrate retained GERV0001 depths only with the original bake's complete input proof.
        info = json.loads(previous.with_suffix(".json").read_bytes())
        old = previous.read_bytes()
        if old[:8] != b"GERV0001" or hashlib.sha256(old).hexdigest() != info["sha256"] or snap.inputs != info["inputs"]:
            raise ValueError("Depth payload or original bake inputs changed")
        payload = b"GERV0002" + old[8:56] + key + old[56:]
        destination.parent.mkdir(parents=True, exist_ok=True)
        with destination.open("xb") as stream:
            stream.write(payload)
        print(destination, key.hex(), hashlib.sha256(payload).hexdigest(), flush=True)
        return
    geo = Geometry(snap)
    center = (geo.lo + geo.hi) * .5
    half = (geo.hi - geo.lo) * .5 + .01
    axes = list(np.eye(3)) + list(-np.eye(3))
    corners = [normalized(np.array([1 if bits & (1 << i) else -1 for i in range(3)], dtype=float)) for bits in range(8)]
    local = snap.doc["view"].get("localLightingProbe", {})
    has_local = local.get("enabled", True) and local.get("localSpecular", False)
    origin = np.array(local["origin"] if has_local else [0., 0., 0.])
    reach = np.linalg.norm(half * 2) + np.linalg.norm(origin - center) + .1
    depths = []
    coords = 2 * (np.arange(size) + .5) / size - 1
    ray_cast = geo.tree.ray_cast
    for direction in axes + corners:
        up = [0., 0., 1.] if abs(direction[1]) > .9 else [0., 1., 0.]
        u = normalized(np.cross(up, direction))
        v = np.cross(direction, u)
        spans = np.abs(np.array([u, v, direction])) @ half
        zspan = 2 * spans[2]
        corner = center + direction * spans[2]
        step = coords[:, None] * (u * spans[0])
        ray = Vector(-direction)
        depth = np.empty((size, size), dtype='<u2')
        for row, t in enumerate(coords):
            points = corner + (t * spans[1]) * v + step
            distances = np.fromiter((ray_cast(Vector(p), ray, zspan)[3] for p in points), float, size)
            depth[row] = np.rint(np.nan_to_num(distances / zspan, nan=1.).clip(0,1) * 65535)
        depths.append(depth)
    if has_local:
        origin_v = Vector(origin)
        lon = math.pi * coords
        cube = np.empty((size, size), dtype='<u2')
        for row, t in enumerate(coords):
            lat = .5 * math.pi * t
            rays = np.stack([math.cos(lat)*np.cos(lon), np.full(size, math.sin(lat)),
                             math.cos(lat)*np.sin(lon)], axis=1)
            distances = np.fromiter((ray_cast(origin_v, Vector(d), reach)[3] for d in rays), float, size)
            cube[row] = np.rint(np.nan_to_num(distances / reach, nan=1.).clip(0,1) * 65535)
        depths.append(cube)
    payload = struct.pack("<8sII10f", b"GERV0002", size, len(depths), *center, *half, *origin, reach) + key
    payload += np.stack(depths).astype('<u2', copy=False).tobytes()
    destination.parent.mkdir(parents=True, exist_ok=True)
    with destination.open("xb") as stream:
        stream.write(payload)
    info = dict(file=destination.name, sha256=hashlib.sha256(payload).hexdigest(),
                textureBytes=len(payload)-88, staticGeometryKey=key.hex(), resolution=size, layers=len(depths), triangles=len(geo.faces),
                maskedAndNonstandardExcluded=True, center=center.tolist(), half=half.tolist(),
                localOrigin=origin.tolist() if has_local else None, seconds=round(time.monotonic()-start,2),
                source=str(scene), inputs=snap.inputs, blender=bpy.app.version_string)
    destination.with_suffix(".json").write_text(json.dumps(info, indent=2)+"\n", encoding="utf8")
    print(destination, info["sha256"], info["textureBytes"], info["seconds"], flush=True)


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("--project", type=Path, required=True)
    p.add_argument("--scene", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--previous", type=Path, help="Bind verified original depth bytes without recasting rays")
    args = p.parse_args(sys.argv[sys.argv.index("--") + 1:])
    bake(args.project, args.scene, args.output, previous=args.previous)
