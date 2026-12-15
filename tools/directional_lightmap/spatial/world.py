"""Adapt the ordinary importer. Surface assignment has no camera or reference inputs."""

from types import SimpleNamespace
import struct
import bpy
import numpy as np

from bake import LightmapSnapshot, digest
from geometry import Geometry


def reserve(snapshot):
    """Match the live lengths used by IrradianceField and ReflectionVisibility."""
    charges = {}
    view = snapshot.doc["view"]
    for key in ("reflectionVisibility", "irradianceField"):
        ref = view.get(key)
        if not ref or not ref.get("enabled", True):
            continue
        path = snapshot.path(ref["uri"])
        if digest(path) != ref["sha256"]:
            raise ValueError(f"Stale {key} input")
        n = path.stat().st_size
        with path.open("rb") as stream:
            magic, size, layers = struct.unpack("<8sII", stream.read(16))
        if key == "irradianceField":
            if magic not in (b"GEIRF003", b"GEIRF004", b"GEIRF005") or n < 64 or n % 4:
                raise ValueError("Unsupported irradiance field")
            charges[key] = n - 16
            continue
        if magic not in (b"GERV0001", b"GERV0002", b"GERV0003"):
            raise ValueError("Unsupported reflection visibility")
        if size < 16 or size > 1024 or layers not in (14, 15):
            raise ValueError("Unsupported depth dimensions")
        header = 56 if magic == b"GERV0001" else 88
        total = size * size * layers * 2
        if magic == b"GERV0003":
            if layers != 15:
                raise ValueError("Radiance requires the capture layer")
            header += 28 * 4
            total += 1024 * 512 * 3 * 4 + sum((256 >> i) * (128 >> i) * 8 for i in range(6))
        if total + header != n:
            raise ValueError("Invalid depth or radiance payload length")
        charges[key] = total
    return charges


def import_static(project, scene, limit, draw_record, generated_depth=None):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    snap = LightmapSnapshot(project, scene)
    # Original asset metadata is never a placement input. The source file is
    # not rewritten. The new scene receives a distinct ID and a fresh digest.
    snap.doc["view"].pop("directionalLightmap", None)
    if generated_depth:
        snap.doc["view"]["reflectionVisibility"] = generated_depth
    charges = reserve(snap)
    if sum(charges.values()) >= limit:
        raise ValueError("Existing static lighting exhausts the requested allowance")
    snap.build()
    snap.scene.world.cycles.sampling_method = "MANUAL"
    snap.scene.world.cycles.sample_map_resolution = 4096
    records = {}
    count = len(snap.geometry)
    ends = np.cumsum([len(obj.data.polygons) for obj in snap.geometry])
    if count == 0 or ends[-1] > 8 * 1024**2:
        raise ValueError("Empty or oversized static geometry")
    starts = np.r_[0, ends[:-1]]
    two, sharp, eligible = np.zeros((3, count), bool)
    for i, obj in enumerate(snap.geometry):
        material = obj.material_slots[0].material
        two[i] = bool(material["twoSided"])
        if not material["receiver"]:
            continue
        record = draw_record(snap, obj)
        if record is None or record[4] != ends[i] - starts[i]:
            raise ValueError(f"Unsupported static receiver layout on draw {i}")
        records[i] = record
        eligible[i] = True
        if "reflectionVisibility" in charges:
            m = snap.document(snap.path(material["sourceUri"]))
            sharp[i] = m.get("roughness", 1.0) <= 0.17 and not m.get("bindings")
    if not records or len(records) > 65536:
        raise ValueError("Expected 1 to 65,536 static receiver draws")
    if len({r[:4] for r in records.values()}) != len(records):
        raise ValueError("Duplicate static receiver identity")
    geo = Geometry(snap)
    if not np.isfinite(geo.vertices).all() or np.max(abs(geo.vertices)) >= 65535:
        raise ValueError("The static projection requires finite coordinates inside +/-65535 m")
    indices = np.flatnonzero(eligible)
    # Keep the actual alpha materials in Cycles. A decal cannot act as a wall
    # for footprint selection or exterior tests. Use the native opaque subset.
    solid = (
        geo
        if eligible.all()
        else Geometry(SimpleNamespace(scene=snap.scene, geometry=[snap.geometry[i] for i in indices]))
    )
    solid.indices = indices
    solid.ends = np.cumsum((ends - starts)[indices])
    return SimpleNamespace(
        snap=snap,
        records=records,
        two=two,
        sharp=sharp,
        eligible=eligible,
        starts=starts,
        ends=ends,
        geo=geo,
        solid=solid,
        limit=limit,
        charges=charges,
        reserved=sum(charges.values()),
    )
