"""One resident surface atlas. Preserve SH9 luminance, normal colour, cuts and visibility."""

import json
import struct
import numpy as np

import indexing
from transport import basis


def compact(sh, normals):
    # Preserve the actual normal's RGB chromaticity with the original DC
    # luminance. The eight directional terms stay signed and unnormalized.
    # Thus hardware interpolation is linear in every luminance coefficient.
    y = np.einsum("ijk,k->ij", sh, [0.2126, 0.7152, 0.0722])
    rgb = np.maximum(0.0, np.einsum("ij,ijk->ik", basis(normals), sh))
    energy = rgb @ [0.2126, 0.7152, 0.0722]
    scale = np.divide(y[:, 0], energy, out=np.zeros_like(energy), where=energy > 0)
    rgb *= scale[:, None]
    rgb[energy == 0] = sh[energy == 0, 0]
    values = np.column_stack([rgb, y[:, 1:]])
    if not np.isfinite(values).all() or np.abs(values).max() > 65504 or (y[:, 0] < 0).any():
        raise ValueError("Unrepresentable directional lighting")
    return values.astype("<f2")


def raw(level):
    h, w = level.shape[:2]
    assert np.isfinite(level).all()
    return np.ascontiguousarray(level.reshape(h, w, 3, 4).transpose(2, 0, 1, 3), dtype="<f2").tobytes()


def layers(q):
    w, h = q.extent
    current = np.zeros((h, w, 12), "<f2")
    packed = np.empty((len(q.data), 11), "<f2")
    for start in range(0, len(q.data), 65536):
        i = slice(start, start + 65536)
        packed[i] = compact(q.data[i].astype(float), q.sites[i, 3:].astype(float))
    valid = q.key >= 0
    current[valid, :11] = packed[q.key[valid]]
    assert not q.codes[~valid].any()
    current[:, :, 11] = q.codes.view("<f2")
    assert np.array_equal(current[:, :, 11].view("<u2"), q.codes)
    parts = [raw(current)]
    if q.levels == 1:
        assert not q.actual.any()
        return parts
    assert q.levels == 3
    labels = np.full((h, w), -1, "i")
    for j in np.flatnonzero(q.actual):
        x, y = q.offset[j]
        a, b = q.size[j]
        assert (labels[y : y + b, x : x + a] < 0).all()
        labels[y : y + b, x : x + a] = j
    assert np.all(valid[labels >= 0])
    assert not q.codes[labels >= 0].any()
    current[labels < 0] = 0
    for lod in [1, 2]:
        lh, lw = h >> lod, w >> lod
        keys = labels.reshape(lh, 2, lw, 2)
        assert np.all(keys == keys[:, 0:1, :, 0:1])
        labels = keys[:, 0, :, 0].copy()
        # Form the parent from the exact signed child values retained on disk.
        current = current.reshape(lh, 2, lw, 2, 12).mean((1, 3), dtype="f4").astype("<f2")
        parts.append(raw(current))
    return parts


def descriptor(world, scene):
    """Pin every imported input used by the snapshot, independent of any prior lightmap."""
    snap = world.snap
    doc = json.dumps(snap.doc, ensure_ascii=False, separators=(",", ":"), allow_nan=False).encode()
    files = {
        name: pin
        for name, pin in snap.inputs.items()
        if name.startswith("Assets/") and snap.root / name != scene
    }
    if len(doc) > 8 * 1024**2 or not 0 < len(files) <= 65536:
        raise ValueError("Scene or asset count exceeds GELM descriptor limits")
    result = bytearray(doc)
    for name, pin in sorted(files.items()):
        uri = ("project://" + name).encode()
        if len(uri) > 32768:
            raise ValueError("Oversized input URI")
        result.extend(struct.pack("<I", len(uri)) + uri + bytes.fromhex(pin))
    result.extend(world.draws)
    if len(result) + indexing.HEADER.size > 16 * 1024**2:
        raise ValueError("Oversized static lighting descriptor")
    return len(doc), len(files), bytes(result)


def table(domain, layout, changed):
    projected = domain.macro
    assert not (changed & ~projected).any()
    # A point address occupies one directory entry. No transform, no
    # infinitesimal density, no dependence on the magnitude of world space.
    count = int(projected.sum())
    address = np.zeros(domain.total + 1, "<u4")
    address[1:][projected] = np.arange(1, count + 1)
    xy = layout.offset[~projected].astype("<u4")
    address[1:][~projected] = 0x80000000 | xy[:, 0] | (xy[:, 1] << 12)
    stream = address[domain.runs]
    assert (stream != 0).all() and np.all(xy < layout.extent)
    rows = np.empty((count, 4), "<f4")
    tags = rows.view("<u4")[:, 0]
    tags[:] = domain.axis[projected]
    tags[changed[projected]] |= 16
    filtered = (layout.actual | (layout.levels == 1)) & ~changed
    rows[:, 1] = np.where(filtered, layout.rate, -layout.rate)[projected]
    axis = domain.axes[projected]
    midpoint = np.take_along_axis(domain.middle[projected], axis, 1)
    scale = np.abs(rows[:, 1, None])
    origin, size = layout.offset[projected], layout.size[projected]
    rows[:, 2:] = origin + 0.5 * size - midpoint * scale
    lower = np.take_along_axis(domain.lo[projected], axis, 1) * scale + rows[:, 2:]
    upper = np.take_along_axis(domain.hi[projected], axis, 1) * scale + rows[:, 2:]
    margin = np.minimum(lower - origin, origin + size - upper)
    required = np.where(layout.actual[projected], 2.0, 0.5)
    if not np.isfinite(rows[:, 1:]).all() or not np.all(margin > required[:, None]):
        raise ValueError("UV precision is insufficient to preserve the filter footprint")
    bits = bytearray()
    for j in np.flatnonzero(layout.sharp):
        _, _, sign_axis, keys, data = domain.exterior[j]
        word = 4 * count + len(bits) // 4
        tags[address[j + 1] - 1] = (word << 4) | sign_axis
        x, y = layout.offset[j]
        w, h = layout.size[j]
        assert keys.shape == (h, w) and len(data) == 256 * (int(keys.max()) + 1)
        bits.extend(struct.pack("<4HI", x, y, w, h, len(data) // 256))
        pointers = word + 3 + keys.size + 64 * keys
        bits.extend(pointers.astype("<u4").tobytes())
        bits.extend(data)
    assert len(bits) == layout.angular
    return count, domain.blocks.tobytes() + stream.tobytes() + rows.tobytes() + bits


def encode(world, domain, layout, source):
    from .barriers import partitions

    layout.codes, changed, stats = partitions(world, domain, layout)
    width, height = layout.extent
    if layout.levels == 3 and not layout.actual.any():
        layout.levels = 1
        layout.total -= 24 * sum((width >> k) * (height >> k) for k in (1, 2))
    count, words = table(domain, layout, changed)
    texture = b"".join(layers(layout))
    size, files, desc = source
    prefix = (
        indexing.HEADER.pack(
            b"GELM0005",
            width,
            height,
            layout.levels,
            len(world.records),
            world.triangles,
            count,
            size,
            files,
        )
        + desc
    )
    total = len(texture) + len(words) + world.reserved
    if len(words) != layout.tables or total != layout.total or total > world.limit:
        raise ValueError("Predicted and actual combined lighting payload differ")
    return prefix + words + texture, dict(
        cells=int(np.count_nonzero(layout.codes)),
        planes=stats,
        descriptor=len(prefix),
        index=domain.index_bytes,
        runs=len(domain.runs),
        transforms=count,
        tableBytes=len(words),
        coefficients=len(texture),
    )
