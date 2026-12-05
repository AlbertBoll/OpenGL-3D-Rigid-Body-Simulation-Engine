"""Cook an explicitly selected, immutable material cache entry for the opt-in Editor profile."""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import time
from contextlib import contextmanager

from PIL import Image


ENCODER_SHA = "dcfdec10244e02cf5037fba089c55fb7e1326b1c8181742d77d15fa5cb5eef06"
RECIPE = "top-left|all-mips|box|directxtex-may2026-x-aw1024"
MAX_CACHE = 1280 * 1024**2


def digest(data):
    return hashlib.sha256(data).hexdigest()


def within(project, uri):
    if not uri.startswith("project://"):
        raise ValueError("Expected a project asset URI")
    p = (project / uri[len("project://"):]).resolve(strict=True)
    p.relative_to(project)
    return p


@contextmanager
def writer(cache):
    import msvcrt
    cache.mkdir(parents=True, exist_ok=True)
    with (cache / "material-cook.lock").open("a+b") as lock:
        if not lock.tell():
            lock.write(b"\0")
            lock.flush()
        lock.seek(0)
        msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        try:
            yield
        finally:
            lock.seek(0)
            msvcrt.locking(lock.fileno(), msvcrt.LK_UNLCK, 1)


def cook(project_file, asset, encoder, cache):
    start = time.perf_counter()
    root = project_file.parent.resolve()
    project_id = int(json.loads(project_file.read_bytes())["projectId"], 16)
    record = json.loads(within(root, asset).read_bytes())
    role = record["role"]
    if role not in ("BaseColor", "Emissive", "PackedORM") or record["orientation"] != "TopLeft" or record["mips"] != "Generate":
        raise ValueError("Unsupported sample interpretation")
    source = within(root, record["source"])
    source_sha = digest(source.read_bytes())
    with Image.open(source) as image:
        w, h = image.size
        if image.format != "PNG" or w * h * 4 > 128 * 1024**2 or w * h * 4 < 512 * 1024:
            raise ValueError("Source outside the PNG preparation budget")
        extrema = image.convert("RGBA").getextrema()
    if extrema[3] != (255, 255):
        raise ValueError("Preserve authored alpha through the lossless path")
    packed = role == "PackedORM"
    if packed and (extrema[0] != (0, 0) or record["colorSpace"] != "Linear" or record.get("sampler")):
        raise ValueError("Packed channel or sampler requires the lossless path")
    srgb = record["colorSpace"] == "SRGB"
    code = 83 if packed else (99 if srgb else 98)
    role_id = {"BaseColor": 0, "Emissive": 1, "PackedORM": 4}[role]
    def recipe_key(number):
        recipe = f"material-bc-v1|{project_id}|{source_sha}|{number}|{code}|{'BG-to-RG' if packed else 'RGBA'}|{RECIPE}"
        return digest(recipe.encode("ascii"))
    key = recipe_key(role_id)
    cache.mkdir(parents=True, exist_ok=True)
    final = cache / (key + ".gebc")
    levels = max(w, h).bit_length()
    sizes = [((max(1, w >> i) + 3) // 4) * ((max(1, h >> i) + 3) // 4) * 16 for i in range(levels)]
    expected = 180 + sum(sizes)
    for existing_key in ([key] if packed else [recipe_key(0), recipe_key(1)]):
        existing = cache / (existing_key + ".gebc")
        if not existing.is_file():
            continue
        entry = existing.read_bytes()
        if len(entry) != expected or entry[:32] != bytes.fromhex(digest((existing_key + digest(entry[180:])).encode("ascii"))):
            raise ValueError("Existing cooked entry failed verification")
        return dict(asset=asset, role=role, key=existing_key, reused=True, bytes=expected)
    used = sum(p.stat().st_size for p in cache.glob("*.gebc"))
    if used + expected > MAX_CACHE or shutil.disk_usage(cache).free < 2 * 1024**3 + expected * 3:
        raise ValueError("Cook cache capacity or disk reserve reached")
    with tempfile.TemporaryDirectory(dir=cache) as tmp:
        temp = Path(tmp)
        fmt = "BC5_UNORM" if packed else ("BC7_UNORM_SRGB" if srgb else "BC7_UNORM")
        options = ["--swizzle", "bgra"] if packed else ["-bc", "x", "-aw", "1024"]
        args = [str(encoder), "-nologo", "-dx10", "-m", "0", "-if", "BOX", "-f", fmt,
                "-srgb" if srgb else "--ignore-srgb", *options, "-o", str(temp), str(source)]
        subprocess.run(args, check=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        dds = (temp / (source.stem + ".dds")).read_bytes()
        header = list(struct.unpack("<37I", dds[:148]))
        if (header[0], header[3], header[4], header[7], header[32], header[33], header[35], len(dds)) != (
                0x20534444, h, w, levels, code, 3, 1, expected - 32):
            raise ValueError("Encoder output dimensions, format or mip chain changed")
        blocks = memoryview(dds)[148:]
        if not packed:
            # Opaque alpha must remain exactly one at every material cutoff and mip.
            offset = 0
            for i, size in enumerate(sizes):
                header[3:6] = [max(1, h >> i), max(1, w >> i), size]
                header[7] = 1
                with Image.open(io.BytesIO(struct.pack("<37I", *header) + blocks[offset:offset+size].tobytes())) as mip:
                    if mip.getchannel("A").getextrema() != (255, 255):
                        raise ValueError(f"Alpha changed in mip {i}; retaining the lossless source")
                offset += size
        seal = bytes.fromhex(digest((key + digest(blocks)).encode("ascii")))
        if digest(source.read_bytes()) != source_sha or json.loads(within(root, asset).read_bytes()) != record:
            raise ValueError("Material source changed during cooking")
        generation = temp / "verified.tmp"
        with generation.open("xb") as out:
            out.write(seal)
            out.write(dds)
        # All writers of a given key produce interchangeable verified entries.
        os.replace(generation, final)
    return dict(asset=asset, key=key, sourceSHA=source_sha, format=fmt, mips=levels,
                bytes=expected, seconds=round(time.perf_counter()-start, 3))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("project", "encoder", "cache"):
        parser.add_argument("--" + name, required=True, type=Path)
    parser.add_argument("asset", nargs="+", help="project:// texture asset URI")
    args = parser.parse_args()
    if digest(args.encoder.read_bytes()) != ENCODER_SHA:
        parser.error("DirectXTex encoder differs from the version in the cache recipe")
    with writer(args.cache):
        for uri in args.asset:
            print(json.dumps(cook(args.project, uri, args.encoder.resolve(), args.cache.resolve())), flush=True)
