"""Generate per-instance UV2 from connected, consistently projected static triangles."""
from collections import defaultdict
from dataclasses import dataclass

import numpy as np
from mathutils.kdtree import KDTree


AXES = ((1, 2), (0, 2), (0, 1))
ALIGN = 4  # Two mip reductions. Each chart keeps a full gutter at the coarsest level.


@dataclass
class Chart:
    draw: int
    faces: np.ndarray
    xyz: np.ndarray
    normals: np.ndarray
    axes: tuple
    back: bool
    origin: np.ndarray
    size: tuple
    offset: tuple = (0, 0)


def overlaps(a, b):
    """Positive-area overlap only. Common edges and corners are valid UV seams."""
    for tri in (a, b):
        edges = np.roll(tri, 1, axis=0) - tri
        axes = np.column_stack((-edges[:, 1], edges[:, 0]))
        aa, bb = a @ axes.T, b @ axes.T
        if np.any(np.minimum(aa.max(0), bb.max(0)) - np.maximum(aa.min(0), bb.min(0)) <= 1e-11):
            return False
    return True


def sheets(triangles, ids, axes, density):
    # Signed dominant-axis projection can fold around a curved surface. Split
    # overlapping faces before packing, even when a fold is smaller than a texel.
    layers = []
    # Large architectural faces must not allocate a fine spatial bin for every
    # square decimetre of a slab. Bin size only accelerates the exact overlap test.
    projected = triangles[ids][:, :, axes]
    lower, upper = projected.min(1), projected.max(1)
    span = (upper-lower).max()
    grid = min(max(density, 12.), 24 / max(span, 1e-9))
    bins_lo = np.floor(lower * grid).astype(int)
    bins_hi = np.floor(upper * grid).astype(int)
    edges = np.roll(projected,1,axis=1)-projected
    separating = np.stack((-edges[:,:,1],edges[:,:,0]),axis=-1)
    own = np.einsum("ivd,iad->iva",projected,separating)
    own_lo,own_hi = own.min(1),own.max(1)
    for local,i in enumerate(ids):
        lo, hi = bins_lo[local],bins_hi[local]
        cells = [(x, y) for y in range(lo[1], hi[1]+1) for x in range(lo[0], hi[0]+1)]
        for members, bins in layers:
            nearby = {j for cell in cells for j in bins.get(cell, ())}
            peers = np.fromiter(nearby,dtype=int)
            peers = peers[np.all((lower[peers]<upper[local]) & (upper[peers]>lower[local]),axis=1)]
            if not len(peers):
                break
            # Same six separating axes as overlaps(), tested together. Shared
            # edges are legal, including mesh UV seams with duplicated vertices.
            a = projected[peers] @ separating[local].T
            b = np.einsum("vd,nad->nva",projected[local],separating[peers])
            first = np.minimum(own_hi[local],a.max(1))-np.maximum(own_lo[local],a.min(1))
            second = np.minimum(own_hi[peers],b.max(1))-np.maximum(own_lo[peers],b.min(1))
            if not np.any(np.all(first>1e-11,axis=1) & np.all(second>1e-11,axis=1)):
                break
        else:
            members, bins = [], defaultdict(list)
            layers.append((members, bins))
        members.append(i)
        for cell in cells:
            bins[cell].append(local)
    return [part for part, _ in layers]


def connected(indices, sides, normals=None):
    """Weld UV splits for connectivity. Optional normal test cuts sharp edges."""
    edges = {}
    parent = list(range(len(indices)))

    def root(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    for i, (a, b, c) in enumerate(indices):
        for u, v in ((a, b), (b, c), (c, a)):
            key = (sides[i], min(u, v), max(u, v))
            j = edges.get(key)
            if j is None:
                edges[key] = i
            elif normals is None or normals[i] @ normals[j] >= .8660254:
                parent[root(i)] = root(j)
    groups = defaultdict(list)
    for i in range(len(indices)):
        groups[root(i)].append(i)
    return groups.values()


def generate(draw, triangles, lo, hi, density, double_sided, min_area, *, candidates=None, witnesses=None,
             smooth=False):
    center = triangles.mean(1)
    cross = np.cross(triangles[:, 1]-triangles[:, 0], triangles[:, 2]-triangles[:, 0])
    lengths = np.linalg.norm(cross, axis=1)
    if candidates is None:
        selected = np.flatnonzero(np.all((center >= lo) & (center <= hi), axis=1) & (lengths > 1e-9))
    else:
        selected = candidates[lengths[candidates] > 1e-9]
    if not len(selected):
        return []
    normals = cross / np.maximum(lengths[:, None], 1e-12)
    axis = np.abs(normals).argmax(1)
    side = axis * 2 + (normals[np.arange(len(axis)), axis] < 0)
    # Weld UV0 splits for connectivity only. Preserve native triangle order for lookup.
    vertices = np.round(triangles[selected].reshape(-1, 3), 5)
    _, indices = np.unique(vertices, axis=0, return_inverse=True)
    indices = indices.reshape(-1, 3)
    islands = connected(indices, side[selected], normals[selected] if smooth else None)
    charts = []
    for island in islands:
        ids = selected[island]
        if lengths[ids].sum() * .5 < min_area:
            continue
        if witnesses is not None and not witnesses[ids].any():
            continue
        axes = AXES[axis[ids[0]]]
        layers = sheets(triangles, ids, axes, density)
        if smooth and len(layers) > 1:
            # Removing an overlapping fold can disconnect the rest of a layer.
            parts = []
            for layer in layers:
                vi = indices[np.searchsorted(selected, layer)]
                for group in connected(vi, side[layer], normals[layer]):
                    parts.append(np.asarray(layer)[group])
        else:
            parts = layers
        for part in parts:
            xyz = triangles[part]
            uv = xyz[:, :, axes] * density
            origin = uv.min((0, 1)) - ALIGN - .5
            extent = np.ceil((uv.max((0, 1))-origin + ALIGN + .5)/ALIGN).astype(int)*ALIGN
            for back in ((False, True) if double_sided else (False,)):
                if witnesses is not None and not witnesses[part, int(back)].any():
                    continue
                charts.append(Chart(draw, part, xyz, -normals[part] if back else normals[part],
                                    axes, back, origin, tuple(extent)))
    return charts


def pack(charts, maximum=512, height_limit=None):
    # Skyline packing on aligned columns keeps disjoint ownership at every stored mip.
    order = sorted(charts, key=lambda c: (-c.size[1], -c.size[0]))
    for width in (64, 128, 256, 512):
        if width > maximum:
            break
        limit = width if height_limit is None else min(width, height_limit)
        heights = np.zeros(width // ALIGN, dtype=int)
        for c in order:
            w, h = c.size
            if w > width or h > limit:
                break
            spans = np.lib.stride_tricks.sliding_window_view(heights, w // ALIGN).max(1)
            x = int(spans.argmin())
            y = int(spans[x])
            if y + h > limit:
                break
            c.offset = (x*ALIGN, y)
            heights[x:x+w//ALIGN] = y + h
        else:
            return width, int(max(heights))
    raise ValueError("UV2 footprint exceeds the one-atlas pilot budget")


def raster(chart, density):
    """Map texel centres to the closest point on this chart. Gutters replicate its edge."""
    w, h = chart.size
    dist = np.full((h, w), np.inf)
    points = np.empty((h, w, 3))
    normals = np.empty_like(points)
    for xyz, normal in zip(chart.xyz, chart.normals):
        uv = xyz[:, chart.axes] * density - chart.origin - .5
        lo = np.maximum(0, np.ceil(uv.min(0)-.72).astype(int))
        hi = np.minimum([w-1, h-1], np.floor(uv.max(0)+.72).astype(int))
        yy, xx = np.mgrid[lo[1]:hi[1]+1, lo[0]:hi[0]+1]
        p = np.stack((xx, yy), axis=-1)
        # Interior barycentrics plus the closest point on each triangle edge.
        inv = np.linalg.inv((uv[1:] - uv[0]).T)
        bary = (p-uv[0]) @ inv.T
        inside = (bary.min(-1) >= 0) & (bary.sum(-1) <= 1)
        error = np.where(inside, 0., np.inf)
        world = xyz[0] + bary @ (xyz[1:]-xyz[0])
        for a, b in ((0, 1), (1, 2), (2, 0)):
            edge = uv[b]-uv[a]
            t = np.clip((p-uv[a]) @ edge / (edge @ edge), 0, 1)
            d = np.sum((p-uv[a]-t[..., None]*edge)**2, axis=-1)
            better = d < error
            world[better] = xyz[a]+t[better, None]*(xyz[b]-xyz[a])
            error = np.minimum(error, d)
        accept = (error < dist[yy, xx]) & (error <= .52)
        y, x = yy[accept], xx[accept]
        points[y, x], normals[y, x], dist[y, x] = world[accept], normal, error[accept]
    y, x = np.where(np.isfinite(dist))
    if not len(x):
        raise ValueError("Chart has no bake sites")
    nearest = np.empty((h, w), dtype=int)
    nearest[y, x] = np.arange(len(x))
    tree = KDTree(len(x))
    for i, (cx, cy) in enumerate(zip(x, y)):
        tree.insert((cx, cy, 0), i)
    tree.balance()
    for cy, cx in zip(*np.where(~np.isfinite(dist))):
        nearest[cy, cx] = tree.find((cx, cy, 0))[1]
    return points[y, x], normals[y, x], nearest
