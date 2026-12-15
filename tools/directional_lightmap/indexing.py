"""Losslessly reindex a GELM. No geometry or transport import is required.

The caller supplies the scene digest and the *remaining* byte allowance
after other live lighting. Write to a new URI and bind the returned digest.
"""
from array import array
from dataclasses import dataclass
import hashlib
import math
from pathlib import Path
import struct
import sys

WIDE, PAIRED, SPARSE = b'GELM0001', b'GELM0002', b'GELM0003'
HEADER = struct.Struct('<8s8I')
LIMIT = 32 << 20


@dataclass(frozen=True)
class Capabilities:
    sparse: bool = True
    storage_block: int = LIMIT
    max_texture: int = 16384
    layers: int = 7


def require(value, message):
    if not value:
        raise ValueError(message)


def words(payload):
    items = array('I')
    items.frombytes(payload)
    require(items.itemsize == 4, 'uint32 required')
    if sys.byteorder != 'little':
        items.byteswap()
    return items


def little(items):
    if sys.byteorder != 'little':
        items = items[:]
        items.byteswap()
    return items.tobytes()


def needs_cells(tail, charts, allow):
    cell = False
    for axis, scale, x, y in struct.iter_unpack('<I3f', memoryview(tail)[:16*charts]):
        require(axis <= 2 or (allow and 4 <= axis <= 6), 'projection')
        require(scale > 0 and all(map(math.isfinite, (scale,x,y))), 'transform')
        cell |= axis >= 4
    return cell


def decode(data):
    """Split descriptor, index and unchanged transform + RGBA16F mip tail."""
    magic, w, h, mips, draws, tris, charts, scene, files = HEADER.unpack_from(data)
    require(magic in (WIDE, PAIRED, SPARSE), 'GELM version')
    require(0 < w <= 512 and 0 < h <= (640 if magic == SPARSE else 512)
            and w%4 == h%4 == 0 and mips == 3, 'dimensions')
    require(0 < tris <= 3*1024**2 and 0 < charts <= w*h and 0 < draws <= 65536
            and files <= 65536 and scene <= 8*1024**2, 'counts')
    require(magic != PAIRED or charts <= 65535, '16-bit overflow')
    pos = HEADER.size + scene
    for _ in range(files):
        size, = struct.unpack_from('<I', data, pos)
        require(0 < size <= 32768 and data[pos+4:pos+4+size].startswith(b'project://Assets/'), 'input')
        pos += 36 + size
    start = 0
    keys = set()
    for _ in range(draws):
        owner, node, mesh, primitive, offset, count = struct.unpack_from('<Q5I', data, pos)
        key = owner, node, mesh, primitive
        require(owner and key not in keys and offset == start and count, 'draw range')
        keys.add(key)
        start += count
        pos += 60
    end = len(data) - charts*16 - sum((w >> m)*(h >> m)*56 for m in range(3))
    require(start == tris and pos < end and (end-pos)%4 == 0, 'payload')
    table = words(data[pos:end])
    if magic == SPARSE:
        require(scene and files, 'sparse provenance')
        blocks = (tris+15)//16
        cur = 2*blocks
        require(cur <= len(table), 'truncated directory')
        ids = array('I', [0])*(tris*2)
        for block in range(blocks):
            mask, pointer = table[2*block:2*block+2]
            require(pointer == cur and not (mask >> min(32, 2*tris-32*block)), 'side pointer or tail')
            while mask:
                lane = (mask & -mask).bit_length()-1
                require(cur < len(table) and table[cur], 'empty occupied lane')
                ids[32*block+lane] = table[cur]
                mask &= mask-1
                cur += 1
        require(cur == len(table), 'noncanonical length')
    elif magic == PAIRED:
        require(len(table) == (tris|1) and (tris%2 or not table[-1]), 'paired padding')
        ids = array('I', (i for v in table[:tris] for i in (v & 65535, v >> 16)))
    else:
        require(len(table) == 2*tris, 'wide length')
        ids = table
    require(max(ids) <= charts, 'chart bounds')
    needs_cells(data[end:], charts, magic == SPARSE)
    return data[:pos], ids, data[end:]


def encode(prefix, ids, tail, budget, caps=Capabilities()):
    _, w, h, _, _, tris, charts, scene, files = HEADER.unpack_from(prefix)
    require(0 < budget <= LIMIT and caps.layers >= 7 and max(w,h) <= caps.max_texture, 'device or budget')
    require(len(ids) == 2*tris and max(ids) <= charts, 'chart range')
    blocks = (tris+15)//16
    costs = {}
    cells = needs_cells(tail, charts, prefix[:8] == SPARSE)
    if h <= 512 and not cells:
        costs[WIDE] = 8*tris
        if charts <= 65535:
            costs[PAIRED] = 4*(tris|1)
    if caps.sparse and scene and files:
        costs[SPARSE] = 8*blocks + 4*(len(ids)-ids.count(0))
    require(costs, 'unsupported layout')
    magic = min(costs, key=costs.get)
    require(costs[magic]+len(tail) <= budget and costs[magic]+16*charts <= caps.storage_block,
            'no supported representation fits')
    if magic == SPARSE:
        table = array('I', [0])*(2*blocks)
        for j in range(blocks):
            mask = 0
            table[2*j+1] = len(table)
            for lane, chart in enumerate(ids[32*j:32*j+32]):
                if chart:
                    table.append(chart)
                    mask |= 1 << lane
            table[2*j] = mask
    elif magic == PAIRED:
        table = array('I', (a | (b << 16) for a,b in zip(ids[::2],ids[1::2])))
        if tris%2 == 0:
            table.append(0)
    else:
        table = ids
    data = magic + prefix[8:] + little(table) + tail
    require(len(data) == len(prefix)+costs[magic]+len(tail), 'accounting')
    require(decode(data) == (data[:len(prefix)], ids, tail), 'index round trip')
    return data, {k.decode():v for k,v in costs.items()}


def reindex(path, expected, destination, budget, caps=Capabilities()):
    require(40 <= path.stat().st_size <= 48*1024**2, 'file size')
    data = path.read_bytes()
    require(hashlib.sha256(data).hexdigest() == expected, 'scene SHA-256')
    result, costs = encode(*decode(data), budget, caps)
    with destination.open('xb') as out:
        out.write(result)
    return hashlib.sha256(result).hexdigest(), costs


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('sha256')
    parser.add_argument('destination', type=Path)
    parser.add_argument('available_bytes', type=int)
    parser.add_argument('--dense-only', action='store_true')
    args = parser.parse_args()
    print(reindex(args.source, args.sha256, args.destination, args.available_bytes,
                  Capabilities(sparse=not args.dense_only)))
