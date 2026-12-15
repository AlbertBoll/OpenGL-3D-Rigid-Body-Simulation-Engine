"""Encode one separating plane per interrupted footprint and refine exterior tests on sharp sheets."""

import math
from collections import Counter
import numpy as np
from mathutils import Vector

PAIRS = ((0, 1), (2, 3), (0, 2), (1, 3), (0, 3), (1, 2))
POLAR = [(math.cos(i * math.pi / 32), math.sin(i * math.pi / 32)) for i in range(32)]


def line(corners, hits, subset, angle, phase, rate):
    """Encode one oriented plane. Keep the mathematical split on ambiguous geometry."""
    nx, ny = POLAR[angle]
    steps = 1023 if angle in (0, 16) else 63
    directions = set()
    clearance = math.inf
    for _, direction, offset, h, m, scale, two, _, _ in hits:
        if direction % 32 != angle or offset != phase:
            continue
        directions.add(0 if two else 1 if direction < 32 else -1)
        for p in corners:
            gap = m.dot(h - p)
            if gap > 0:
                clearance = min(clearance, gap / scale)
    if len(directions) == 1 and math.isfinite(clearance):
        # Part of a multisampled pixel can pass depth at an intersection
        # with the centre behind the wall. Extend the air side only.
        margin = min(0.125, rate * 0.012, 0.5 * rate * clearance)
        shift = math.floor(steps * margin / (abs(nx) + abs(ny)))
        phase = max(0, min(steps, phase - directions.pop() * shift))
    code = 1024 + ((subset - 1) << 11) + (angle << 6) + phase
    return code | 32768 if steps == 1023 else code


def blocked_weight(code, x, y, blocked):
    # Reproduce supportedTexel for a single split before committing its
    # mask. The spatial lookup uses one full edge or the nearest corner.
    v = (code & 32767) - 1024
    axial = code & 32768
    k = (16 if v & 1024 else 0) if axial else (v >> 6) & 31
    a, b = POLAR[k]
    phase = (v & 1023) / 1023 if axial else (v & 63) / 63
    mask = (v >> 11) + 1
    if a * (x - 0.5) + b * (y - 0.5) < (phase - 0.5) * (abs(a) + abs(b)):
        mask = 15 - mask
    if mask == 9:
        return blocked[3 if x + y > 1 else 0]
    if mask == 6:
        return blocked[1 if x > y else 2]
    if mask.bit_count() == 3:
        u, v = int(mask in (11, 14)), int(mask in (13, 14))
        if abs(x - u) < abs(y - v):
            x = u
        else:
            y = v
    else:
        if not mask & 5:
            x = 1.0
        if not mask & 10:
            x = 0.0
        if not mask & 3:
            y = 1.0
        if not mask & 12:
            y = 0.0
    return (1 - y) * ((1 - x) * blocked[0] + x * blocked[1]) + y * (
        (1 - x) * blocked[2] + x * blocked[3]
    )


RING = [(math.cos(i * math.pi / 4), math.sin(i * math.pi / 4)) for i in range(8)]
STEPS = [(i + 0.5) / 6 for i in range(6)]


def rear_hits(ray, two, origin, n):
    # One-sided back faces are transparent to transport. A point inside an
    # occluder can therefore see sky. This is a local support test only,
    # never grounds for deleting a sample or changing its energy.
    a = n.orthogonal().normalized()
    b = n.cross(a)
    count = 0
    for d in [n] + [n + x * a + y * b for x, y in RING]:
        _, m, face, _ = ray(origin, d, 4.0)
        if m is not None and not two[face] and m.dot(d) > 0.0:
            count += 1
    return count


def minimize_split(field, mask, original):
    """Sweep a single line. Improve both the full and exposed support
    without increasing the weight assigned through solid geometry."""
    total = sum(c[0] for _, _, _, c, _, _ in field)
    mass = sum(c[1] for _, _, _, c, _, _ in field)
    outside = sum(c[0] * ok for _, _, ok, c, _, _ in field)
    if len(field) < 3 or outside < 1.0e-5:
        return original
    # Test the measured class direction and the original physical
    # intersection, with both orientations of that intersection.
    front = [t for t in field if t[2]]
    rear = [t for t in field if not t[2]]

    def difference(k):
        return sum(t[k] for t in front) / len(front) - sum(t[k] for t in rear) / len(rear)

    angle = round(math.atan2(difference(1), difference(0)) * 32 / math.pi) % 64 if rear else 0
    v = (original & 32767) - 1024
    old = (16 if v & 1024 else 0) if original & 32768 else (v >> 6) & 31
    best = (0.0, 0.0, original)
    for theta in dict.fromkeys((angle, old, old + 32)):
        nx, ny = POLAR[theta % 32]
        steps = 1023 if theta % 16 == 0 else 63
        subset = mask if theta < 32 else 15 - mask
        code = (32768 if steps == 1023 else 0) + 1024 + 2048 * (subset - 1) + 64 * (theta % 32)
        rows = sorted(
            (
                ((x - 0.5) * nx + (y - 0.5) * ny) / (abs(nx) + abs(ny)) + 0.5,
                ok,
                p if theta < 32 else q,
                q if theta < 32 else p,
            )
            for x, y, ok, _, p, q in field
        )
        loss = sum(p[0] for _, _, p, _ in rows)
        blocked = sum(p[1] for _, _, p, _ in rows)
        air = sum(p[0] * ok for _, ok, p, _ in rows)
        for k in range(len(rows) + 1):
            if k:
                low, ok, p, q = rows[k - 1]
                loss += q[0] - p[0]
                blocked += q[1] - p[1]
                air += (q[0] - p[0]) * ok
            if loss > total - 0.0001 or air > outside - 0.0001 or blocked > mass + 0.0001:
                continue
            # Quantization must leave all witnesses on the intended side.
            phase = 0 if k == 0 else steps
            if 0 < k < len(rows):
                high = rows[k][0]
                phase = round(steps * (low + high) * 0.5)
                if not low + 1.0e-6 <= phase / steps <= high - 1.0e-6:
                    continue
            gain = (round(total - loss, 5), round(mass - blocked, 5), code + phase)
            if gain[:2] > best[:2]:
                best = gain
    return best[2]


def refit(original, points, normals, counts, j, ids, u, v, scale, ox, oy, ray, two, clear):
    # Project a small regular grid back onto the actual connected sheet.
    # Ignore samples off the receiving surface. Compare each side of a
    # proposed split to the original filter at exactly the same positions.
    mask = sum(1 << k for k, t in enumerate(counts) if t < 5)
    front = 32768 + 1024 + 2048 * (mask - 1)
    back = 32768 + 1024 + 2048 * (14 - mask)

    def interpolate(values, x, y):
        a, b, c, d = values
        return a.lerp(b, x).lerp(c.lerp(d, x), y)

    field = []
    for y in STEPS:
        for x in STEPS:
            h = interpolate(points, x, y)
            h[u] = (x - ox) / scale
            h[v] = (y - oy) / scale
            n = interpolate(normals, x, y).normalized()
            hit, m, face, _ = ray(h + 0.012 * n, -n, 0.036)
            if hit is None or ids[face, int(m.dot(n) < 0)] != j + 1:
                continue
            if m.dot(n) < 0:
                m = -m
            start = hit + 0.00025 * m
            exposed = rear_hits(ray, two, start, m) < 5
            obstruction = [
                int(m.dot(p - hit) < 0 or normal.dot(m) < 0.94 or not clear(start, p))
                for p, normal in zip(points, normals)
            ]
            invalid = [int(bad or exposed != (k < 5)) for bad, k in zip(obstruction, counts)]

            def terms(code):
                return (
                    blocked_weight(code, x, y, invalid),
                    blocked_weight(code, x, y, obstruction),
                )

            field.append((x, y, exposed, terms(original), terms(front), terms(back)))
    return minimize_split(field, mask, original)


def support_plane(code, points, normals, counts, j, ids, u, v, rate, ox, oy, ray, clear):
    """Partition a contact from reachable taps on the receiving sheet.

    A repeated padding tap may have been relocated behind a wall. The line
    between sites can then assign a sliver of the visible floor to a group
    entirely behind that wall. Keep both groups where both have support.
    Neither brightness nor view enters the test.
    """
    front = sum(1 << k for k, count in enumerate(counts) if not count)
    # A padded group can itself be the only support for a narrow or folded
    # receiver. Require an undisturbed anchor on the air side. The only
    # tolerated displacement is the placement inset plus the normal offset.
    def displacement(i):
        p = points[i]
        dx = p[u] - ((i & 1) - ox) / rate
        dy = p[v] - ((i >> 1) - oy) / rate
        return dx, dy

    tolerance = 0.0008 + 0.00075
    offsets = [displacement(i) for i in range(4)]
    anchored = sum(1 << i for i, delta in enumerate(offsets) if math.hypot(*delta) <= tolerance)
    if not front & anchored:
        return code
    # A two-sided refit needs opposite edges with a reliable direction.
    # Only refit an intact edge opposite two displaced samples on the same
    # grid lines. Lateral padding or curvature makes the slope ambiguous.
    tangent = 0 if front in (3, 12) else 1
    parallel = (front == anchored and front in (3, 12, 5, 10)
                and all(abs(d[tangent]) <= tolerance for d in offsets))
    # The existing axial encoding with phase zero takes this group over
    # the full footprint, including the x == 0 boundary.
    supported = 32768 + 1024 + 2048 * (front - 1)
    opposite = 32768 + 1024 + 2048 * (14 - front)
    witnesses = 0
    field = []
    rear = False
    grid = (0.01, *STEPS, 0.99)
    for y in grid:
        for x in grid:
            def sample(a):
                return a[0].lerp(a[1], x).lerp(a[2].lerp(a[3], x), y)

            p = sample(points)
            p[u], p[v] = (x - ox) / rate, (y - oy) / rate
            n = sample(normals).normalized()
            hit, m, face, _ = ray(p + 0.012 * n, -n, 0.036)
            if hit is None or ids[face, int(m.dot(n) < 0)] != j + 1:
                continue
            if m.dot(n) < 0:
                m = -m
            start = hit + 0.00025 * m
            blocked = [m.dot(q - hit) < 0 or m.dot(r) < 0.94 or not clear(start, q)
                       for q, r in zip(points, normals)]
            rear |= any(count and not bad for count, bad in zip(counts, blocked))
            if rear and not parallel:
                return code

            def cost(c):
                # The solver tracks classification and obstruction losses.
                # Here the only classification evidence is actual obstruction.
                loss = blocked_weight(c, x, y, blocked)
                return loss, loss

            a, b = cost(supported), cost(opposite)
            field.append((x, y, a < b, cost(code), a, b))
            if a[0] == 0 and a < b:
                witnesses += 1
    if witnesses < 3:
        return code
    # With two reachable regions, reuse the existing quantized line solver.
    # With only one, a zero phase eliminates an unsupported wedge at the rim.
    return minimize_split(field, front, code) if rear else supported


def encode(points, n, axis, u, v, rate, ox, oy, ray, two, clear, epsilon, stats):
    # Reject an incompatible pair only on geometric evidence. The real
    # sites may have moved across the virtual texel centre during placement.
    hits = []
    contacts = []
    blocked = 0
    for k, (a, b) in enumerate(PAIRS):
        start = points[a]
        delta = points[b] - start
        if delta.length <= epsilon:
            continue
        point, m, face, _ = ray(start, delta, delta.length - epsilon)
        if point is None:
            continue
        blocked |= 1 << k
        contacts.append((point, m, two[face]))
        gx = m[u] - m[axis] * n[u] / n[axis]
        gy = m[v] - m[axis] * n[v] / n[axis]
        length = math.hypot(gx, gy)
        if length < 0.001:
            continue
        angle = round(math.atan2(gy, gx) * (32 / math.pi)) % 64
        mask = sum(1 << idx for idx, p in enumerate(points) if m.dot(p - point) > 0.0)
        if mask in (0, 15):
            continue
        nx, ny = POLAR[angle % 32]
        distance = nx * (point[u] * rate + ox - 0.5) + ny * (point[v] * rate + oy - 0.5)
        steps = 1023 if angle % 16 == 0 else 63
        phase = round(steps * min(1.0, max(0.0, 0.5 + distance / (abs(nx) + abs(ny)))))
        hits.append((mask, angle, phase, point, m, length, two[face], a, b))
    if not blocked:
        return 0
    stats["interrupted"] += 1
    if not hits:
        stats["noSeparatingPlane"] += 1
        return 0
    both = crossing(contacts, n, axis, u, v, rate, ox, oy, points, clear)
    if both:
        stats["crossing"] += 1
        return both

    def score(hit):
        subset = hit[0]
        cut = sum(1 << idx for idx, (a, b) in enumerate(PAIRS) if ((subset >> a) ^ (subset >> b)) & 1)
        return (cut & blocked).bit_count(), -(cut & ~blocked).bit_count()

    mask, angle, phase = max(hits, key=score)[:3]
    return line(points, hits, mask if angle < 32 else 15 - mask, angle % 32, phase, rate)


def crossing(contacts, normal, axis, u, v, scale, ox, oy, points, clear):
    if len(contacts) < 2:
        return 0
    lines = [[], []]
    for h, m, two in contacts:
        x = m[u] - m[axis] * normal[u] / normal[axis]
        y = m[v] - m[axis] * normal[v] / normal[axis]
        k = int(abs(x) < abs(y))
        direction = y if k else x
        if abs(direction) < 0.001 or abs(x if k else y) > 0.05 * abs(direction):
            continue
        a, b = h[u] * scale + ox, h[v] * scale + oy
        # Solve the plane equation at the centre of the other axis.
        t = (b + x / y * (a - 0.5)) if k else (a + y / x * (b - 0.5))
        if -0.05 <= t <= 1.05:
            lines[k].append((t, 0 if two else 1 if direction > 0 else -1))
    if not all(lines):
        return 0
    values = []
    for entries in lines:
        d = sum(t for t, _ in entries) / len(entries)
        signs = {s for _, s in entries}
        if len(signs) == 1:
            d -= signs.pop() * min(0.125, 0.012 * scale)
        values.append(max(0, min(63, round(63 * d))))
    # A displaced tap can be across a second barrier. Check the interior
    # of each region. If the destination is blocked when another site
    # can see the position, retain the single-plane partition.
    for i, p in enumerate(points):
        a, b = values[0] / 63.0, values[1] / 63.0
        x0, x1 = (a, 1.0) if i & 1 else (0.0, a)
        y0, y1 = (b, 1.0) if i & 2 else (0.0, b)
        if x1 <= x0 or y1 <= y0:
            continue
        for fx in (0.25, 0.75):
            for fy in (0.25, 0.75):
                q = p.copy()
                q[u] = (x0 + fx * (x1 - x0) - ox) / scale
                q[v] = (y0 + fy * (y1 - y0) - oy) / scale
                q[axis] -= normal.dot(q - p) / normal[axis]
                if not clear(p, q) and any(clear(other, q) for other in points):
                    return 0
    # 0x7400..0x7bff in both signs are the remaining normal half patterns.
    value = values[0] + 64 * values[1]
    return (0x7400 + (value & 0x7FF)) | ((value & 0x800) << 4)


def directions(axis, sign):
    # Hemisphere diamond to a square, sampled at 64 by 32 directions. This
    # affects only sky visibility. The radiometric solve remains at 2,048.
    y, x = np.mgrid[:32, :64]
    s, t = 2 * x.ravel() / 63.0 - 1.0, 2 * y.ravel() / 31.0 - 1.0
    u, v = (s + t) * 0.5, (s - t) * 0.5
    vectors = np.empty((len(x.ravel()), 3))
    vectors[:, (axis + 1) % 3] = u
    vectors[:, (axis + 2) % 3] = v
    vectors[:, axis] = sign * np.maximum(0.0, 1.0 - abs(u) - abs(v))
    return [Vector(r).normalized() for r in vectors]


def partitions(world, domain, layout):
    """Inactive mip cells can use the spare component. A mip chain cannot cross a cut."""
    codes = np.zeros(layout.key.shape, "<u2")
    changed = np.zeros(domain.total, dtype=bool)
    stats = Counter()
    tree = world.solid.tree
    sided = np.repeat(world.two[world.solid.indices], np.diff(np.r_[0, world.solid.ends]))

    ids = domain.ids[np.repeat(world.eligible, world.ends - world.starts)]
    for j in np.flatnonzero(domain.macro & ~layout.actual):
        x, y = map(int, layout.offset[j])
        width, height = map(int, layout.size[j])
        scale = float(layout.rate[j])
        axis = int(domain.axis[j])
        u, v = map(int, domain.axes[j])
        normal = Vector(domain.n[j])
        center = domain.middle[j]
        bx = 0.5 * (width - 1) - float(center[u]) * scale
        by = 0.5 * (height - 1) - float(center[v]) * scale
        a, b = layout.first[j]
        if b - a < 2:
            continue
        points = [Vector(p) for p in layout.sites[a:b, :3]]
        normals = [Vector(n) for n in layout.sites[a:b, 3:]]
        votes = [None] * len(points)
        tile = (layout.key[y : y + height, x : x + width] - a).tolist()
        for dy in range(height - 1):
            high, low = tile[dy + 1], tile[dy]
            for dx in range(width - 1):
                a0, a1, b0, b1 = low[dx], low[dx + 1], high[dx], high[dx + 1]
                if a0 == a1 == b0 == b1:
                    continue
                selected = points[a0], points[a1], points[b0], points[b1]
                code = encode(
                    selected,
                    normal,
                    axis,
                    u,
                    v,
                    scale,
                    bx - dx,
                    by - dy,
                    tree.ray_cast,
                    sided,
                    world.geo.clear,
                    world.geo.epsilon,
                    stats,
                )
                if not code:
                    continue
                if not layout.sharp[j] and code & 32767 < 0x7400:
                    # Cache geometry votes only where a solid already cuts
                    # the sheet. Sharp and multi-axis cells keep their rule.
                    keys = (a0, a1, b0, b1)
                    for k in keys:
                        if votes[k] is None:
                            votes[k] = rear_hits(tree.ray_cast, sided, points[k], normals[k])
                    counts = [votes[k] for k in keys]
                    if min(counts) == 0 and max(counts) >= 5:
                        stats["mixed"] += 1
                        revised = refit(
                            code,
                            selected,
                            [normals[k] for k in keys],
                            counts,
                            j,
                            ids,
                            u,
                            v,
                            scale,
                            bx - dx,
                            by - dy,
                            tree.ray_cast,
                            sided,
                            world.geo.clear,
                        )
                        stats["refit"] += int(revised != code)
                        code = revised
                    if min(counts) == 0 and max(counts) > 0:
                        revised = support_plane(
                            code, selected, [normals[k] for k in keys], counts, j, ids, u, v, scale,
                            bx - dx, by - dy, tree.ray_cast, world.geo.clear,
                        )
                        stats["supported"] += int(revised != code)
                        code = revised
                codes[y + dy, x + dx] = code
                changed[j] = True
    if not np.isfinite(codes.view("<f2")).all() or (layout.actual & changed).any():
        raise ValueError("Invalid partition encoding")
    return codes, changed, stats


def prepare_exterior(world, domain, sharp, size, rate):
    """Trace the existing exterior test once per sharp sample, before spending the remaining bytes."""
    from .placement import raster, topology

    topology(domain)
    result, grid = {}, {}
    total = 0
    limit = min(128 * 1024**2, world.limit - world.reserved)
    for j in np.flatnonzero(sharp):
        stats = Counter()
        rows = raster(world, domain, j, size[j], rate[j], False, stats)
        samples, links, _, _ = rows
        axis = int(domain.axis[j])
        sign = 1 if domain.n[j, axis] > 0 else -1
        if (axis, sign) not in grid:
            grid[axis, sign] = directions(axis, sign)
        rays = grid[axis, sign]
        unique = {}
        keys = np.empty(len(samples), "<u4")
        total += 12 + 4 * links.size
        for i, sample in enumerate(samples):
            origin = Vector(sample[:3])
            clear = np.fromiter(
                (world.solid.tree.ray_cast(origin, ray, world.solid.reach)[0] is None for ray in rays),
                bool,
                count=2048,
            )
            block = np.packbits(clear, bitorder="little").tobytes()
            keys[i] = unique.setdefault(block, len(unique))
            if total + 256 * len(unique) > limit:
                return False
        total += 256 * len(unique)
        tag = 8 | (4 if sign < 0 else 0) | axis
        result[j] = (rows, stats, tag, keys[links], b"".join(unique))
    domain.exterior = result
    domain.exterior_bytes = total
    return True
