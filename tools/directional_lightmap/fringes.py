"""Optional coverage of thin receivers, with separate L0 point storage and padded mips."""
from dataclasses import replace

import numpy as np

from charts import ALIGN, pack
from coarse import footprint
from contacts import include_fringe_draws, split, unseen


def surround(snap, geo, ends, visible, survey, *, forward=False):
    """Find surfaces that open up near the frustum sides during navigation."""
    _,camera,frame = next(c for c in snap.cameras if c[1]["primary"])
    matrix = np.asarray(frame)
    eye, axes = matrix[:3,3], matrix[:3,:3]
    depth = np.linalg.norm(visible-eye,axis=1).min()
    half = np.arctan(np.tan(np.radians(camera["verticalFovDegrees"])*.5)*16/9)
    hits, points = [], []
    for sign in (-1,1):
        # Extend both sides by a field of view, with overlap. Move halfway
        # towards the nearest geometry along each frustum edge for parallax.
        a = sign*1.5*half
        c,s = np.cos(a), np.sin(a)
        pose = matrix.copy()
        pose[:3,:3] = axes @ [[c,0,-s],[0,1,0],[s,0,c]]
        offset = axes @ [sign*np.sin(half),0,-np.cos(half)]
        for origin in (eye,eye+.5*depth*offset):
            if origin is not eye and not geo.clear(eye,origin):
                continue
            pose[:3,3] = origin
            xyz = np.empty((288,512,3))
            _,field = survey(snap,geo,ends,.5,4,positions=xyz,pose=pose)
            hits.append(field.ravel())
            points.append(xyz.reshape(-1,3))
            if forward and origin is not eye:
                # A sideways step can reveal faces straight ahead, behind
                # foreground occluders, outside the rotated frustum.
                pose[:3,:3] = axes
                xyz = np.empty((288,512,3))
                _,field = survey(snap,geo,ends,.5,4,positions=xyz,pose=pose)
                hits.append(field.ravel())
                points.append(xyz.reshape(-1,3))
    return np.concatenate(hits),np.concatenate(points)


def slots(p):
    """Only lend L0 texels strictly outside the projected sheet and its guard.

    Support for a bilinear tap reaches one texel from the lookup position.
    Retain another 1.5 for a 4x MSAA edge with a centre outside the primitive
    and a derivative just below two texels per pixel. Round outwards for FP32.
    The low mips are built independently, from the original filtered gutter.
    """
    c = p.chart
    uv = c.xyz[:, :, c.axes] * p.density - c.origin
    lo, hi = uv.min((0, 1)), uv.max((0, 1))
    x, y = (np.arange(int(size))+.5 for size in c.size)
    return ((x < lo[0]-2.51) | (x > hi[0]+2.51))[None, :] | (
        (y < lo[1]-2.51) | (y > hi[1]+2.51))[:, None]


def extend(snap, geo, patches, starts, ends, used, records, draw_record, width, height,
           table_bytes, reserved, hits, border, stats, *, paired=False):
    """Retain every previous chart, including IDs and transport site order."""
    filtered = [p for p in patches if p.chart.size != (1, 1)]
    points = [p for p in patches if p.chart.size == (1, 1)]
    blocked = sum(int(np.prod(p.chart.size)) for p in filtered)
    spare = width*height-blocked-len(points)+sum(int(slots(p).sum()) for p in filtered)
    band = width*ALIGN
    budget = 32*1024**2-reserved
    votes = np.concatenate((hits.ravel(), border.ravel()))
    detail = dict(relocatedPoints=0)
    original_height = height
    if paired:
        # Price all previously admitted draws first. Spend at most half
        # the recovered space on new draw ranges. Reserve every remaining
        # transform and account for the odd word boundary before packing.
        triangles = sum(records[i][4] for i in used)
        if len(patches)>65535 or triangles>3*1024**2:
            raise ValueError("Base layout exceeds paired capacity; use the wide layout")
        table_bytes = 4*triangles+16*len(patches)
        remaining = budget-table_bytes-int(73.5*width*height)-4
        transforms = 16*(65535-len(patches))
        allowance = min(remaining//2,remaining-transforms,4*(3*1024**2-triangles))
        table_bytes += include_fringe_draws(snap, ends, votes, used, records, draw_record,
                                            max(0,allowance), detail, index_bytes=2)
        triangles = sum(records[i][4] for i in used)
        if triangles%2==0:
            table_bytes += 4
        area = budget-table_bytes-transforms
        height = min(512,int(area//(band*73.5))*ALIGN)
        if height<original_height:
            raise ValueError("Cannot retain the primary atlas under the paired table budget")
    else:
        # Reclaim whole aligned bands for tables. Estimate one 16-byte
        # transform per spare point, with two bands for the side surveys.
        slack = min(width*height-blocked-band, spare//2)
        if slack < band:
            stats["subpixel"] = dict(added=0, relocatedPoints=0, reason="No free aligned band")
            return patches, height, table_bytes
        height -= min(slack//band, 2+int(np.ceil(spare*16/(band*73.5))))*ALIGN
        available_bytes = budget-int(73.5*width*height)-table_bytes
        table_bytes += include_fringe_draws(snap, ends, votes, used, records, draw_record,
                                            min(available_bytes,available_bytes//2+band*73.5), detail)
    trim = (original_height-height)//ALIGN
    max_bytes = budget-int(73.5*width*height)
    mapped = np.zeros((len(geo.faces),2),bool)
    for p in patches:
        c = p.chart
        mapped[starts[c.draw]+np.asarray(c.faces),int(c.back)] = True
    choices = []
    primary = np.bincount(hits[hits>=0],minlength=2*len(geo.faces)) if paired else None
    for c, n, area in unseen(snap, geo, starts, ends, used, mapped, votes, stats["blended"], shifted=paired):
        parts = split(c, geo.clear)
        if parts:
            addition = []
            for chart, pos, normal in parts:
                chart.origin = np.array([-.5,-.5])
                p = replace(patches[0],chart=chart,density=1.e-12,hits=0,extra=0)
                p.refine, p.site, p.normal = False, pos, normal
                addition.append(p)
            size = len(parts)
        else:
            p = replace(patches[0],chart=c,hits=0,extra=n,density=2.)
            uv = c.xyz[:,:,c.axes]
            p.center = (uv.min((0,1))+uv.max((0,1)))*.5
            p.span = np.ptp(uv,axis=(0,1))
            c.size, p.density = footprint(p,p.density)
            c.origin = p.center*p.density - np.asarray(c.size)*.5
            p.refine = False
            addition = [p]
            size = int(np.prod(c.size))
        cost = 16*len(addition)+73.5*size
        inside = paired and primary[2*(starts[c.draw]+np.asarray(c.faces))+int(c.back)].any()
        choices.append(((inside,n>0,n/np.sqrt(cost),(area*65536+1)/cost),addition,size,bool(parts)))
    available = width*height-blocked-band
    free = spare-trim*band
    extra = []
    for _, items, size, compact in sorted(choices,key=lambda t:t[0],reverse=True):
        if paired and len(patches)+len(extra)+len(items)>65535:
            continue
        if table_bytes+16*len(items)>max_bytes or (not compact and size>available):
            continue
        expense = size if compact else size-int(slots(items[0]).sum())
        if expense>free:
            continue
        if not compact:
            available -= size
            filtered.extend(items)
        else:
            points.extend(items)
        extra.extend(items)
        free -= expense
        table_bytes += 16*len(items)
    w, top = pack([p.chart for p in filtered],height_limit=height)
    if w!=width or top>height:
        raise ValueError("Filtered sheets exceed aligned budget")
    vacant = np.ones((height,width),bool)
    borrow = np.zeros_like(vacant)
    for p in filtered:
        x,y = p.chart.offset
        w,h = p.chart.size
        vacant[y:y+h,x:x+w] = False
        borrow[y:y+h,x:x+w] = slots(p)
    xy = np.vstack((np.argwhere(vacant),np.argwhere(borrow)))
    if len(xy)<len(points) or table_bytes>max_bytes:
        raise ValueError("Point charts exceed shared budget")
    for p,(y,x) in zip(points,xy):
        p.chart.offset = (int(x),int(y))
    if paired and len(points)<=int(vacant.sum()):
        last = max((p.chart.offset[1]+1 for p in points), default=0)
        height = max(top,((last+ALIGN-1)//ALIGN)*ALIGN)
        trim = (original_height-height)//ALIGN
    detail.update(added=len(extra),addedPoints=len(points)-sum(p.chart.size==(1,1) for p in patches),
                  filtered=len(filtered),original=len(patches),points=len(points),bands=trim,
                  borrowed=max(0,len(points)-int(vacant.sum())),unused=len(xy)-len(points))
    stats["subpixel"] = detail
    print("Thin receiver layout",detail,flush=True)
    return patches+extra, height, table_bytes


def padded_source(atlas, nearest, old):
    """Restore the filtered sheet's edge extension before downsampling.

    Every overwritten gutter site still has a primary L0 texel. Copy all
    channels including fade after continuity correction, without re-evaluation.
    """
    rows = (nearest != old) & (old >= 0)
    if not rows.any():
        return None
    sites, representatives = np.unique(nearest.ravel(),return_index=True)
    replaced = old[rows]
    index = np.searchsorted(sites,replaced)
    if np.any(index>=len(sites)) or not np.array_equal(sites[index],replaced):
        raise ValueError("A filtered site lost its last representative")
    result = atlas.copy()
    result[rows] = atlas.reshape(-1,28)[representatives[index]]
    return result


def cover_adjacent(geo, starts, ends, used, patches, ids, stats):
    """Close undersampled holes within the physical support of a constant chart.

    Apply after contact relocation. Every new face must share a unique
    reversed edge on this draw and pass the original point's support tests.
    Never accumulate distance or normal variation along a chain of faces.
    """
    compact = np.array([False]+[p.chart.size==(1,1) for p in patches])
    anchors = np.zeros((len(compact),3))
    directions = np.zeros_like(anchors)
    for i in np.flatnonzero(compact):
        anchors[i], directions[i] = patches[i-1].site, patches[i-1].normal
    added = blocked = 0
    for draw in used:
        lo,hi = starts[draw],ends[draw]
        table = ids[lo:hi]
        if not compact[table].any():
            continue
        tri = geo.vertices[geo.faces[lo:hi]].astype(float)
        cross = np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])
        magnitude = np.linalg.norm(cross,axis=1)
        normals = cross/np.maximum(1.e-9,magnitude[:,None])
        center = tri.mean(1)
        # Weld UV seams as for chart construction. Exclude degenerate,
        # non-manifold and coincident edges with the same winding.
        _,v = np.unique(np.round(tri.reshape(-1,3),5),axis=0,return_inverse=True)
        a = v.ravel().astype(np.int64)
        b = np.roll(a.reshape(-1,3),-1,axis=1).ravel()
        keys = np.minimum(a,b)*len(a)+np.maximum(a,b)
        order = np.argsort(keys,kind="stable")
        _,first,count = np.unique(keys[order],return_index=True,return_counts=True)
        first = first[count==2]
        e,f = order[first],order[first+1]
        valid = (a[e]!=b[e]) & (a[e]==b[f]) & (e//3!=f//3)
        left,right = e[valid]//3,f[valid]//3
        src,dst = np.r_[left,right],np.r_[right,left]
        for back in (0,1):
            labels = table[:,back]
            frontier = compact[labels]
            if not frontier.any():
                continue
            unit = normals*(1-2*back)
            groups = {}
            while frontier.any():
                ix = np.flatnonzero(frontier[src] & (labels[dst]==0) & (magnitude[dst]>1.e-9))
                if not len(ix):
                    break
                owner,face = labels[src[ix]],dst[ix]
                delta = tri[face]-anchors[owner,None]
                good = ((np.einsum("ij,ij->i",unit[face],directions[owner])>=.94) &
                        (np.linalg.norm(delta,axis=2).max(1)<=.22) &
                        (np.abs(np.einsum("ijk,ik->ij",delta,directions[owner])).max(1)<=.035))
                face,owner = face[good],owner[good]
                distance = np.linalg.norm(center[face]-anchors[owner],axis=1)
                frontier = np.zeros(len(labels),bool)
                for j in np.lexsort((owner,distance,face)):
                    i,k = face[j],owner[j]
                    if labels[i]:
                        continue
                    origin = anchors[k]+.001*directions[k]
                    end = center[i]+.001*unit[i]
                    if not geo.clear(origin,end) or not all(
                            geo.clear(origin,end+.8*(p-center[i])) for p in tri[i]):
                        blocked += 1
                        continue
                    labels[i] = k
                    frontier[i] = True
                    groups.setdefault(k,[]).append(i)
                    added += 1
            for k,faces in groups.items():
                c = patches[k-1].chart
                c.faces = np.concatenate((np.asarray(c.faces,dtype=int),faces))
                c.xyz = np.concatenate((c.xyz,tri[faces]))
                c.normals = np.concatenate((c.normals,unit[faces]))
    stats.update(adjacentSides=added,blockedExtensions=blocked)
