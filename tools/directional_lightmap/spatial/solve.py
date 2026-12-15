"""Six-bounce, linear hemisphere transport with block-level recovery."""

from pathlib import Path
import hashlib
import os
import tempfile

import bpy
import numpy as np
from angular import direction_count, project

RAYS = direction_count(16)
BATCH = 262144 // RAYS
BLOCK = 32768


def cache_key(scene, domain, sites):
    """Invalidate the stream if any input, implementation, origin or random order changes."""
    h = hashlib.sha256()
    h.update(bpy.app.build_hash)
    tools = Path(__file__).resolve().parents[2]
    for folder in ("directional_lightmap", "irradiance_bake"):
        for path in sorted((tools / folder).rglob("*.py")):
            h.update(path.relative_to(tools).as_posix().encode())
            h.update(hashlib.sha256(path.read_bytes()).digest())
    h.update(scene)
    h.update(domain)
    h.update(memoryview(np.ascontiguousarray(sites)))
    return h.hexdigest()


def save_block(path, values):
    data = values.tobytes()
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        f.write(hashlib.sha256(path.stem.encode() + data).digest())
        f.write(data)
    os.replace(f.name, path)


def load_block(path, size):
    if path.stat().st_size != 32 + size * 54:
        raise ValueError(f"Bad block length at {path}")
    block = path.read_bytes()
    if hashlib.sha256(path.stem.encode() + block[32:]).digest() != block[:32]:
        raise ValueError(f"Bad block digest at {path}")
    return np.frombuffer(block, "<f2", offset=32).reshape(size, 9, 3)


def isolated(layout, score):
    # Only distinct, complete 3 x 3 neighborhoods on one chart.
    # No comparison across packed tiles or repeated addresses in the footprint.
    flagged = []
    for j in np.flatnonzero((layout.rate > 0) & (layout.size.min(1) >= 3)):
        x, y = layout.offset[j]
        w, h = layout.size[j]
        cells = layout.key[y : y + h, x : x + w]
        neighbors = np.lib.stride_tricks.sliding_window_view(cells, (3, 3))
        for start in range(0, h - 2, 64):
            ids = neighbors[start : start + 64].reshape(-1, 9)
            values = score[ids]
            flank = np.maximum(values[:, :4].max(1), values[:, 5:].max(1))
            peaks = ids[values[:, 4] > 2.0 * flank]
            valid = (np.diff(np.sort(peaks, axis=1), axis=1) > 0).all(1)
            flagged.extend(peaks[valid, 4])
    return np.unique(np.asarray(flagged, dtype="i"))


def confirm(solver, layout, spatial=False):
    # Screen the magnitude of the signed RGB constant coefficient. A whole-map
    # extreme can include a real emitter. A local peak can be a real aperture.
    # Measure each site independently before considering a replacement.
    score = np.max(np.abs(layout.data[:, 0].astype(float)), axis=1)
    if spatial:
        flagged = isolated(layout, score)
        ratio, seed, limit = 2.0, 44, None
    else:
        positive = score[score > 0]
        limit = float(np.quantile(positive, 0.999) * 4) if len(positive) else 0.0
        flagged = np.flatnonzero(score > limit)
        ratio, seed = 16.0, 43
    evidence = []
    rng = np.random.default_rng(seed)
    count = 0
    before = solver.scene.cycles.seed
    try:
        solver.scene.cycles.seed = seed
        for start in range(0, len(flagged), BLOCK // 4):
            group = flagged[start : start + BLOCK // 4]
            p = np.repeat(layout.sites[group].astype(float), 4, axis=0)
            n = p[:, 3:]
            n /= np.linalg.norm(n, axis=1)[:, None]
            estimates = np.empty((len(p), 9, 3))
            batches = solver.batches(p[:, :3], n, RAYS, rng, BATCH)
            for first, (rays, light, solid) in zip(range(0, len(p), BATCH), batches, strict=True):
                span = slice(first, first + BATCH)
                estimates[span] = project(n[span], rays, light, solid)
            sh = estimates.reshape(len(group), 4, 9, 3)
            if not np.isfinite(sh).all() or abs(sh).max() >= 65504:
                raise ValueError("Unrepresentable confirmation sample")
            alt = np.max(np.abs(sh[:, :, 0]), axis=2)
            # All four fresh estimates must disagree. Never clip a single ray
            # or derive a colour from other sites. Replace all coefficients together.
            # Four empty repeats cannot rule out a rare real path.
            high = alt.max(1)
            unstable = (high > 0) & (score[group] > ratio * high)
            count += int(unstable.sum())
            layout.data[group[unstable]] = sh[unstable].mean(1)
            for site, check, replaced in zip(group, alt, unstable):
                evidence.append(
                    dict(
                        index=int(site),
                        original=float(score[site]),
                        verification=check.tolist(),
                        replaced=bool(replaced),
                    )
                )
    finally:
        solver.scene.cycles.seed = before
    return dict(
        limit=limit,
        flagged=len(flagged),
        replaced=count,
        extraRays=len(flagged) * 4 * RAYS,
        checks=evidence,
    )


def transport(solver, label, descriptor, layout, parent=None, work=None):
    if RAYS != 2048 or solver.scene.cycles.max_bounces != 6:
        raise ValueError("Incompatible transport sampling settings")
    rng = np.random.default_rng(42)
    values = np.empty((len(layout.sites), 9, 3), "<f2")
    same = layout.source >= 0
    if same.any():
        values[same] = parent.data[layout.source[same]]
    solve = np.flatnonzero(~same)
    if work:
        key = cache_key(descriptor, label.encode(), layout.sites[solve])
        work.mkdir(parents=True, exist_ok=True)
    resumed = 0
    for offset in range(0, len(solve), BLOCK):
        subset = solve[offset : offset + BLOCK]
        path = work / f"{key}-{offset}.sh9" if work else None
        if path and path.exists():
            values[subset] = load_block(path, len(subset))
            rng.random((len(subset), 2))
            resumed += len(subset)
            continue
        p = layout.sites[subset].astype(float)
        normal = p[:, 3:]
        normal /= np.linalg.norm(normal, axis=1)[:, None]
        batches = solver.batches(p[:, :3], normal, RAYS, rng, BATCH)
        for first, (rays, light, omega) in zip(range(0, len(subset), BATCH), batches, strict=True):
            span = slice(first, first + BATCH)
            ids = subset[span]
            sh = project(normal[span], rays, light, omega)
            if not np.isfinite(sh).all() or abs(sh).max() >= 65504:
                raise ValueError("Unrepresentable hemisphere response")
            values[ids] = sh
        if path:
            save_block(path, values[subset])
        print(label, offset + len(subset), "of", len(solve), flush=True)
    if not np.isfinite(values).all():
        raise ValueError("Non-finite transport")
    layout.data = values
    return dict(
        total=len(values),
        inherited=int(same.sum()),
        resumed=resumed,
        confirmation=confirm(solver, layout),
        spatialConfirmation=confirm(solver, layout, spatial=True) if parent is not None else None,
        rays=(len(solve) - resumed) * RAYS,
    )
