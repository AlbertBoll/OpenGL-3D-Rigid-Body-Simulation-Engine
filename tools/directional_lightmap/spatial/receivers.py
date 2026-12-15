"""Manifold receiver groups. Preserve both the native triangle order and oriented draw domain."""

from collections import Counter, defaultdict, deque
import struct
import numpy as np
from mathutils import Vector


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1.0e-12)


def witnesses(xyz):
    p = xyz.mean(1)
    return np.concatenate(
        (
            p[:, None],
            0.97 * xyz + 0.03 * p[:, None],
            0.48 * (xyz + np.roll(xyz, 1, axis=1)) + 0.04 * p[:, None],
        ),
        axis=1,
    )


def graph(xyz):
    # Exact shared world edge in the same draw. Never jump between touching
    # vertices, opposite winding across a duplicate sheet, or nonmanifold fans.
    _, pts = np.unique(xyz.reshape(-1, 3), axis=0, return_inverse=True)
    edges = defaultdict(list)
    for j, (a, b, c) in enumerate(pts.reshape(-1, 3).tolist()):
        for x, y in ((a, b), (b, c), (c, a)):
            edges[min(x, y), max(x, y)].append((j, x < y))
    neighbors = [[] for _ in xyz]
    for pairs in edges.values():
        if len(pairs) != 2:
            continue
        (a, f), (b, g) = pairs
        if f != g:
            neighbors[a].append(b)
            neighbors[b].append(a)
    return neighbors


def split(w, f, side, xyz, stats):
    cross = np.cross(xyz[:, 1] - xyz[:, 0], xyz[:, 2] - xyz[:, 0]) * (1 - 2 * side)
    area = 0.5 * np.linalg.norm(cross, axis=1)
    ok = area > 5.0e-11
    stats["degenerate"] += np.count_nonzero(~ok)
    f = f[ok]
    xyz = xyz[ok]
    area = area[ok]
    n = unit(cross[ok])
    if not len(f):
        return
    adj = graph(xyz)
    centers = xyz.mean(1)
    tests = witnesses(xyz)
    radius = np.linalg.norm(xyz - centers[:, None], axis=-1).max(1)
    span = np.ptp(xyz, axis=1).max(1)
    selected = np.zeros(len(xyz), bool)
    order = np.argsort(-area, kind="stable")
    # Merge exact manifold neighbours of the same facing projection. A small
    # plane tolerance permits world transform roundoff, not a second layer.
    for j in order:
        if selected[j] or (span[j] < 0.32 and area[j] < 0.016):
            continue
        selected[j] = True
        group = [j]
        todo = deque(adj[j])
        anchor = centers[j]
        normal = n[j]
        while todo:
            k = todo.popleft()
            if selected[k] or n[k] @ normal < 0.9998:
                continue
            if np.max(np.abs((xyz[k] - anchor) @ normal)) > 0.00075:
                continue
            selected[k] = True
            group.append(k)
            todo.extend(adj[k])
        yield 1, group, f, xyz, n, area, anchor, normal, 7
    # Acceleration here is equivalent to Geometry.clear, with the same
    # untested terminal epsilon and starting offset in the witness protocol.
    tree = w.geo.tree
    eps = w.geo.epsilon

    def direct(k, anchor, partial=False):
        if np.min((anchor - tests[k]) @ n[k]) < 0.0003:
            return 0
        total = 0
        end = Vector(anchor)
        for p in tests[k] + 0.00025 * n[k]:
            start = Vector(p)
            ray = end - start
            d = ray.length
            stats["segments"] += 1
            if d > eps and tree.ray_cast(start, ray, d - eps)[0] is not None:
                stats["obstructed"] += 1
                if not partial:
                    return 0
            else:
                total += 1
        return total

    for j in order:
        if selected[j]:
            continue
        normal = n[j]
        point = centers[j]
        offset = min(0.012, max(0.001, 0.25 * radius[j]))
        anchor = point + normal * offset
        count = direct(j, anchor)
        partial = False
        if count != 7:
            alt = point + 0.00075 * normal
            count = direct(j, alt, True)
            anchor = alt
            if count != 7:
                # A broad obstruction is addressed spatially. On a micro
                # fragment use the most supported actual on-side origin and
                # keep partial status. It is never counted as fully verified.
                if radius[j] > 0.065 or area[j] > 0.003:
                    selected[j] = True
                    yield 2, [j], f, xyz, n, area, point, normal, count
                    continue
                for probe in tests[j][1:]:
                    alt = probe + 0.00075 * normal
                    seen = direct(j, alt, True)
                    if seen > count:
                        anchor, count = alt, seen
                    if count == 7:
                        break
                partial = count < 7
        selected[j] = True
        group = [j]
        if not partial:
            todo = deque(adj[j])
            while todo:
                k = todo.popleft()
                if selected[k] or normal @ n[k] < 0.985:
                    continue
                q = xyz[k] - point
                if np.max(np.sum(q * q, axis=1)) > 0.22**2:
                    continue
                if direct(k, anchor) != 7:
                    continue
                selected[k] = True
                group.append(k)
                todo.extend(adj[k])
        yield 3 if partial else 0, group, f, xyz, n, area, anchor, normal, count
    assert selected.all()


def normal(t):
    c = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    return c / np.maximum(1.0e-16, np.linalg.norm(c, axis=1, keepdims=True))


def adjacent(t):
    # Exact endpoint pairs and only two opposite windings, as in partition.py.
    _, ids = np.unique(t.reshape(-1, 3), axis=0, return_inverse=True)
    a = ids.ravel().astype("i8")
    b = np.roll(a.reshape(-1, 3), -1, axis=1).ravel()
    key = np.minimum(a, b) * (a.max() + 1) + np.maximum(a, b)
    order = np.argsort(key, kind="stable")
    start = np.r_[0, np.flatnonzero(np.diff(key[order])) + 1, len(order)]
    pairs = start[:-1][np.diff(start) == 2]
    left, right = order[pairs], order[pairs + 1]
    ok = (a[left] == b[right]) & (b[left] == a[right]) & (a[left] != b[left])
    return left[ok], right[ok]


def injective(tri, axis):
    # All projected triangles already have consistent, nonzero orientation.
    # Reject an overlap of interiors even if an edge graph is manifold.
    if len(tri) <= 1:
        return True
    q = tri[:, :, [d for d in range(3) if d != axis]]
    lo = q.min(1)
    hi = q.max(1)
    order = np.argsort(lo[:, 0], kind="stable")
    low, high = lo[order], hi[order]
    for first in range(0, len(q), 128):
        end = min(len(q), first + 128)
        size = np.searchsorted(low[:, 0], np.max(high[first:end, 0]))
        a, b = np.nonzero(
            (np.arange(size)[None, :] > np.arange(first, end)[:, None])
            & (high[first:end, 0, None] > low[None, :size, 0])
            & (high[first:end, 1, None] > low[None, :size, 1])
            & (high[None, :size, 1] > low[first:end, 1, None])
        )
        if not len(a):
            continue
        left, right = q[order[first + a]], q[order[b]]

        def outside(x, y):
            u = np.roll(x, -1, axis=1) - x
            det = u[:, 0, 0] * u[:, 1, 1] - u[:, 0, 1] * u[:, 1, 0]
            delta = y[:, None] - x[:, :, None]
            sides = u[:, :, None, 0] * delta[:, :, :, 1] - u[:, :, None, 1] * delta[:, :, :, 0]
            return ((sides * np.sign(det)[:, None, None]).max(2) <= 1.0e-14).any(1)

        if np.any(~(outside(left, right) | outside(right, left))):
            return False
    return True


def per_draw(tri, faces, rows, flip):
    which = np.flatnonzero(faces != 0)
    if not len(which):
        return
    lower = int(faces[which].min()) - 1
    table = rows[lower : int(faces.max())]
    sid = faces[which].astype("i") - 1 - lower
    vertices = tri[which].astype(float)
    norm = normal(vertices) * (1 - 2 * flip)
    lo = np.full((len(table), 3), np.inf)
    hi = -lo
    np.minimum.at(lo, sid, vertices.min(1))
    np.maximum.at(hi, sid, vertices.max(1))
    ns = table[:, 9:12]
    dot = np.einsum("ni,ni->n", norm, ns[sid])
    ok = table[:, 0] != 1
    ok[sid[dot < 0.985]] = False
    # Local continuity, checked independently of the accumulated normal cone.
    a, b = adjacent(tri)
    aa = faces[a // 3].astype("i") - lower - 1
    bb = faces[b // 3].astype("i") - lower - 1
    valid = (aa != bb) & (aa >= 0) & (bb >= 0)
    aa, bb = aa[valid], bb[valid]
    valid = ok[aa] & ok[bb] & (np.einsum("ni,ni->n", ns[aa], ns[bb]) >= 0.985)
    links = defaultdict(list)
    for i, j in zip(aa[valid].tolist(), bb[valid].tolist()):
        links[i].append(j)
        links[j].append(i)
    perm = np.argsort(sid, kind="stable")
    spans = np.r_[0, np.bincount(sid, minlength=len(table)).cumsum()]
    for j in np.argsort(-table[:, 5], kind="stable").tolist():
        if not ok[j]:
            continue
        ok[j] = False
        if j not in links and table[j, 5] < 0.003:
            continue
        axis = int(np.argmax(abs(ns[j])))
        members = [j]
        for i in members:
            for b in links.get(i, ()):
                if not ok[b] or ns[j] @ ns[b] < 0.96:
                    continue
                key = perm[spans[b] : spans[b + 1]]
                if np.min(norm[key] @ ns[j]) < 0.96 or np.min(abs(norm[key, axis])) < 0.4:
                    continue
                ok[b] = False
                members.append(b)
        if len(members) == 1 and table[j, 5] < 0.003:
            continue
        area = float(table[members, 5].sum())
        if area < 0.003:
            continue
        key = np.concatenate([perm[spans[b] : spans[b + 1]] for b in members])
        if np.min(abs(norm[key, axis])) < 0.4 or not injective(vertices[key], axis):
            continue
        base = vertices[key[0], 0]
        bent = bool(
            np.min(norm[key] @ ns[j]) < 0.9998 or abs((vertices[key] - base) @ ns[j]).max() > 0.00075
        )
        # Use the broad-face area floor for curved patches. Small planar
        # fragments can still merge at the existing 0.003 square metre floor.
        if bent and area < 0.016:
            continue
        yield (
            np.array(members, dtype="i") + lower,
            area,
            np.r_[base, ns[j], lo[members].min(0), hi[members].max(0)],
        )


def partition(world):
    """Produce one positive ID per nondegenerate, static, supported side."""
    ids = np.zeros((len(world.geo.faces), 2), dtype="<u4")
    groups, draws = [], []
    stats = Counter()
    chart = first = 0
    for draw, record in world.records.items():
        start, end = world.starts[draw], world.ends[draw]
        indices = np.arange(start, end)
        triangles = world.geo.vertices[world.geo.faces[start:end]].astype(float)
        draws.append(struct.pack("<Q5I32s", *record[:4], first, *record[4:]))
        first += len(indices)
        rows = []
        for side in range(1 + int(world.two[draw])):
            for kind, members, faces, xyz, _, areas, origin, axis, votes in split(
                world, indices, side, triangles, stats
            ):
                chart += 1
                ids[faces[members], side] = chart
                if kind in (1, 2):
                    bounds = xyz[members].reshape(-1, 3)
                    lo, hi = bounds.min(0), bounds.max(0)
                    omitted = np.argmax(abs(axis))
                else:
                    lo = hi = origin
                    omitted = 0
                rows.append(
                    [kind, draw, side, omitted, votes, areas[members].sum(), *origin, *axis, *lo, *hi]
                )
        if rows:
            groups.append(np.array(rows, dtype="f8"))
    if not groups:
        raise ValueError("No nondegenerate static receiver sides")
    expected = sum(int(v[4]) * (1 + int(world.two[i])) for i, v in world.records.items())
    if np.count_nonzero(ids) + stats["degenerate"] != expected:
        raise ValueError("Inconsistent receiver coverage")
    world.draws = b"".join(draws)
    world.triangles = first
    return np.concatenate(groups), ids


def connected(world, base, protected, density):
    """Group smooth manifold neighbours once. Each new chart inherits the finest member rate."""
    members, planes = [], []
    for draw in world.records:
        start, end = world.starts[draw], world.ends[draw]
        triangles = world.geo.vertices[world.geo.faces[start:end]]
        for side in range(1 + int(world.two[draw])):
            for keys, area, plane in per_draw(triangles, base.ids[start:end, side], base.rows, side):
                if (len(keys) == 1 and density[keys[0]] > 0) or protected[keys].any():
                    continue
                members.append(keys)
                planes.append(np.r_[area, plane])

    n = base.total
    alias = np.arange(n, dtype="i")
    if not members:
        return base.rows, base.ids, alias, np.empty(0, "i"), np.empty(0)
    sizes = np.array([len(group) for group in members])
    starts = np.cumsum(sizes) - sizes
    keys = np.concatenate(members)
    roots = keys[starts]
    alias[keys] = np.repeat(roots, sizes)
    keep = np.flatnonzero(alias == np.arange(n))
    rename = np.r_[0, np.cumsum(alias == np.arange(n), dtype="i")[alias]]
    dest = rename[roots + 1] - 1
    rows = base.rows[keep]
    planes = np.array(planes)
    rows[dest, 0] = 2
    rows[dest, 3] = np.argmax(abs(planes[:, 4:7]), axis=1)
    rows[dest, 4] = 0
    rows[dest, 5:] = planes
    ids = rename[base.ids]
    if not np.array_equal(ids == 0, base.ids == 0) or not np.all(np.bincount(ids.ravel())[1:]):
        raise ValueError("Inconsistent side directory after merging")
    return rows, ids, keep, dest, np.maximum.reduceat(density[keys], starts)
