"""Optional offline support for thin geometry in the existing directional atlas.

Filtered sheets use their original aligned mip guards. A short, visible island
can instead take one constant SH sample at an exact L0 texel centre. A point
address has negligible gradient. Its neighbours never enter its footprint.
"""
from dataclasses import replace
import numpy as np
from mathutils import Vector

from charts import AXES, Chart, connected, pack
from coarse import footprint, closest


def include_fringe_draws(snap, ends, hits, used, records, make_record, budget, stats, *, index_bytes=4):
    """Admit small static draws missed by the primary survey, priced on both sides."""
    draws, votes = np.unique(np.searchsorted(ends, hits[hits>=0]//2, side="right"), return_counts=True)
    pending = []
    for i,n in zip(draws,votes):
        if i in used or not snap.geometry[i].material_slots[0].material["receiver"]:
            continue
        cost = 2*index_bytes*len(snap.geometry[i].data.polygons)
        if cost<=budget:
            pending.append((n/max(1,cost),i,cost))
    spent = 0
    for _,i,cost in sorted(pending,reverse=True):
        if spent+cost>budget:
            continue
        record = make_record(snap,snap.geometry[i])
        if record is None:
            continue
        records[i] = record
        used.append(i)
        spent += cost
    stats["fringeTableBytes"] = spent
    return spent


def witness_index(ids, hits, positions):
    """Index the existing fine survey by actual triangle side."""
    valid = hits >= 0
    charts = ids.ravel()[hits[valid]]
    order = charts.argsort()
    labels, starts = np.unique(charts[order], return_index=True)
    samples = np.split(positions[valid][order], starts[1:])
    faces = np.split(hits[valid][order]//2, starts[1:])
    return dict(zip(labels, zip(samples, faces)))


def protect(geo, ends, draw, pos, normals, grid, visible, patch, stats, *, served=None):
    """Replace a tap behind an intersecting surface by a real same-sheet witness.

    Only sites touched by the survey participate. The closest such receiver
    chooses the side. Do not move sites merely because the camera cannot see
    them, or because a straight chord cuts through a curved sheet.
    """
    c = patch.chart
    visible, faces = visible
    start = ends[draw-1] if draw else 0
    incident = {start+f:normal for f,normal in zip(c.faces,c.normals)}
    def foreign(face):
        return face not in incident and int(np.searchsorted(ends,face,side="right")) not in stats["blended"]

    def intersection(p,n):
        # A first hit at the endpoint is lost by a shortened segment.
        # Test for a crossing surface within the same air-side tolerance.
        return any(abs(n@np.asarray(m))<.98 and foreign(f)
                   for _,m,f,_ in geo.tree.find_nearest_range(Vector(p), .002))

    def separated(p,q):
        d = q-p
        length = np.linalg.norm(d)
        if length <= geo.epsilon:
            return False
        ray = d/length
        while length>geo.epsilon:
            point,_,face,dist = geo.hit(p,ray,length-geo.epsilon)
            if point is None:
                return False
            if foreign(face):
                return True
            # Continue through the sheet's own curved chord and any decals.
            p = np.asarray(point)+geo.epsilon*ray
            length -= dist+geo.epsilon
        return False
    if grid is None:
        # A single constant tap can itself be buried in a crossing sheet.
        sites = np.zeros(len(visible), dtype=int)
        witnesses = visible
        stride = 1
    else:
        def footprint_sites(points):
            uv = points[:,c.axes]*patch.density-c.origin-.5
            floor = np.floor(uv).astype(int)
            taps = floor[:,None]+np.array([[0,0],[1,0],[0,1],[1,1]])
            return grid[taps[:,:,1],taps[:,:,0]].ravel()
        sites = footprint_sites(visible)
        witnesses = np.repeat(visible,4,axis=0)
        stride = 4
        if served is not None:
            free = ~np.isin(sites,footprint_sites(served))
            if not free.any():
                return
            sites,witnesses = sites[free],witnesses[free]
            faces = np.repeat(faces,4)[free]
            stride = 1
    dist = np.linalg.norm(witnesses-pos[sites],axis=1)
    ordered = np.lexsort((dist,sites))
    _, first = np.unique(sites[ordered],return_index=True)
    for a,b in zip(first,np.r_[first[1:],len(ordered)]):
        j = ordered[a]
        i = sites[j]
        n = normals[i]
        anchor = witnesses[j]
        face_normal = incident[faces[j//stride]]
        origin = anchor+face_normal*.002
        contact = intersection(pos[i],n)
        if not contact and not separated(origin,pos[i]+n*.002):
            continue
        # The closest hit can itself touch the crossing surface. Offsetting
        # it along a bevel normal then sends the start below that surface,
        # rejecting every good replacement. In that case use the nearest
        # clear camera hit on the same side of the same footprint as anchor.
        invalid_anchor = contact and intersection(anchor,face_normal)
        for k in ordered[a:b]:
            p,m = witnesses[k],incident[faces[k//stride]]
            if grid is None and ((c.normals@m).min()<.94 or
                                 np.linalg.norm(c.xyz-p,axis=2).max()>.22 or
                                 np.abs((c.xyz-p)@m).max()>.035):
                continue
            if intersection(p,m):
                continue
            if invalid_anchor:
                if face_normal@m<.94 or np.linalg.norm(p-anchor)>.22:
                    continue
                stats["reanchored"] += 1
            elif separated(origin,p+.002*m):
                continue
            if grid is None:
                stats["subpixel"]["relocatedPoints"] += 1
            pos[i],normals[i] = p,m
            stats["relocated"] += 1
            stats["nearIntersection"] += int(contact)
            break
        else:
            stats["noClearWitness"] += 1


def split(chart, visible, maximum=64):
    """Return small connected same-side parts or leave the original projection."""
    xyz = chart.xyz
    centers = xyz.mean(1)
    if np.max(np.linalg.norm(xyz-centers[:,None],axis=2)) > .44:
        return None
    _, vi = np.unique(np.round(xyz.reshape(-1,3),5),axis=0,return_inverse=True)
    vi = vi.reshape(-1,3)
    coords = np.column_stack((centers/.22,chart.normals/.32))
    parts = []
    todo = [np.arange(len(xyz))]
    while todo:
        ids = todo.pop()
        pos = centers[ids]
        chosen = np.argmin(np.linalg.norm(pos-pos.mean(0),axis=1))
        i = ids[chosen]
        n = chart.normals[i]
        delta = xyz[ids]-centers[i]
        # Keep incident normals and the physical extent of each individual
        # sample bounded, including the vertices outside the visible area.
        if ((chart.normals[ids]@n).min() >= .94 and
            np.linalg.norm(delta,axis=2).max() <= .22 and
            np.abs(delta@n).max() <= .035 and
            all(visible(centers[i]+.001*n,centers[k]+.001*chart.normals[k]) for k in ids if k!=i)):
            sub = replace(chart, xyz=xyz[ids], faces=np.asarray(chart.faces)[ids],
                          normals=chart.normals[ids], size=(1,1))
            parts.append((sub,centers[i],n))
            if len(parts)>maximum:
                return None
            continue
        if len(ids)==1:
            # The centroid of a very thin triangle can lie far from the
            # midpoint of its long edge. Use the nearest interior point if
            # it meets the same support bound, including all vertices.
            sub = replace(chart, xyz=xyz[ids], faces=np.asarray(chart.faces)[ids],
                          normals=chart.normals[ids], size=(1,1))
            pts = xyz[i][:,chart.axes]
            center = (pts.min(0)+pts.max(0))*.5
            mid = closest(sub, center[None])[0][0]
            mid += .02*(centers[i]-mid)
            if (np.linalg.norm(xyz[i]-mid,axis=1).max()>.22 or
                not visible(mid+.001*n,centers[i]+.001*n) or len(parts)>=maximum):
                return None
            parts.append((sub,mid,n))
            continue
        axis = np.ptp(coords[ids],axis=0).argmax()
        order = ids[np.argsort(coords[ids,axis],kind="stable")]
        for half in np.array_split(order,2):
            for group in connected(vi[half],np.zeros(len(half),int),chart.normals[half]):
                todo.append(half[group])
    return parts


def unseen(snap,geo,starts,ends,used,mapped,extra,blended,*,witnessed_only=False,shifted=False):
    """Find visible slivers missed by a centre raster. Check sides and depth.

    Triangles may have no survey hits even at the final resolution. Test their
    projected centres in a small guard band, plus inset corners of long faces.
    Keep the draw set fixed so an ornament cannot add a large triangle table.
    """
    _,camera,frame = next(c for c in snap.cameras if c[1]["primary"])
    m = np.asarray(frame)
    eye = m[:3,3]
    slope = np.tan(np.radians(camera["verticalFovDegrees"])*.5)
    counts = np.bincount(extra[extra>=0],minlength=2*len(geo.faces)).reshape(-1,2)
    two = np.array([o.material_slots[0].material["twoSided"] for o in snap.geometry])

    def open_to(p):
        delta = p-eye
        length = np.linalg.norm(delta)
        ray = delta/max(length,1.e-9)
        origin = eye
        while length>geo.epsilon:
            point,n,face,dist = geo.hit(origin,ray,length-geo.epsilon)
            if point is None:
                return True
            owner = int(np.searchsorted(ends,face,side="right"))
            if owner not in blended and (two[owner] or n.dot(ray)<=0):
                return False
            origin = np.asarray(point)+geo.epsilon*ray
            length -= dist+geo.epsilon
        return True

    for draw in used:
        lo,hi = starts[draw],ends[draw]
        if witnessed_only and not counts[lo:hi].any():
            continue
        tri = geo.vertices[geo.faces[lo:hi]].astype(float)
        center = tri.mean(1)
        to_eye = eye-center
        view = to_eye@m[:3,:3]
        cross = np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0])
        mag = np.linalg.norm(cross,axis=1)
        facing = np.einsum("ij,ij->i",cross,to_eye)
        back = (facing<0).astype(int)
        if shifted:
            # A one-sided face can become visible after translating the
            # camera. A real hit on the opposite side takes precedence over
            # an empty vote at the original eye.
            index = np.arange(lo,hi)
            flip = (counts[index,back]==0) & (counts[index,1-back]>0)
            back[flip] = 1-back[flip]
        votes = counts[np.arange(lo,hi),back]
        guard = ((view[:,2]>.05) & (np.abs(view[:,0]) < view[:,2]*slope*2.) &
                 (np.abs(view[:,1]) < view[:,2]*slope*1.16))
        eligible = votes>0 if witnessed_only else guard | (votes>0)
        selection = (eligible & (mag>1.e-9) & (two[draw] | (back==0)) &
                     ~mapped[np.arange(lo,hi),back])
        ix = np.flatnonzero(selection)
        if not len(ix):
            continue
        # A real raster hit survives regardless of centroid visibility.
        radius = np.linalg.norm(tri[ix]-center[ix,None],axis=2).max(1)
        ok = np.array([votes[i] or open_to(center[i]) or
                       (r>.04 and any(open_to(.2*center[i]+.8*x) for x in tri[i]))
                       for i,r in zip(ix,radius)],dtype=bool)
        ix = ix[ok]
        if not len(ix):
            continue
        normals = cross[ix]/mag[ix,None]*(1-2*back[ix,None])
        axis = np.abs(normals).argmax(1)
        side = back[ix]*6+2*axis+(normals[np.arange(len(ix)),axis]<0)
        _,vi = np.unique(np.round(tri[ix].reshape(-1,3),5),axis=0,return_inverse=True)
        # Rank by projected area, independent of illumination or material.
        projected = np.abs(facing[ix])/np.maximum(.1,view[ix,2])**3
        for group in connected(vi.reshape(-1,3),side,normals):
            idx = ix[group]
            chart = Chart(draw,idx,tri[idx],normals[group],AXES[axis[group[0]]],
                          bool(back[idx[0]]),None,None)
            yield chart,int(votes[idx].sum()),float(projected[group].sum())


def detail_layout(snap,geo,original,starts,ends,used,width,table_bytes,reserved,extra,border,stats):
    """Keep all existing receivers. Trade redundant gutters for local point samples."""
    tri_bytes = table_bytes-16*len(original)
    stats.update(relocated=0,nearIntersection=0,reanchored=0,noClearWitness=0,blended=[i for i,o in enumerate(snap.geometry)
        if snap.document(snap.path(o.material_slots[0].material["sourceUri"]))["kind"]=="Transparent"])
    mapped = np.zeros((len(geo.faces),2),bool)
    fixed, points, candidates = [], [], []
    for p in original:
        c = p.chart
        mapped[starts[c.draw]+np.asarray(c.faces),int(c.back)] = True
        # Keep all primary faces. Only split low-vote primary patches with
        # no pilot refinement request. Price the extra transform rows too.
        if (not p.hits or (p.hits<=2 and not p.refine)) and c.size in ((4,4),(8,8)):
            parts = split(c,geo.clear,maximum=int(.7*np.prod(c.size)))
            if parts:
                points.extend(parts)
                continue
        fixed.append(p)
    print("Retained",len(fixed),"filtered or full tiles and",len(points),"detail points",flush=True)
    def price(c,votes,area):
        parts = split(c,geo.clear)
        if parts:
            cost = len(parts)*89.5
            item = parts
        else:
            p = replace(original[0],chart=c,hits=0,extra=votes,density=2.)
            uv=c.xyz[:,:,c.axes]
            p.center=(uv.min((0,1))+uv.max((0,1)))*.5
            p.span=np.ptp(uv,axis=(0,1))
            c.size,p.density = footprint(p,p.density)
            p.refine=False
            c.origin=p.center*p.density-np.asarray(c.size)*.5
            cost=16+73.5*np.prod(c.size)
            item=p
        return votes,area,cost,item
    for candidate in unseen(snap,geo,starts,ends,used,mapped,extra,stats["blended"]):
        candidates.append(price(*candidate))
    # Keep space for packing. Pack compact points *after* skyline placement,
    # using only entire blocks with no varying chart at any mip.
    baseline = sum(np.prod(p.chart.size) for p in fixed)
    allowance = (32*1024**2-reserved-tri_bytes-16*len(fixed)-89.5*len(points)
                 -73.5*baseline)
    remaining = allowance-73.5*width*6
    choose = sorted(candidates,key=lambda t:(t[0]>0,t[0]/np.sqrt(t[2]),(t[1]*65536+1)/t[2]),reverse=True)
    selected = 0
    for votes,area,cost,item in choose:
        if cost>remaining:
            continue
        if isinstance(item,list):
            points.extend(item)
        else:
            fixed.append(item)
        remaining -= cost
        selected += 1
    if not points:
        return original, max(p.chart.offset[1]+p.chart.size[1] for p in original),table_bytes
    table_bytes=tri_bytes+16*(len(fixed)+len(points))
    limit=min(width,int((32*1024**2-reserved-table_bytes)//(width*73.5))//4*4)
    # Reuse slack after primary admission. Reserve all aligned texture rows
    # first and price transform rows separately so the guard can never evict
    # a primary receiver or force the atlas to shed a mip.
    primary=len(fixed)+len(points)
    for c in [p.chart for p in fixed]+[c for c,_,_ in points]:
        mapped[starts[c.draw]+np.asarray(c.faces),int(c.back)] = True
    rim=[price(*candidate) for candidate in unseen(snap,geo,starts,ends,used,mapped,
         border,stats["blended"],witnessed_only=True)]
    space=limit*width-sum(np.prod(p.chart.size) for p in fixed)-len(points)
    row_bytes=32*1024**2-reserved-table_bytes-limit*width*73.5
    append=[]
    for votes,area,cost,item in sorted(rim,key=lambda t:t[0]/np.sqrt(t[2]),reverse=True):
        compact=isinstance(item,list)
        count=len(item) if compact else 1
        size=count if compact else np.prod(item.chart.size)
        if size>space or 16*count>row_bytes:
            continue
        if compact:
            points.extend(item)
        else:
            append.append(item)
        space-=size
        row_bytes-=16*count
        table_bytes+=16*count
    stats.update(primaryCharts=primary,borderCharts=len(fixed)+len(append)+len(points)-primary)
    stats.update(eligible=len(candidates),added=selected,projected=len(fixed)+len(append),pointSites=len(points),
                 spareBeforeDetail=allowance,requestedBytes=sum(x[2] for x in choose))
    print("Detail budget",stats,flush=True)
    w,top=pack([p.chart for p in fixed+append],height_limit=limit)
    if w!=width:
        raise ValueError("Detail atlas width changed")
    free=np.ones((limit,width),bool)
    for p in fixed+append:
        x,y=p.chart.offset
        w,h=p.chart.size
        free[y:y+h,x:x+w]=False
    yx=np.argwhere(free)
    if len(yx)<len(points):
        raise ValueError("Point coverage exceeds remaining atlas storage")
    for (c,site,normal),(y,x) in zip(points,yx):
        c.offset=int(x),int(y)
        c.origin=np.array([-.5,-.5])
        p=replace(original[0],chart=c,density=1.e-12,hits=0,extra=0)
        p.refine=False
        p.site,p.normal=site,normal
        fixed.append(p)
    height=max(top,(1+int(yx[len(points)-1,0])//4)*4)
    return fixed+append,height,table_bytes
