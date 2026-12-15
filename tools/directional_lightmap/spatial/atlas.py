"""Complete base coverage first, then rank spatial refinement within the shared payload allowance."""

from types import SimpleNamespace
import numpy as np
from transport import basis

AXES = np.array([[1, 2], [0, 2], [0, 1]])
Y = np.array([0.2126, 0.7152, 0.0722], dtype="f")
MIB = 1 << 20


def morton(points):
    # 12.5 cm cells within four-metre world regions. Signed coordinates
    # are offset before interleaving. Region order is independent of views.
    u = np.floor(points * 8).astype("i8") + 2**19
    assert (u >= 0).all() and (u < 2**20).all()
    code = np.zeros(len(u), "i8")
    for i in range(20):
        for d in range(3):
            code |= ((u[:, d] >> i) & 1) << (3 * i + d)
    return code


def dimensions(p, density, mips):
    # Minimum in-sheet guard to texel centre plus subtexel allowance.
    # A negative stored density selects L0, retaining bilinear interpolation.
    density = np.where(p.macro, density, 0.0)
    assert np.all(density[p.macro] > 0) and not np.any(mips & ~p.macro)
    step = np.where(mips, 4, 1)
    size = np.ceil(p.span * (density / step)[:, None] + 1.021).astype("i") * step[:, None]
    size[~p.macro] = 1
    # Pack centers at the projected midpoints. Gutter always stays on the
    # same connected side. A point is addressed at a base texel centre.
    return size


def pack(p, size, mips, width):
    assert width % 4 == 0 and size.max() <= width
    # Decreasing-height shelves leave both vertical and horizontal slack
    # for point records. All mip-addressable blocks stay 4-aligned.
    offset = np.zeros_like(size)
    height = 0
    free = []
    for mip in (True, False):
        ids = np.flatnonzero(p.macro & (mips == mip))
        ids = ids[np.lexsort((p.morton[ids], -size[ids, 1]))]
        if mip:
            assert not np.any(size[ids] % 4)
        used = width
        last = 0
        for idx in ids:
            w, h = map(int, size[idx])
            if used + w > width:
                if used < width:
                    free.append((used, height - last, width - used, last))
                used = 0
                height += h
                last = h
            offset[idx] = [used, height - h]
            if h < last:
                free.append((used, height - last, w, last - h))
            used += w
        if used < width:
            free.append((used, height - last, width - used, last))
        if mip:
            assert height % 4 == 0
    pt = np.flatnonzero(~p.macro)
    pt = pt[np.argsort(p.morton[pt], kind="stable")]
    # Keep micro-geometry contiguous. Use only contiguous hole runs, and let
    # the last one end on any texel (none of the points have a mip footprint).
    k = 0
    for x, y, w, h in free:
        if k == len(pt):
            break
        take = min(w * h, len(pt) - k)
        v = np.arange(take, dtype="i")
        key = pt[k : k + take]
        offset[key, 0] = x + v % w
        offset[key, 1] = y + v // w
        k += take
    v = np.arange(len(pt) - k, dtype="i")
    offset[pt[k:], 0] = v % width
    offset[pt[k:], 1] = height + v // width
    height += int((len(v) + width - 1) // width)
    return (width, (height + 3) // 4 * 4), offset


def directory(world, p):
    """One occupancy bit and one run-start bit per side. A run never crosses a block."""
    used = np.repeat(world.eligible, world.ends - world.starts)
    ids = p.ids[used].ravel()
    assert len(ids) == 2 * world.triangles
    lanes = np.flatnonzero(ids)
    if not len(lanes):
        raise ValueError("No mapped triangle sides")
    stream = ids[lanes]
    start = np.r_[True, (lanes[1:] // 32 != lanes[:-1] // 32) | (stream[1:] != stream[:-1])]
    runs = np.zeros(len(ids), bool)
    runs[lanes[start]] = True
    n = (len(ids) + 31) // 32

    def mask(values):
        return np.packbits(np.pad(values, (0, 32 * n - len(ids))), bitorder="little").view("<u4")

    pointers = 3 * n + np.searchsorted(lanes[start], 32 * np.arange(n))
    p.blocks = np.array([mask(ids != 0), mask(runs), pointers], dtype="<u4").T.copy()
    p.runs = stream[start]
    assert np.array_equal(stream, p.runs[np.cumsum(start) - 1])
    p.index_bytes = p.blocks.nbytes + p.runs.nbytes


def pitch(levels):
    # Three RGBA16F layers. L1 and L2 use the same format as L0.
    return 24 if levels == 1 else 31.5


def surfaces(rows, ids):
    """Named views into the immutable receiver matrix."""
    result = SimpleNamespace(rows=rows, ids=ids, total=len(rows))
    result.kind, result.draw, result.side, result.axis, result.witness = rows[:, :5].astype("i").T
    result.area, result.pos, result.n = rows[:, 5], rows[:, 6:9], rows[:, 9:12]
    result.lo, result.hi = rows[:, 12:15], rows[:, 15:18]
    result.axes = AXES[result.axis]
    result.span = np.take_along_axis(result.hi - result.lo, result.axes, axis=1)
    result.macro = (result.kind == 1) | (result.kind == 2)
    result.middle = (result.lo + result.hi) * 0.5
    result.morton = morton(result.middle)
    result.wide = result.macro & (result.area > 0.32) & (result.span.min(1) > 0.48)
    return result


def layout(world, domain, rate, mips, sharp, levels):
    """Price occupied pages, padding, signed mip levels and all other resident contributions."""
    size = dimensions(domain, rate, mips)
    if size.max() > 4096:
        return None
    # Keep shelf alignment predictable for large scenes without charging a full
    # 2048-wide row to a small asset. No oversized storage is ever allocated.
    used = int(np.prod(size, axis=1).sum())
    if not hasattr(domain, "blocks"):
        directory(world, domain)
    texels = pitch(levels)
    tables = domain.index_bytes + 16 * int(domain.macro.sum())
    angular = 0
    if sharp.any():
        from .barriers import prepare_exterior

        # These planar sheets have a fixed rate through refinement. Price
        # each distinct grid exactly, including its per-texel address.
        space = min(128 * MIB, world.limit - world.reserved - used * texels) - tables
        minimum = int(268 * sharp.sum() + 4 * np.prod(size[sharp], axis=1).sum())
        if minimum > space or "no_exterior" in vars(domain):
            return None
        if not hasattr(domain, "exterior"):
            if not prepare_exterior(world, domain, sharp, size, rate):
                domain.no_exterior = True
                return None
        angular = domain.exterior_bytes
    tables += angular
    fixed = world.reserved + tables
    if fixed + used * texels > world.limit or tables > 128 * MIB:
        return None
    width = min(2048, max(16, 1 << (int(np.sqrt(used)) - 1).bit_length()))
    width = max(width, 1 << (int(size.max()) - 1).bit_length())
    extent, offset = pack(domain, size, mips, width)
    if extent[1] > 4096 and width < 4096:
        extent, offset = pack(domain, size, mips, 4096)
    total = int(fixed + texels * np.prod(extent))
    if extent[1] > 4096 or total > world.limit:
        return None
    return SimpleNamespace(
        size=size,
        extent=extent,
        offset=offset,
        rate=rate,
        mips=mips,
        sharp=sharp,
        levels=levels,
        total=total,
        angular=angular,
        tables=tables,
    )


def coarse(world, domain):
    empty = np.zeros_like(domain.macro)
    for rate in (4.0, 3.0, 2.0, 1.0, 0.5):
        candidate = layout(world, domain, np.where(domain.macro, rate, 0.0), empty, empty, 1)
        if candidate is not None:
            return candidate
    raise ValueError("Complete coarse coverage exceeds the selected lighting or descriptor limits")


def importance(base, parent):
    selected = np.flatnonzero(base.macro)
    score = np.zeros(base.total)
    if not len(selected):
        return score
    start = parent.points
    irradiance = (
        np.einsum("nd,ndc->nc", basis(parent.sites[start:, 3:]), parent.data[start:].astype("f")) @ Y
    )
    order = selected[np.argsort(parent.first[selected, 0])]
    offsets = parent.first[order, 0] - start
    low = np.minimum.reduceat(irradiance, offsets)
    high = np.maximum.reduceat(irradiance, offsets)
    score[order] = (
        (high - low) / (0.012 + np.maximum(0, high))
        + 0.6 * parent.modified[order]
        + 0.35 * (base.kind[order] == 2)
    )
    return score


def refine(world, base, parent):
    """Prefer connected spatial support, then angular detail and usable mips."""
    from .receivers import connected

    sharp = base.macro & world.sharp[base.draw]
    mip = base.wide & ~sharp & ~parent.modified
    rows, ids, keep, changed, prior = connected(world, base, sharp | mip, parent.rate)
    final = surfaces(rows, ids)
    floor = parent.rate[keep]
    off = np.zeros(final.total, bool)
    # A chain on a few broad sheets also charges the unused levels of
    # every point. Keep an affordable connected sampling rate before
    # considering extra levels at a lower rate.
    for exterior in (sharp[keep], off) if sharp.any() else (off,):
        for minimum in (12.0, 8.0, 6.0, 4.0) if len(changed) else (4.0,):
            rate = floor.copy()
            rate[changed] = np.maximum(prior, minimum)
            rate[exterior] = 24
            for filtered in (mip[keep], off) if mip.any() else (off,):
                start = layout(world, final, rate, filtered, exterior, 3 if filtered.any() else 1)
                if start is None:
                    continue
                # The new sheets already have a guaranteed spatial rate. Existing
                # uninterrupted surfaces compete on variation per extra texel.
                eligible = final.macro & ~exterior
                eligible[changed] = False
                score = importance(base, parent)[keep]
                plan = upgrade(world, final, start, score, np.flatnonzero(eligible))
                return final, plan, keep, changed
    # No affordable regrouping. Preserve full coverage at the coarse rate.
    return base, parent, np.arange(base.total), np.empty(0, "i")


def upgrade(world, domain, plan, score, eligible):
    """Monotone marginal steps. Reprice aligned shelves before accepting any refinement."""
    free = world.limit - plan.total - min(MIB, world.limit // 64)
    if free <= 0 or not len(eligible):
        return plan
    utility = (0.09 + score[eligible]) * np.sqrt(domain.area[eligible])
    order = []
    previous = np.full(len(eligible), np.inf)
    before = plan.size[eligible]
    low = plan.rate[eligible[0]]
    for high in (1.0, 2.0, 3.0, 4.0, 6.0, 8.0, 12.0, 16.0):
        if high <= low:
            continue
        after = dimensions(domain, high, plan.mips)[eligible]
        extra = np.prod(after, axis=1) - np.prod(before, axis=1)
        marginal = utility * (1.0 / low - 1.0 / high) / np.maximum(extra, 0.125)
        marginal = np.minimum(marginal, previous * 0.999)
        order.append((marginal, eligible, np.full_like(eligible, high), extra))
        previous, before, low = marginal, after, high
    marginal, key, level, extra = (np.concatenate(values) for values in zip(*order))
    ranked = np.argsort(-marginal, kind="stable")
    cost = np.cumsum(extra[ranked]) * pitch(plan.levels)
    for fraction in (1.0, 0.9, 0.5):
        selected = ranked[cost <= free * fraction]
        rates = plan.rate.copy()
        np.maximum.at(rates, key[selected], level[selected])
        result = layout(world, domain, rates, plan.mips, plan.sharp, plan.levels)
        if result is not None:
            return result
    return plan
