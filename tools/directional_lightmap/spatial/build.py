"""End-to-end build from a saved project. No camera survey or source lightmap is required."""

from pathlib import Path
import hashlib
import json
import sys
import tempfile
import time

import numpy as np
from snapshot import digest
from angular import HemisphereTransport
from . import atlas, encode, placement, receivers, solve
from .world import import_static


def project_uri(root, path):
    local = path.resolve().relative_to(root)
    if not local.parts or local.parts[0] != "Assets":
        raise ValueError("The lighting output must be inside the project's Assets directory")
    return "project://" + local.as_posix()


def new_file(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("xb") as stream:
        stream.write(data)
    sha = hashlib.sha256(data).hexdigest()
    if digest(path) != sha:
        raise OSError(f"Failed to verify {path}")
    return sha


def prepare_depth(project, scene, output, temp):
    """Build the existing keyed depth maps for a new environment, never a new radiance provider."""
    original = json.loads(scene.read_bytes())
    view = original["view"]
    if view.get("reflectionVisibility") or not view.get("iblEnabled", True):
        return None
    if not any(
        "environment" in e and e.get("visibility", {}).get("enabled", True)
        for e in original["entities"]
    ):
        return None
    depth = output.with_suffix(".gerv")
    if depth.exists():
        raise FileExistsError(depth)
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
    from reflection_visibility.bake import bake

    bake(project, scene, temp / "depth.gerv")
    sha = new_file(depth, (temp / "depth.gerv").read_bytes())
    return dict(uri=project_uri(project.parent, depth), sha256=sha)


def bake_world(world, scene, work, temp):
    domain = atlas.surfaces(*receivers.partition(world))
    descriptor = encode.descriptor(world, scene)
    base = atlas.coarse(world, domain)
    # The initial manifold test sees every imported face. Only the solid
    # subset may relocate a centre or cut through an interpolation footprint.
    world.geo.tree = world.solid.tree
    parent = placement.place(world, domain, base)
    solver = HemisphereTransport(world.snap.scene, temp)
    coarse = solve.transport(solver, "base", descriptor[2], parent, work=work)
    final, layout, keep, changed = atlas.refine(world, domain, parent)
    # Reuse the base transport directly. The provisional allocation needs no solve.
    samples = placement.place(world, final, layout, parent, keep, changed)
    detail = solve.transport(solver, "detail", descriptor[2], samples, parent, work)
    data, report = encode.encode(world, final, samples, descriptor)
    report.update(
        format="GELM0005",
        draws=len(world.records),
        triangles=world.triangles,
        assignedSides=int(np.count_nonzero(final.ids)),
        charts=final.total,
        partialTriangles=int((final.kind == 3).sum()),
        rejoined=len(changed),
        regions=int(len(np.unique(final.morton >> 15))),
        squareMetres=float(final.area.sum()),
        levels=samples.levels,
        extent=samples.extent,
        areaWithMips=float(final.area[samples.actual].sum()),
        sharpSheets=int(samples.sharp.sum()),
        angularBytes=samples.angular,
        other=world.charges,
        coarseBytes=parent.total,
        totalBytes=samples.total,
        limitBytes=world.limit,
        raysPerSite=solve.RAYS,
        bounces=6,
        seed=42,
        base=coarse,
        final=detail,
        placement=samples.diagnostics,
        excluded=world.snap.excluded,
        nonreceivers=int((~world.eligible).sum()),
    )
    return data, report


def build(args, draw_record):
    if not __debug__:
        raise RuntimeError("Internal layout assertions must be enabled")
    start = time.monotonic()
    tier = args.lighting_mib or 32
    allowance = args.usable_mib if args.usable_mib is not None else tier
    if not 0 < allowance <= tier:
        raise ValueError("The usable allowance must fit the requested tier")
    project, scene, output = (value.resolve() for value in (args.project, args.scene, args.output))
    bound = (args.bound_scene or output.with_suffix(".gescene")).resolve()
    record = output.with_suffix(".json")
    if output.suffix != ".gelm" or bound.suffix != ".gescene":
        raise ValueError("Expected a .gelm and a new .gescene")
    uri = project_uri(project.parent, output)
    project_uri(project.parent, bound)
    scene.relative_to(project.parent)
    for path in (output, record, bound):
        if path.exists():
            raise FileExistsError(path)
    before = digest(scene)
    with tempfile.TemporaryDirectory() as scratch:
        temp = Path(scratch)
        depth = prepare_depth(project, scene, output, temp)
        world = import_static(project, scene, allowance * atlas.MIB, draw_record, depth)
        try:
            data, report = bake_world(world, scene, args.work_dir, temp)
        finally:
            # Release the Cycles texture cache before removing frame tables.
            # Persistent render data holds their file handles open on Windows.
            world.snap.scene.render.use_persistent_data = False
    # Never bind a generation built while a dependency was being edited.
    if before != digest(scene) or any(
        digest(project.parent / key) != value for key, value in world.snap.inputs.items()
    ):
        raise ValueError("Source scene or bake input changed during the build")
    sha = new_file(output, data)
    result = world.snap.doc
    result["view"]["directionalLightmap"] = dict(uri=uri, sha256=sha)
    result["sceneId"] = hashlib.sha256((result["sceneId"] + sha + uri).encode()).hexdigest()[:16]
    report.update(
        sha256=sha,
        source=before,
        tierMiB=tier,
        inputHashes=world.snap.inputs,
        scene=project_uri(project.parent, bound),
        seconds=time.monotonic() - start,
    )

    def serialize(value):
        return json.dumps(
            value, separators=(",", ":"), ensure_ascii=False, allow_nan=False, default=int
        ).encode()

    new_file(record, serialize(report))
    new_file(bound, serialize(result))
    print("Built", bound, sha, report["totalBytes"], "resident bytes", flush=True)
