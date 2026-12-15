"""Build a static GELM from imported project assets. Use --spatial for scene-wide coverage."""
import argparse
from dataclasses import dataclass
import hashlib
import json
from pathlib import Path
import struct
import sys
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from bake import AXES, LightmapSnapshot, bpy, digest, generate, np, sample_transport, write_asset
from angular import direction_count
from geometry import Geometry
from continuity import reconstruct, measure_edges
import coarse


@dataclass
class Patch:
    chart: object
    density: float
    hits: int
    extra: int


def camera_hits(snap, geometry, ends, offset, scale_factor=1, truck=0., positions=None, *,
                border=False, rotated=False, pose=None):
    primary = [(name, cfg, matrix) for name, cfg, matrix in snap.cameras if cfg["primary"]]
    if len(primary) != 1 or primary[0][1]["projection"] != "Perspective":
        raise ValueError("Automatic coverage needs one primary perspective camera")
    name, camera, frame = primary[0]
    width, height = 128*scale_factor, 72*scale_factor
    slope = np.tan(np.radians(camera["verticalFovDegrees"]) * .5)
    matrix = np.asarray(frame) if pose is None else pose
    materials = {obj.material_slots[0].material["sourceUri"] for obj in snap.geometry}
    blended = {uri for uri in materials if snap.document(snap.root/uri.removeprefix("project://"))["kind"]=="Transparent"}
    # The optional guard samples only a symmetric outer band of the primary
    # frustum. Its rays do not overlap the centre survey or move the camera.
    dx,dy = (width//8, height//8) if border else (0,0)
    hits = np.full((height+2*dy, width+2*dx), -1, dtype="i4")
    for row, col in np.ndindex(hits.shape):
        x,y = col-dx,row-dy
        if border and 0<=x<width and 0<=y<height:
            continue
        # A rotated 2 x 2 rule covers four distinct X and Y strata per
        # pixel. The offset is expressed in cells of the doubled raster.
        ox = offset + (.25 if y&1 else -.25) if rotated else offset
        oy = offset + (-.25 if x&1 else .25) if rotated else offset
        ray = matrix[:3, :3] @ [((x+ox)/width*2-1)*width/height*slope,
                                (1-(y+oy)/height*2)*slope, -1]
        scale = np.linalg.norm(ray)
        ray /= scale
        near = camera["nearPlane"] * scale
        origin = matrix[:3, 3] + truck * matrix[:3, 0] + near * ray
        reach = camera["farPlane"] * scale - near
        for _ in range(32):
            point, normal, face, distance = geometry.hit(origin, ray, reach)
            if point is None:
                break
            obj = snap.geometry[np.searchsorted(ends, face, side="right")]
            material = obj.material_slots[0].material
            back = normal.dot(ray) > 0
            # Blended draws do not own opaque depth. A dirt decal or pane can
            # cover an entire wall on camera while its stone still receives light.
            # Leave the layer in Cycles for transport, only continue the survey ray.
            if material["sourceUri"] not in blended and (not back or material["twoSided"]):
                hits[row,col] = 2*face + int(back)
                if positions is not None:
                    positions[row,col] = point
                break
            reach -= distance + geometry.epsilon
            if reach <= 0:
                break
            origin = np.asarray(point) + geometry.epsilon * ray
    return name, hits


def draw_record(snap, obj):
    owner = obj["bakeOwner"]
    entity = snap.entities[owner]
    if "modelInstance" in entity:
        ref = entity["modelInstance"]["model"]
        key = next(key for key, mesh, _, _ in snap.model(ref["uri"], ref["id"]) if mesh == obj.data)
    else:
        # Same primitive order as GeometryTemplates::surface. Baked scale and
        # non-centred pivots require a different native vertex stream.
        mesh = entity.get("meshRenderer", {})
        recipe = mesh.get("geometry", {})
        if (not isinstance(recipe, dict) or recipe.get("kind") not in ("Plane","Box") or
            recipe.get("pivot","Center") != "Center" or mesh.get("bakedScale",[1,1,1]) != [1,1,1]):
            return None
        key = (0xffffffff, 0xffffffff, 0)
    vertices = np.empty(3*len(obj.data.vertices), dtype="<f4")
    loops = np.empty(len(obj.data.loops), dtype="i4")
    obj.data.vertices.foreach_get("co", vertices)
    obj.data.loops.foreach_get("vertex_index", loops)
    vertices[vertices == 0] = 0
    shape = hashlib.sha256(vertices.reshape(-1,3)[loops].tobytes()).digest()
    return int(owner,16), *key, len(loops)//3, shape


def candidates(snap, geo, starts, ends, hits, extra):
    found = hits[hits >= 0]
    counts = np.bincount(found, minlength=2*len(geo.faces)).reshape(-1,2)
    detail = np.bincount(extra[extra >= 0], minlength=2*len(geo.faces)).reshape(-1,2)
    records, choices = {}, []
    witnessed_draws = np.unique(np.searchsorted(ends, found//2, side="right"))
    for visit,index in enumerate(witnessed_draws):
        if visit % 20 == 0:
            print("Receiver layout",visit,"/",len(witnessed_draws),flush=True)
        obj = snap.geometry[index]
        mat = obj.material_slots[0].material
        if not mat["receiver"]:
            continue
        record = draw_record(snap, obj)
        if record is None:
            continue
        records[index] = record
        span = slice(starts[index], ends[index])
        tri = geo.vertices[geo.faces[span]].astype(float)
        weights = counts[span]+detail[span]
        # Bound topology work on dense draws to the 2 m cells with actual first
        # hits. Within each cell, grow from the seed to the entire connected sheet.
        cells = np.floor(tri.mean(1) / 2).astype("i4")
        _, cell_ids = np.unique(cells, axis=0, return_inverse=True)
        cell_ids = cell_ids.ravel()
        considered = np.flatnonzero(np.isin(cell_ids, cell_ids[weights.any(axis=1)]))
        charts = generate(index, tri, None, None, 3., bool(mat["twoSided"]), 0.,
                          candidates=considered, witnesses=weights, smooth=True)
        for chart in charts:
            votes = int(counts[span][chart.faces, int(chart.back)].sum())
            extra_votes = int(detail[span][chart.faces, int(chart.back)].sum())
            uv = chart.xyz[:, :, chart.axes]
            a, b = uv[:,1]-uv[:,0], uv[:,2]-uv[:,0]
            area = abs(a[:,0]*b[:,1] - a[:,1]*b[:,0]).sum() * .5
            extent = np.ptp(uv, axis=(0,1))
            density = min(float(np.clip(2*np.sqrt((votes+extra_votes/16)*.5/max(area,.001)), 1.5, 6)), 168/max(extent))
            choices.append(Patch(chart, density, votes, extra_votes))
    return records, choices


def reserved_bytes(snap):
    total = 0
    view = snap.doc["view"]
    for key in ("reflectionVisibility","irradianceField"):
        ref = view.get(key)
        if not ref or not ref.get("enabled",True):
            continue
        path = snap.root / ref["uri"].removeprefix("project://")
        if digest(path) != ref["sha256"]:
            raise ValueError("Stale static lighting dependency: " + str(path))
        with path.open("rb") as f:
            header = f.read(16)
        if key == "reflectionVisibility":
            magic, size, layers = struct.unpack("<8sII", header)
            if magic not in (b"GERV0001", b"GERV0002"):
                raise ValueError("Unknown reflection visibility layout")
            total += 2 * size * size * layers
        else:
            total += path.stat().st_size  # Conservative bound, including the file header.
    return total


def bake(project, scene, output, samples, *, contacts=False, subpixel=False, paired=False):
    if paired and not subpixel:
        raise ValueError("Paired indices require the subpixel layout")
    if subpixel and not contacts:
        raise ValueError("Subpixel coverage requires the contact layout")
    if output.exists() or output.with_suffix(".json").exists():
        raise FileExistsError(output)
    begin = time.perf_counter()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    snap = LightmapSnapshot(project.resolve(), scene.resolve())
    snap.build()
    geo = Geometry(snap)
    ends = np.cumsum([len(o.data.polygons) for o in snap.geometry])
    starts = np.r_[0, ends[:-1]]
    camera, survey = camera_hits(snap, geo, ends, .5)
    print("Camera survey complete", camera, flush=True)
    # Resolve subpixel neighbours only in witnessed draws. Neither the shifted
    # coverage check nor a movement/holdout camera enters site selection.
    _, extra = camera_hits(snap, geo, ends, .5, 4)
    records, choices = candidates(snap, geo, starts, ends, survey, extra)
    if not choices:
        raise ValueError("No eligible static receiver in camera survey")
    reserved = reserved_bytes(snap)
    xyz, ns = coarse.pilots(choices)
    print("Testing", len(choices), "sheets with", len(xyz), "pilot sites", flush=True)
    pilot = sample_transport(snap.scene, xyz, ns, samples, output.parent).reshape(-1,27)
    coarse.assess(choices, xyz, ns, pilot, geo)
    patches, width, height, used, table_bytes = coarse.layout(choices, records, reserved)
    contact_stats = {}
    if contacts:
        from contacts import detail_layout, witness_index, protect, include_fringe_draws
        # Sample thin silhouettes independently of display colour and output
        # resolution. Retain the original two surveys for primary allocation.
        witnesses = np.empty((864,1536,3))
        _, fringe = camera_hits(snap, geo, ends, .5, 12, positions=witnesses)
        border_positions = np.empty((360,640,3))
        _, border = camera_hits(snap, geo, ends, .5, 4, positions=border_positions, border=True)
        table_bytes += include_fringe_draws(snap, ends, fringe, used, records, draw_record,
                                            width*4*73.5, contact_stats)
        patches, height, table_bytes = detail_layout(
            snap, geo, patches, starts, ends, used, width, table_bytes, reserved, fringe, border, contact_stats)
        if subpixel:
            from fringes import extend, padded_source, surround, cover_adjacent
            original = len(patches)
            # A 1080p, four-sample geometry survey. No shaded image or
            # displaced validation camera participates in placement.
            samples_xyz = np.empty((2160,3840,3))
            _, thin = camera_hits(snap, geo, ends, .5, 30, positions=samples_xyz, rotated=True)
            side, side_xyz = surround(snap, geo, ends, witnesses[fringe>=0], camera_hits, forward=paired)
            patches, height, table_bytes = extend(
                snap, geo, patches, starts, ends, used, records, draw_record, width, height,
                table_bytes, reserved, thin, np.concatenate((border.ravel(),side)), contact_stats, paired=paired)
    ids = np.zeros((len(geo.faces),2), dtype="<u4")
    rows, positions, normals = [], [], []
    # Reuse centre measurements for the constant tiles.
    nearest = np.full((height,width), -1, dtype=int)
    points = []
    count = len(xyz)
    for chart_id, p in enumerate(patches,1):
        c = p.chart
        ids[starts[c.draw]+np.asarray(c.faces),int(c.back)] = chart_id
    if contacts:
        visible = witness_index(ids, fringe, witnesses)
        # Keep primary projected sheets on their original witness set.
        for key, observations in witness_index(ids,border,border_positions).items():
            if key>contact_stats.get("primaryCharts",len(patches)):
                visible.setdefault(key,observations)
        peripheral = border[border>=0]
        contact_stats.update(borderHits=len(peripheral),borderMapped=int(np.count_nonzero(ids.ravel()[peripheral])))
        inside = fringe[fringe>=0]
        contact_stats.update(fineHits=len(inside), fineMapped=int(np.count_nonzero(ids.ravel()[inside])))
        if subpixel:
            valid = thin >= 0
            labels = ids.ravel()[thin[valid]]
            contact_stats["subpixel"].update(hits=len(labels),mapped=int(np.count_nonzero(labels)))
            point = np.array([False]+[p.chart.size==(1,1) for p in patches])
            fresh = valid & ((ids.ravel()[thin]>original) | point[ids.ravel()[thin]])
            visible.update(witness_index(ids,thin[fresh],samples_xyz[fresh]))
            del samples_xyz, thin, valid, fresh
            overlay = ids.ravel()[side[side>=0]]
            contact_stats["subpixel"].update(sideHits=len(overlay),sideMapped=int(np.count_nonzero(overlay)))
            side_sheets = {}
            for key,observations in witness_index(ids,side,side_xyz).items():
                # A sheet can reach behind the main view. Retain all of
                # its original decisions, including every touched tap.
                if paired and key and not point[key] and (key<=original or key in visible):
                    side_sheets[key] = observations
                    continue
                if key>original:
                    visible.setdefault(key,observations)
            if not paired:
                del side
            del side_xyz
    for chart_id, p in enumerate(patches,1):
        c = p.chart
        x,y = c.offset
        w,h = c.size
        if c.size != (1,1) and np.any(nearest[y:y+h,x:x+w]>=0):
            raise ValueError("Overlapping chart ownership")
        rows.append((AXES.index(c.axes), p.density, *(c.offset-c.origin)))
        if c.size == (1,1):
            if subpixel and chart_id in visible:
                protect(geo, ends, c.draw, p.site[None], p.normal[None], None,
                        visible[chart_id], p, contact_stats)
            points.append((x,y,count))
            count += 1
            positions.append(p.site[None])
            normals.append(p.normal[None])
        elif c.size == (4,4):
            nearest[y:y+h,x:x+w] = p.pilot.start
        else:
            pos, n, grid = coarse.raster(p)
            if contacts and chart_id in visible:
                protect(geo, ends, c.draw, pos, n, grid, visible[chart_id], p, contact_stats)
            if paired and chart_id in side_sheets:
                served = visible[chart_id][0] if chart_id in visible else None
                before = contact_stats["relocated"]
                protect(geo, ends, c.draw, pos, n, grid, side_sheets[chart_id], p, contact_stats,
                        served=served)
                detail = contact_stats["subpixel"]
                detail["sideRelocated"] = detail.get("sideRelocated",0) + contact_stats["relocated"] - before
            nearest[y:y+h,x:x+w] = count+grid
            count += len(pos)
            positions.append(pos)
            normals.append(n)
    # A point chart addresses one L0 centre. Its value must never enter
    # a neighbouring projected chart's lower mips.
    if subpixel:
        padded = nearest.copy()
    if len({(x,y) for x,y,_ in points}) != len(points):
        raise ValueError("Duplicate point address")
    for x,y,site in points:
        if not subpixel and nearest[y,x]>=0:
            raise ValueError("Overlapping chart ownership")
        nearest[y,x] = site
    if paired:
        detail = contact_stats["subpixel"]
        cover_adjacent(geo,starts,ends,used,patches,ids,detail)
        detail.update(sideMappedBeforeExtension=detail["sideMapped"],
                      sideMapped=int(np.count_nonzero(ids.ravel()[side[side>=0]])))
        del side
    _, independent = camera_hits(snap, geo, ends, .19)
    detailed = np.array([False]+[p.density>2 for p in patches])
    def coverage(grid):
        valid = grid[grid>=0]
        charts = ids.ravel()[valid]
        mapped = np.count_nonzero(charts)
        return dict(rays=grid.size, hits=len(valid), mapped=int(mapped), fallback=int(len(valid)-mapped),
                    coarse=int(mapped-np.count_nonzero(detailed[charts])))
    print("Selected",len(patches),"charts,",len(used),"draws, coverage",coverage(independent),flush=True)
    print("Baking", count-len(xyz), "raster sites", flush=True)
    values = pilot
    if positions:
        pos, n = np.concatenate(positions), np.concatenate(normals)
        raster = sample_transport(snap.scene, pos, n, samples, output.parent)
        values = np.concatenate([pilot,raster.reshape(-1,27)])
        xyz, ns = np.concatenate([xyz,pos]), np.concatenate([ns,n])
    atlas, edges, joins = reconstruct(geo, starts, ends, snap, patches, ids, nearest, xyz, ns, values)
    mip_base = padded_source(atlas,nearest,padded) if subpixel else None
    indices = np.concatenate([ids[starts[i]:ends[i]] for i in used])
    actual = (4*(len(indices)|1) if paired else indices.nbytes) + 16*len(rows)
    if actual!=table_bytes or actual+int(width*height*73.5)+reserved>32*1024**2:
        raise ValueError("Directional texture and lookup accounting mismatch")
    seams = measure_edges(atlas, rows, edges, detailed, mip_base=mip_base)
    texture_bytes, files = write_asset(output,snap,scene.resolve(),[records[i] for i in used],
                                      indices,rows,atlas,width,height,mip_base=mip_base,paired=paired)
    report = dict(camera=camera, survey=coverage(survey), independent=coverage(independent), selectionGrid=[128,72],
                  policy="Connected projected sheets, 4x subpixel neighbours, centre residual and visibility refinement",
                  sourceScene=digest(scene), project=digest(project), sha256=digest(output), hashedInputs=len(files),
                  sourceTriangles=len(ids), chartedFront=int(np.count_nonzero(ids[:,0])), chartedBack=int(np.count_nonzero(ids[:,1])),
                  selectedCharts=len(rows), detailedCharts=int(detailed.sum()), coarseCharts=int(len(rows)-detailed.sum()),
                  eligibleCharts=len(choices), selectedDraws=len(used),
                  proceduralDraws=sum(records[i][1]==0xffffffff for i in used),
                  width=width, height=height, textureBytes=texture_bytes, tableBytes=table_bytes,
                  otherLightingBytes=reserved, combinedBytes=texture_bytes+table_bytes+reserved,
                  sites=count, pilotSites=len(pilot), constantTiles=sum(p.chart.size==(4,4) for p in patches),
                  refinementRequested=sum(p.refine for p in patches),
                  refinementDetailed=sum(p.refine and p.density>2 for p in patches),
                  joins=joins, seams=seams,
                  directions=direction_count(samples), samples=1, bounces=6, seconds=round(time.perf_counter()-begin,2),
                  blender=bpy.app.version_string)
    if contacts:
        report["contacts"] = contact_stats
    if paired:
        report["format"] = "GELM0002"
        report["triangles"] = len(indices)
    with output.with_suffix(".json").open("x",encoding="utf8") as f:
        json.dump(report,f,indent=2,default=int)
    print("Completed",report,flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for argument in ("project","scene","output"):
        parser.add_argument("--"+argument, type=Path, required=True)
    parser.add_argument("--samples", type=int, help="Legacy panorama sample count. Spatial uses 16 (2048 rays/site).")
    parser.add_argument("--spatial", action="store_true", help="Build a camera-independent connected surface lightmap")
    parser.add_argument("--lighting-mib", type=int, choices=(32,64,128,256),
                        help="Combined target tier. Defaults to 32 MiB when unspecified.")
    parser.add_argument("--usable-mib", type=int, help="Reduce the tier to a profiled safe allowance")
    parser.add_argument("--bound-scene", type=Path, help="New .gescene with the completed lightmap attached")
    parser.add_argument("--work-dir", type=Path, help="Optional verified transport blocks for a resumed spatial bake")
    parser.add_argument("--contacts",action="store_true",
                        help="Trace thin receiver sheets and guard chart support at intersections")
    parser.add_argument("--subpixel",action="store_true",
                        help="Extend --contacts with denser geometry coverage and independent L0 point packing")
    parser.add_argument("--paired",action="store_true",
                        help="Store up to 65,535 front/back chart IDs using GELM0002 under --subpixel")
    args = parser.parse_args(sys.argv[sys.argv.index("--")+1:])
    if args.spatial:
        if args.contacts or args.subpixel or args.paired or args.samples not in (None, 16):
            parser.error("Use --spatial on its own. Legacy layout switches do not apply.")
        from spatial.build import build
        build(args, draw_record)
    else:
        if any(v is not None for v in (args.lighting_mib, args.usable_mib, args.bound_scene, args.work_dir)):
            parser.error("Lighting tiers and bound scenes require --spatial")
        if args.samples is None:
            args.samples = 8
        if args.samples < 1:
            parser.error("Expected a positive sample count")
        bake(args.project,args.scene,args.output.resolve(),args.samples,contacts=args.contacts,subpixel=args.subpixel,
             paired=args.paired)
