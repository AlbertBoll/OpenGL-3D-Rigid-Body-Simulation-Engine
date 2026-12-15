"""Project each texel back onto its own surface. Use solids for connectivity and mip safety."""

from collections import Counter
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree
import numpy as np

from .receivers import unit, witnesses


def topology(p):
    if hasattr(p, "begin"):
        return
    # Full two-sided global index. Keep all blockers, including nonreceivers,
    # in the ray tree. Faces within a draw retain their original ordering.
    m = np.flatnonzero(np.r_[False, p.macro][p.ids.ravel()])
    key = p.ids.ravel()[m] - 1
    p.indices = m[np.argsort(key, kind="stable")] // 2
    p.begin = np.r_[0, np.bincount(key, minlength=p.total).cumsum()]


def motion_to_side(xyz, point, normal, plane, sample):
    # Clamp projected samples to their own real triangle and stay just inside
    # a clamped edge. Preserve the real geometric normal at the sample.
    a, b, c = plane
    u, v = b - a, c - a
    dx, dy = sample[0] - a[0], sample[1] - a[1]
    inv = 1.0 / (u[0] * v[1] - u[1] * v[0])
    alpha = (dx * v[1] - dy * v[0]) * inv
    beta = (dy * u[0] - dx * u[1]) * inv
    pos = xyz[0] + alpha * (xyz[1] - xyz[0]) + beta * (xyz[2] - xyz[0])
    if min(alpha, beta, 1.0 - alpha - beta) < 1.0e-5:
        delta = point - pos
        pos += min(0.02, 0.0008 / max(1.0e-10, np.linalg.norm(delta))) * delta
    return pos + normal * 0.00075


def raster(w, p, j, size, density, needs_mips, stats):
    f = p.indices[p.begin[j] : p.begin[j + 1]]
    xyz = w.geo.vertices[w.geo.faces[f]].astype(float)
    normals = unit(np.cross(xyz[:, 1] - xyz[:, 0], xyz[:, 2] - xyz[:, 0])) * (1 - 2 * p.side[j])
    centers = xyz.mean(1)
    assert len(f) > 0 and np.min(normals @ p.n[j]) >= 0.96 - 1.0e-7
    axes = p.axes[j]
    plane = (xyz[:, :, axes] - p.middle[j, axes]) * density + (size - 1.0) * 0.5
    verts = np.zeros((len(plane) * 3, 3))
    verts[:, :2] = plane.reshape(-1, 2)
    tree = BVHTree.FromPolygons(
        verts.tolist(), np.arange(len(verts)).reshape(-1, 3).tolist(), all_triangles=True
    )
    width, height = map(int, size)
    records = []
    pixels = []
    active = []
    nearest = np.full((height, width), -1, dtype="i")
    n = p.n[j]
    a = unit(np.cross(n, np.eye(3)[np.argmin(abs(n))]))
    b = np.cross(n, a)
    dirs = [
        Vector(g)
        for g in unit(
            np.array([n, n + a, n - a, n + b, n - b, n + a + b, n + a - b, n - a + b, n - a - b])
        )
    ]
    raycast = w.geo.tree.ray_cast

    def exposed(pos):
        return any(raycast(Vector(pos), direction, 0.125)[0] is None for direction in dirs)

    def origin(hit):
        sample, _, face, _ = hit
        return motion_to_side(xyz[face], centers[face], normals[face], plane[face], sample), normals[
            face
        ]

    modified = False
    for y in range(height):
        for x in range(width):
            hit = tree.find_nearest((x, y, 0.0), 0.731)
            if hit[0] is None:
                continue
            pos, normal = origin(hit)
            open_air = exposed(pos)
            if not open_air:
                modified = True
                stats["shelteredCenters"] += 1
                # Look for an exposed fragment of this same footprint and side.
                # A hidden centre alone cannot invalidate the surviving edge.
                for dx, dy in (
                    (0.4, 0),
                    (-0.4, 0),
                    (0, 0.4),
                    (0, -0.4),
                    (0.4, 0.4),
                    (0.4, -0.4),
                    (-0.4, 0.4),
                    (-0.4, -0.4),
                ):
                    alt = tree.find_nearest((x + dx, y + dy, 0.0), 0.15)
                    if alt[0] is None or max(abs(alt[0][0] - x), abs(alt[0][1] - y)) > 0.51:
                        continue
                    sample, ns = origin(alt)
                    if exposed(sample):
                        pos, normal = sample, ns
                        open_air = True
                        stats["recoveredFragments"] += 1
                        break
            records.append((pos, normal))
            pixels.append((x, y, 0))
            active.append(open_air)
    assert records
    stats["projectedCenters"] += len(records)
    if not any(active):
        # A narrow, deep recess may fail all nine escape tests. Solve the actual
        # surface anyway, with no cross-sheet provider or unconditional sky term.
        stats["enclosedCharts"] += 1
        stats["enclosedSites"] += len(active)
        active = [True] * len(active)
    count = sum(active)
    stats["coveredPadding"] += len(records) - count
    fill = KDTree(count)
    samples = np.empty((count, 6), "f")
    cursor = 0
    for xy, (pos, normal), use in zip(pixels, records, active):
        if not use:
            continue
        x, y, _ = xy
        nearest[y, x] = cursor
        fill.insert(xy, cursor)
        samples[cursor, :3] = pos
        samples[cursor, 3:] = normal
        cursor += 1
    fill.balance()
    for y, x in zip(*np.where(nearest < 0)):
        nearest[y, x] = fill.find((int(x), int(y), 0))[1]
    # A discontinuity invalidates mip use on the entire sheet. In particular,
    # guards cannot be used to bridge a hole or a separate island at L1/L2.
    accepted = needs_mips and not modified
    if accepted:
        for x, y, _ in pixels:
            ia = nearest[y, x]
            for dx, dy in ((1, 0), (0, 1), (1, 1), (-1, 1)):
                if x + dx >= width or x + dx < 0 or y + dy >= height:
                    continue
                ib = nearest[y + dy, x + dx]
                if ia == ib:
                    continue
                r = samples[ia, :3]
                s = samples[ib, :3]
                stats["neighbourTests"] += 1
                if np.linalg.norm(s - r) > 2.7 / density or not w.geo.clear(r, s):
                    stats["blockedNeighbourCharts"] += 1
                    accepted = False
                    break
            if not accepted:
                break
    return samples, nearest, accepted, modified


def anchor_layout(p, size, extent, offset):
    w, h = extent
    key = np.full((h, w), -1, "i")
    pts = np.flatnonzero(~p.macro)
    pts = pts[np.argsort(p.morton[pts], kind="stable")]
    key[offset[pts, 1], offset[pts, 0]] = np.arange(len(pts))
    assert np.count_nonzero(key >= 0) == len(pts)
    sites = np.empty((int(np.prod(size, axis=1).sum()), 6), "f")
    sites[: len(pts), :3] = p.pos[pts]
    sites[: len(pts), 3:] = p.n[pts]
    return key, sites, len(pts)


def clip(poly, surface, normal):
    # Convex polygon in the original triangle, on the air side of a barrier.
    result = []
    last = poly[-1]
    a = normal.dot(last - surface)
    for v in poly:
        b = normal.dot(v - surface)
        if (a >= 0) != (b >= 0):
            result.append(last + (v - last) * (a / (a - b)))
        if b >= 0:
            result.append(v)
        last = v
        a = b
    return result


def partial_origins(w, p, key, sites, source, offset):
    # A triangle which cuts through a one-sided floor may have most of
    # its vertices behind the floor. A vote among vertices then selects
    # the buried side. Prefer the interior of the front-facing polygon.
    # Never infer a side from brightness or from a camera path.
    epsilon = w.geo.epsilon
    cast = w.solid.tree.ray_cast
    face_draw = np.repeat(w.solid.indices, np.diff(np.r_[0, w.solid.ends]))
    parts = np.flatnonzero(p.kind == 3)
    singleton = np.zeros(1 + p.total, bool)
    singleton[parts + 1] = True
    side = np.flatnonzero(singleton[p.ids.ravel()])
    side = side[np.argsort(p.ids.ravel()[side])]
    assert np.array_equal(p.ids.ravel()[side], parts + 1)
    coords = w.geo.vertices[w.geo.faces[side // 2]].astype(float)
    tests = witnesses(coords) + p.n[parts, None, :] * 0.00025
    stats = Counter(tested=len(parts))
    changed = []
    for i, j in enumerate(parts):
        x, y = offset[j]
        idx = key[y, x]
        h = Vector(sites[idx, :3])
        n = Vector(p.n[j])
        planes = []
        seen = []
        for sample in tests[i]:
            point = Vector(sample)
            delta = point - h
            length = delta.length
            if length <= epsilon:
                continue
            hit, m, face, _ = cast(h, delta, length - epsilon)
            if hit is None:
                continue
            # A back face seen from the origin and the same front face
            # from the witness. Reject double-sided, tangent, multi-wall
            # or coplanar ambiguities.
            if w.two[face_draw[face]] or m.dot(delta) <= epsilon or abs(n.dot(m)) > 0.94:
                continue
            if m.dot(h - hit) > -epsilon or m.dot(point - hit) < epsilon:
                continue
            other = cast(point, -delta, length - epsilon)
            if other[0] is None or (other[0] - hit).length > epsilon or m.dot(other[1]) < 0.9998:
                continue
            if not any(a.dot(m) > 0.9998 and abs(m.dot(s - hit)) < epsilon for s, a in planes):
                planes.append((hit, m))
            seen.append(point)
        if not planes:
            continue
        stats["crossing"] += 1
        poly = [Vector(v) + 0.00075 * n for v in coords[i]]
        for plane in planes:
            poly = clip(poly, *plane)
            if len(poly) < 3:
                break
        if len(poly) < 3:
            stats["empty"] += 1
            continue
        new = sum(poly, Vector((0.0, 0.0, 0.0))) / len(poly)
        if min(a.dot(new - s) for s, a in planes) < epsilon:
            stats["edge"] += 1
            continue

        def clear(b):
            v = b - new
            return v.length <= epsilon or cast(new, v, v.length - epsilon)[0] is None

        if not any(clear(b) for b in seen):
            stats["unverified"] += 1
            continue
        # Count all witnesses including the buried part. Clipping is
        # independent of the partial flag. It cannot certify the whole side.
        count = sum(clear(Vector(k)) for k in tests[i])
        stats["allAfter"] += int(count == 7)
        stats["priorWitnesses"] += int(p.witness[j])
        stats["afterWitnesses"] += count
        stats["moved"] += 1
        stats["planes"] += len(planes)
        changed.append((j, idx, source[idx], (h - new).length, count))
        sites[idx, :3] = new
        source[idx] = -1
    return stats, np.array(changed)


def support_lift(world, domain, layout, changed):
    # Use the real local planes inside a texel's bilinear support. A curved
    # chart can put a neighbour behind the visible surface even if its own
    # origin is on the correct side. Lift along the measured normal only
    # as far as the existing geometric clearance and a 12 mm cap permit.
    stats = dict(raised=0, unreachable=0, limited=0, examined=0)
    for j in changed:
        faces = domain.indices[domain.begin[j] : domain.begin[j + 1]]
        if len(faces) < 2:
            continue
        v = world.geo.vertices[world.geo.faces[faces]].astype(float)
        n = unit(np.cross(v[:, 1] - v[:, 0], v[:, 2] - v[:, 0])) * (1 - 2 * domain.side[j])
        if np.min(n @ domain.n[j]) >= 0.9998:
            continue
        axes = domain.axes[j]
        rate = layout.rate[j]
        lo = v[:, :, axes].min(1) - 1.01 / rate
        hi = v[:, :, axes].max(1) + 1.01 / rate
        plane = np.einsum("nd,nd->n", v[:, 0], n)
        a, b = layout.first[j]
        for first in range(a, b, 128):
            rows = layout.sites[first : min(first + 128, b)]
            r = rows[:, :3].astype(float)
            m = rows[:, 3:].astype(float)
            near = r[:, None, axes]
            use = ((near >= lo) & (near <= hi)).all(2)
            gap = (plane + 0.0005 - r @ n.T) / (m @ n.T)
            lift = np.where(use, gap, 0.0).max(1)
            stats["examined"] += len(rows)
            stats["limited"] += int((lift > 0.01125).sum())
            for k in np.flatnonzero(lift > 0.0):
                end = r[k] + m[k] * min(lift[k], 0.01125)
                if not world.geo.clear(r[k], end):
                    stats["unreachable"] += 1
                    continue
                rows[k, :3] = end
                stats["raised"] += 1
    return stats


def place(world, domain, layout, parent=None, keep=None, replaced=()):
    """Construct one global site list and return a parent ID only for identical samples."""
    from types import SimpleNamespace

    topology(domain)
    result = SimpleNamespace(**vars(layout))
    key, sites, points = anchor_layout(domain, layout.size, layout.extent, layout.offset)
    active = np.zeros(domain.total, dtype=bool)
    modified = np.zeros_like(active)
    changed = np.zeros_like(active)
    changed[np.asarray(replaced, dtype="i")] = True
    first = np.zeros((domain.total, 2), dtype="i")
    source = np.full(len(sites), -1, dtype="i")
    counts = Counter()
    if parent is not None:
        rows = np.flatnonzero(~domain.macro)
        x, y = layout.offset[rows].T
        prev_x, prev_y = parent.offset[keep[rows]].T
        source[key[y, x]] = parent.key[prev_y, prev_x]
        partial, _ = partial_origins(world, domain, key, sites, source, layout.offset)
        counts.update({"partial_" + k: v for k, v in partial.items()})

    count = points
    charts = np.flatnonzero(domain.macro)
    for j in charts[np.argsort(domain.morton[charts], kind="stable")]:
        x, y = layout.offset[j]
        width, height = layout.size[j]
        reuse = parent is not None and not changed[j] and not layout.mips[j]
        if reuse:
            old = keep[j]
            reuse = parent.rate[old] == layout.rate[j] and np.array_equal(
                parent.size[old], layout.size[j]
            )
        if layout.sharp[j]:
            rows, stats, *_ = domain.exterior[j]
            samples, links, active[j], modified[j] = rows
            counts.update(stats)
        elif reuse:
            a, b = parent.first[old]
            u, v = parent.offset[old]
            samples = parent.sites[a:b]
            links = parent.key[v : v + height, u : u + width] - a
            source[count : count + len(samples)] = np.arange(a, b)
            modified[j] = parent.modified[old]
        else:
            samples, links, active[j], modified[j] = raster(
                world, domain, j, layout.size[j], layout.rate[j], layout.mips[j], counts
            )
        dest = key[y : y + height, x : x + width]
        assert (dest < 0).all() and links.shape == dest.shape
        assert links.min() >= 0 and links.max() < len(samples)
        dest[:] = count + links
        end = count + len(samples)
        first[j] = count, end
        sites[count:end] = samples
        count = end

    source = source[:count]
    sites = sites[:count]
    if parent is not None:
        used = source >= 0
        if not np.array_equal(sites[used], parent.sites[source[used]]):
            raise ValueError("An origin or normal changed during parent reuse")
    assert (key >= 0).sum() == np.prod(layout.size, axis=1).sum()
    assert np.isfinite(sites).all() and np.allclose(
        np.linalg.norm(sites[:, 3:], axis=1), 1.0, atol=1.0e-5
    )
    result.key, result.sites, result.points, result.source = key, sites, points, source
    result.first, result.actual, result.modified, result.diagnostics = first, active, modified, counts
    if len(replaced):
        raised = support_lift(world, domain, result, replaced)
        counts.update({"curve_" + k: v for k, v in raised.items()})
    return result
