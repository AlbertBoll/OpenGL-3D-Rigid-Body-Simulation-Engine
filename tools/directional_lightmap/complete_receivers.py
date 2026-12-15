"""Extend an existing GELM bake to both ends of the specified material's static receivers."""
import argparse
import io
import json
import os
from pathlib import Path
import struct
import sys
import tempfile
from dataclasses import replace

sys.path.insert(0, str(Path(__file__).resolve().parent))
from bake import AXES, LightmapSnapshot, bpy, digest, np, receiver_charts, sample_transport, write_ids
from angular import direction_count
from charts import ALIGN, pack, raster


def partition(charts, density, span):
    # Partition every face, including those beyond the original region. Small charts
    # let long streets use the available strip without allocating their empty interior.
    result = []
    for chart in charts:
        plane = chart.xyz[:, :, chart.axes] * density
        cells = np.floor(plane.mean(1) / span).astype(int)
        for cell in np.unique(cells, axis=0):
            take = np.all(cells == cell, axis=1)
            uv = plane[take]
            origin = np.floor(uv.min((0, 1)) - ALIGN - .5)
            extent = np.ceil((uv.max((0, 1)) - origin + ALIGN + .5) / ALIGN).astype(int) * ALIGN
            result.append(replace(chart, faces=np.asarray(chart.faces)[take], xyz=chart.xyz[take],
                                  normals=chart.normals[take], origin=origin, size=tuple(extent)))
    return result


def complete(args):
    args.output = args.output.resolve()
    if args.output.exists() or args.output.with_suffix(".json").exists():
        raise FileExistsError(args.output)
    scene = json.loads(args.scene.read_bytes())
    ref = scene["view"].pop("directionalLightmap")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    snap = LightmapSnapshot(args.project.resolve(), args.scene.resolve())
    source = snap.path(ref["uri"])
    if source == args.output.resolve() or digest(source) != ref["sha256"]:
        raise ValueError("A separate output and the scene's verified source bake are required")
    stream = io.BytesIO(source.read_bytes())
    header = struct.Struct("<8s8I")
    magic, width, height, levels, draw_count, triangles, chart_count, source_size, files = header.unpack(stream.read(header.size))
    paired = magic == b"GELM0002"
    if (not paired and magic != b"GELM0001") or levels != 3 or not (0 < height < 512 and height%4 == 0 and width in (64,128,256,512)):
        raise ValueError("Expected a three-level directional lightmap with space for additional charts")
    scene_bytes = stream.read(source_size)
    if json.loads(scene_bytes) != scene:
        raise ValueError("Use the exact source scene of the existing bake")
    scene_inputs = snap.inputs.copy()
    pinned = set()
    for _ in range(files):
        size, = struct.unpack("<I", stream.read(4))
        path = snap.path(stream.read(size).decode())
        expected = stream.read(32).hex()
        if path in pinned or snap.inputs[path.relative_to(snap.root).as_posix()] != expected:
            raise ValueError(f"Stale transport input {path}")
        pinned.add(path)
    source_block = stream.getvalue()[header.size:stream.tell()]
    row = struct.Struct("<Q5I32s")
    draws = [row.unpack(stream.read(row.size)) for _ in range(draw_count)]
    dtype = np.dtype("<u2" if paired else "<u4")
    indices = np.frombuffer(stream.read(2*triangles*dtype.itemsize),dtype).reshape(triangles,2)
    if (paired and chart_count>65535) or indices.max()>chart_count:
        raise ValueError("Invalid source chart ID")
    if paired and triangles%2==0 and stream.read(4)!=bytes(4):
        raise ValueError("Invalid paired table padding")
    ids = list(np.split(indices.astype("<u4"),[d[4] for d in draws[1:]]))
    old_rows = stream.read(chart_count*16)
    old_mips = [np.frombuffer(stream.read((width>>lod)*(height>>lod)*56), "<f2").reshape(7,height>>lod,width>>lod,4)
                for lod in range(levels)]
    if stream.read(1):
        raise ValueError("Unexpected bytes after last mip")
    # Count dependencies actually consumed during translation independently of the
    # manifest we just verified. Both membership and content must match the bake.
    snap.inputs = scene_inputs
    snap.build()
    transport_files = {snap.root / name for name in snap.inputs if name.startswith("Assets/")}
    if transport_files - {source, args.scene.resolve()} != pinned:
        raise ValueError("Transport input membership differs from the source bake")
    initial = max(r[1] for r in struct.iter_unpack("<I3f",old_rows))
    selected, charts = receiver_charts(snap, [-np.inf]*3+[np.inf]*3, initial, 0., args.material)
    available = 512-height
    density = initial
    while True:
        proposal = partition(charts, density, max(ALIGN, available-2*ALIGN))
        try:
            _, extra_height = pack(proposal, width, height_limit=available)
            break
        except ValueError:
            if max(np.ptp(c.xyz[:,:,c.axes],axis=(0,1)).max() for c in charts)*density < 1:
                raise ValueError("The additional receiver charts do not fit this atlas")
            density *= .5
    index = {d[:4]:i for i,d in enumerate(draws)}
    slots = []
    for *key, count, geometry in selected:
        key = tuple(key)
        slot = index.get(key)
        if slot is None:
            slot = len(draws)
            draws.append((*key,triangles,count,geometry))
            ids.append(np.zeros((count,2),"<u4"))
            triangles += count
        elif draws[slot][5:] != (count,geometry):
            raise ValueError("Receiver geometry changed")
        slots.append(slot)
    rows, points, normals, patches = [], [], [], []
    # The wide format remains available if extension outgrows the pair.
    if paired and chart_count+len(proposal)>65535:
        magic,paired=b"GELM0001",False
    sites = 0
    for i, chart in enumerate(proposal, chart_count+1):
        xyz, ns, nearest = raster(chart,density)
        points.append(xyz)
        normals.append(ns)
        patches.append(nearest+sites)
        sites += len(xyz)
        x,y = chart.offset
        rows.append((AXES.index(chart.axes),density,x-chart.origin[0],height+y-chart.origin[1]))
        ids[slots[chart.draw]][chart.faces,int(chart.back)] = i
    print(f"Complete {len(slots)} draws, {len(rows)} charts, {sites} sites at {density:g} texels/m",flush=True)
    values = sample_transport(snap.scene,np.concatenate(points),np.concatenate(normals),args.samples,args.output.parent)
    extra = np.zeros((extra_height,width,28),np.float32)
    for chart, lookup in zip(proposal, patches):
        x,y = chart.offset
        w,h = chart.size
        extra[y:y+h,x:x+w,:27] = values[lookup].reshape(h,w,27)
    if not np.isfinite(extra.astype("<f2")).all():
        raise ValueError("Nonfinite receiver coefficients")
    if args.output.exists():
        raise FileExistsError(args.output)
    with tempfile.NamedTemporaryFile(dir=args.output.parent,delete=False) as written:
        temporary = Path(written.name)
        try:
            written.write(header.pack(magic,width,height+extra_height,levels,len(draws),triangles,
                                      chart_count+len(rows),source_size,files))
            written.write(source_block)
            for draw in draws: written.write(row.pack(*draw))
            write_ids(written,np.concatenate(ids),chart_count+len(rows),paired)
            written.write(old_rows)
            for chart in rows: written.write(struct.pack("<I3f",*chart))
            for lod, original in enumerate(old_mips):
                h,w,_ = extra.shape
                strip = extra.reshape(h,w,7,4).transpose(2,0,1,3).astype("<f2")
                written.write(np.concatenate((original,strip),axis=1).tobytes())
                if lod+1<levels: extra = extra.reshape(h//2,2,w//2,2,28).mean((1,3))
            written.close()
            os.link(temporary,args.output)
        finally:
            written.close()
            temporary.unlink(missing_ok=True)
    report = dict(source=ref,material=args.material,sha256=digest(args.output),sites=sites,texelsPerMetre=density,
                  size=[width,height+extra_height],addedCharts=len(rows),directionsPerSite=direction_count(args.samples),
                  samplesPerDirection=1,
                  coverage=[dict(entity=f"{draws[i][0]:016x}",primitive=draws[i][3],triangles=len(ids[i]),
                                 covered=int(np.count_nonzero(ids[i][:,0]))) for i in slots])
    with args.output.with_suffix(".json").open("x", encoding="utf8") as sidecar:
        json.dump(report, sidecar, indent=2)


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    for arg in ("project","scene","output"): parser.add_argument("--"+arg,type=Path,required=True)
    parser.add_argument("--material",required=True)
    parser.add_argument("--samples",type=int,default=6)
    options=parser.parse_args(sys.argv[sys.argv.index("--")+1:])
    if options.samples<1: parser.error("Expected a positive sample count")
    complete(options)
