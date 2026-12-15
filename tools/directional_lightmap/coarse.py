"""Budget coarse and detailed footprints on the same connected receiver sheets."""
import numpy as np

from charts import ALIGN
from transport import basis


def closest(chart, targets):
    """Clamp projected test points to this sheet, never to another depth layer."""
    uv = chart.xyz[:, :, chart.axes]
    edge = uv[:, 1:] - uv[:, :1]
    bary = (targets[None] - uv[:, :1]) @ np.linalg.inv(edge)
    inside = (bary.min(-1) >= 0) & (bary.sum(-1) <= 1)
    error = np.where(inside, 0., np.inf)
    xyz = chart.xyz[:, :1] + bary @ (chart.xyz[:, 1:]-chart.xyz[:, :1])
    for a, b in ((0, 1), (1, 2), (2, 0)):
        line = uv[:, b] - uv[:, a]
        delta = targets[None] - uv[:, a:a+1]
        t = np.clip((delta * line[:, None]).sum(-1) / (line*line).sum(-1)[:, None], 0, 1)
        dist = ((delta - t[:, :, None]*line[:, None])**2).sum(-1)
        pos = chart.xyz[:, a:a+1]+t[:, :, None]*(chart.xyz[:, b:b+1]-chart.xyz[:, a:a+1])
        xyz = np.where((dist < error)[:, :, None], pos, xyz)
        error = np.minimum(error, dist)
    f = error.argmin(0)
    return xyz[f, np.arange(len(targets))], chart.normals[f]


def pilots(patches):
    positions, normals = [], []
    first = 0
    for p in patches:
        c = p.chart
        uv = c.xyz[:, :, c.axes]
        lo, hi = uv.min((0, 1)), uv.max((0, 1))
        p.center, p.span = (lo+hi)*.5, hi-lo
        # The centre is an independent test of the four inset samples.
        offsets = np.array([[0,0], [-1,-1], [1,-1], [-1,1], [1,1]]) * .4
        if max(p.span) < .22 and p.hits < 2:
            offsets = offsets[:1]
        xyz, ns = closest(c, p.center+offsets*p.span)
        p.pilot = slice(first, first+len(xyz))
        positions.append(xyz)
        normals.append(ns)
        first += len(xyz)
    return np.concatenate(positions), np.concatenate(normals)


def assess(patches, xyz, normals, values, geo):
    light = np.einsum("ij,ijk->ik", basis(normals), values.reshape(-1, 9, 3)) @ [.2126, .7152, .0722]
    for p in patches:
        q, pos, ns = light[p.pilot], xyz[p.pilot], normals[p.pilot]
        p.residual = float(abs(q[0]-q[1:].mean())) if len(q)>1 else 0.
        p.variation = float(np.ptp(q))
        # Single-site support is allowed only for small, similarly oriented,
        # visible sheets. Take a short air-side segment to each triangle centre.
        c = p.chart
        centers = c.xyz.mean(1)
        p.radius = float(np.linalg.norm(c.xyz-pos[0], axis=2).max())
        p.constant = (p.radius <= .22 and (c.normals @ ns[0]).min() > .97 and
                      all(geo.clear(pos[0]+ns[0]*.001, x+n*.001) for x,n in zip(centers,c.normals)))
        p.occluded = any(n @ ns[0]<.94 or not geo.clear(pos[0]+ns[0]*.001, x+n*.001)
                         for x,n in zip(pos[1:],ns[1:]))
        # Absolute and relative terms suppress refinement driven by Monte Carlo
        # noise in bright areas. The screen estimate alone misses thin strips.
        p.refine = (p.occluded or p.residual > .005+.08*q.mean() or p.variation > .025+.35*q.mean())


def footprint(p, density):
    if density == 0:
        # At L2 a single texel must address its exact centre, even at the
        # endpoints of the chart. Use a positive, sub-ULP scale for GELM0001.
        return (4, 4), 1.e-12
    density = min(density, 168/max(p.span))
    size = np.ceil((p.span*density+4.08)/ALIGN).astype(int)*ALIGN
    return tuple(size), density


def raster(p):
    """Project to the closest real triangle. Replicate only this sheet into its gutter."""
    from mathutils.bvhtree import BVHTree
    from mathutils.kdtree import KDTree
    c = p.chart
    w, h = c.size
    plane = c.xyz[:, :, c.axes]*p.density-c.origin-.5
    vertices = np.zeros((plane.size//2, 3))
    vertices[:, :2] = plane.reshape(-1, 2)
    tree = BVHTree.FromPolygons(vertices.tolist(), np.arange(len(vertices)).reshape(-1, 3).tolist(),
                               all_triangles=True)
    samples, faces, pixels = [], [], []
    nearest = np.full((h, w), -1, dtype=int)
    for y, x in np.ndindex(h, w):
        point, _, face, _ = tree.find_nearest((x,y,0), .73)
        if point is not None:
            nearest[y,x] = len(faces)
            samples.append(point[:2])
            faces.append(face)
            pixels.append((x,y,0))
    if not faces:
        raise ValueError("Connected sheet has no projected sites")
    uv, tri = plane[faces], c.xyz[faces]
    st = np.linalg.solve((uv[:,1:]-uv[:,:1]).transpose(0,2,1),
                         (samples-uv[:,0])[:,:,None])[:,:,0]
    bary = np.maximum(0., np.column_stack((1-st.sum(1), st)))
    bary /= bary.sum(1)[:,None]
    pos = np.einsum("ij,ijk->ik", bary, tri)
    # A clamped corner can coincide with a perpendicular occluder. Stay
    # inside the owning triangle without shifting interior sample centres.
    delta = tri.mean(1)-pos
    step = np.minimum(.02, .001/np.maximum(1.e-12, np.linalg.norm(delta, axis=1)))
    pos += (step*(bary.min(1)<1.e-5))[:,None]*delta
    fill = KDTree(len(pixels))
    for i, pixel in enumerate(pixels):
        fill.insert(pixel, i)
    fill.balance()
    for y,x in zip(*np.where(nearest<0)):
        nearest[y,x] = fill.find((x,y,0))[1]
    return pos, c.normals[faces], nearest


def layout(patches, records, reserved):
    """Every draw pays for both triangle sides. Upgrade only by marginal texel cost."""
    from charts import pack
    tables = sum(8*records[i][4] for i in {p.chart.draw for p in patches})
    available = 32*1024**2-reserved-tables
    # Prefer original witnesses, then the subpixel survey in the same draws.
    order = sorted(patches, key=lambda p:(bool(p.hits), p.hits, p.extra), reverse=True)
    kept, upgrades, fringe, remaining = [], [], [], []
    # Allow for skyline fragmentation, then check actual packed bytes.
    limit = min(available, 512**2*73.5)*.94
    used = 0
    for p in order:
        low = 0 if p.constant else min(2., p.density)
        size, density = footprint(p, low)
        cost = 16+73.5*np.prod(size)
        if used+cost > limit:
            continue
        if not p.hits:
            fringe.append((p.extra/np.sqrt(cost), p, size, density, cost))
            continue
        used += cost
        p.chart.size, p.density_low = size, density
        kept.append(p)
        desired = max(p.density, 5. if p.refine else 0.)
        if p.constant and not p.refine and p.hits<2:
            continue
        target, scale = footprint(p, desired)
        extra = (np.prod(target)-np.prod(size))*73.5
        score = (p.hits+p.extra/16+.5)*(1+p.refine+min(3., 20*p.residual+5*p.variation))
        upgrades.append((score/np.sqrt(1+extra), p, target, scale, extra))
    # Reserve a third for neighbours and small disocclusions. Compare their
    # projected area per unit cost only after covering the primary survey.
    for _, p, target, scale, extra in sorted(upgrades, key=lambda x:x[0], reverse=True):
        if not extra or used+extra <= limit*2/3:
            p.chart.size, p.density_low = target, scale
            used += extra
    for _, p, size, density, cost in sorted(fringe, key=lambda x:x[0], reverse=True):
        if used+cost <= limit:
            p.chart.size, p.density_low = size, density
            kept.append(p)
            used += cost
        elif size == (4,4):
            remaining.append(p)
    if not kept:
        raise ValueError("No connected receiver fits the shared lighting budget")
    draws = sorted({p.chart.draw for p in kept})
    tables = sum(8*records[d][4] for d in draws)+16*len(kept)
    height_limit = int((32*1024**2-reserved-tables)//(512*73.5))
    width, height = pack([p.chart for p in kept], height_limit=height_limit)
    # Reclaim empty, mip-aligned blocks from actual packing, including the
    # skyline reserve. Only already verified single-site sheets qualify.
    free = np.ones((min(512,height_limit)//ALIGN,width//ALIGN), dtype=bool)
    for p in kept:
        x,y = p.chart.offset
        w,h = p.chart.size
        free[y//ALIGN:(y+h)//ALIGN,x//ALIGN:(x+w)//ALIGN] = False
    slots = iter(zip(*np.where(free)))
    for p in remaining:
        if p.chart.draw not in draws:
            continue
        slot = next(slots,None)
        if slot is None:
            break
        y,x = slot
        top = max(height,int((y+1)*ALIGN))
        if reserved+tables+16+width*top*73.5>32*1024**2:
            break
        p.chart.offset = (int(x*ALIGN),int(y*ALIGN))
        p.chart.size, p.density_low = footprint(p,0)
        kept.append(p)
        height, tables = top, tables+16
    for p in kept:
        p.density = p.density_low
        p.chart.origin = p.center*p.density - np.asarray(p.chart.size)*.5
    return kept, width, height, draws, tables
