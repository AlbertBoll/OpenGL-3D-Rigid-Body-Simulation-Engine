"""Freeze the complete static domain and the explicit source ledger."""
from pathlib import Path

import numpy as np
from PIL import Image

from geometry import Project
from records import check_files, member_hashes, read, require, room, sha, write, GIB
from sources import owners, sources, write_packet

FILES = ['triangles.bin', 'scene.bin', 'planes.bin', 'inventory.json']


def decode(path, channels, stream):
    with path.open('rb') as f:
        header = f.read(26)
    require(header[:8] == b'\x89PNG\r\n\x1a\n' and header[24] == 8, f'Expected 8-bit PNG: {path}')
    with Image.open(path) as image:
        w, h = image.size
        room(Path(stream.name).parent, w*h*len(channels) + GIB)
        descriptor = [stream.tell(), w, h, len(channels)]
        pixels = image.convert('RGBA')
        # Keep sRGB bytes and the full requested scalar/alpha channel. File-backed,
        # so the acceleration structure and all decoded pages need not be private RAM.
        for y in range(0, h, 128):
            block = np.asarray(pixels.crop((0, y, w, min(y+128, h))))
            np.ascontiguousarray(block[:, :, ['RGBA'.index(c) for c in channels]]).tofile(stream)
        return descriptor


def materials(pr, policy, path):
    used, records, cache = set(), [], {}
    with path.open('xb') as stream:
        for uri, asset in pr.materials.items():
            m = {'baseColor': [1]*4, 'bindings': {}, 'emissive': [0]*3, 'metallic': 0, **asset}
            kind = m['kind']
            require(kind in ('Standard', 'Masked', 'Transparent') and m.get('mapping', 'UV') == 'UV',
                    f'Unsupported material: {uri}')
            require(0 <= m.get('metallic', 0) <= 1 and 0 <= m.get('opacity', 1) <= 1 and
                    0 <= m.get('alphaCutoff', .5) <= 1 and
                    all(0 <= v <= 1 for v in m['baseColor']+m.get('dielectricReflectance', [])) and
                    all(0 <= v <= 64 for v in m['emissive']) and
                    all(.001 <= v <= 1024 for v in m.get('uvTiling', [])), f'Invalid material: {uri}')
            bindings = m.get('bindings', {})
            if kind == 'Transparent':
                require(policy['transparent'].get(m['id']) == 'zero-diffuse-over'
                        and m.get('metallic') == 1 and 'Metallic' not in bindings
                        and not any(m.get('emissive', [])), f'No exact diffuse overlay policy: {uri}')
                used.add(m['id'])
            for ref in bindings.values():
                pr.path(pr.asset(ref)['source'])  # bind normal, roughness, AO as well
            textures = []
            for role in ('BaseColor', 'Metallic', 'Emissive'):
                if role not in bindings:
                    textures.append([0]*4)
                    continue
                ref = bindings[role]
                tex = pr.asset(ref)
                source = pr.path(tex['source'])
                sampler = ref.get('sampler', tex.get('sampler', {}))
                require(all(sampler.get(k, 'Repeat') == 'Repeat' for k in ('wrapU', 'wrapV')) and
                        all(sampler.get(k, 'Linear') == 'Linear' for k in ('minFilter', 'magFilter')),
                        f'Unsupported texture sampler: {uri} {role}')
                require(tex.get('orientation', 'TopLeft') == 'TopLeft' and
                        tex['colorSpace'].upper() == ('LINEAR' if role == 'Metallic' else 'SRGB'), source)
                if role == 'Metallic':
                    channels = ref['channel']
                    require(len(channels) == 1 and channels in 'RGBA', ref)
                else:
                    require(ref['channel'] == ('RGBA' if role == 'BaseColor' else 'RGB'), ref)
                    channels = 'RGBA' if role == 'BaseColor' and kind != 'Standard' else 'RGB'
                key = (source, channels)
                if key not in cache:
                    cache[key] = decode(source, channels, stream)
                textures.append(cache[key])
            records.append(dict(m, uri=uri, planes=textures))
    require(used == set(policy['transparent']), 'Stale overlay policy')
    return records


def geometry(pr, rows, path):
    total = sum(r['count'] for r in rows)
    require(0 < total < (1 << 31) and total*3 <= 0xffffffff, 'Flat triangle index overflow')
    room(path.parent, total*96 + GIB)
    sides, start, receivers = 0, 0, 0
    bounds = []
    with path.open('xb') as f:
        for row in rows:
            tri = pr.triangles(row)
            p = tri[:, :, :3].astype(float)
            bounds.extend([p.min((0, 1)), p.max((0, 1))])
            twice = np.linalg.norm(np.cross(p[:, 1]-p[:, 0], p[:, 2]-p[:, 0]), axis=1)
            edges = np.linalg.norm(p-np.roll(p, 1, 1), axis=2).max(1)
            row.update(first=start, mat=list(pr.materials).index(row['material']),
                       area=float(twice.sum()*.5), largest=int(twice.argmax()),
                       zero=np.flatnonzero(twice == 0).tolist(),
                       thin=int((twice < np.maximum(edges, 1.e-30)*1.e-7).sum()))
            if row['kind'] != 'Transparent':
                row.update(firstSide=sides, sides=row['count']*(1+row['two']))
                sides += row['sides']
                receivers += row['count']
            tri.tofile(f)
            start += row['count']
    require(0 < sides < (1 << 31), 'Oriented side address overflow')
    return dict(faces=total, receivers=receivers, sides=sides, overlays=total-receivers,
                bounds=[np.min(bounds, axis=0).tolist(), np.max(bounds, axis=0).tolist()],
                area=sum(r['area']*(1+r['two']) for r in rows if 'firstSide' in r),
                degenerate=sum(len(r['zero']) for r in rows if 'firstSide' in r),
                thin=sum(r['thin'] for r in rows if 'firstSide' in r))


def export(descriptor, ownership, folder):
    require(room(folder.parent) >= 32*GIB, '32 GiB entry requirement')
    folder.mkdir()
    policy = read(ownership)
    project = Project(descriptor, policy)
    lights, sky = sources(project, policy)
    # The surface index is contiguous. The retained ordinal also recovers
    # the original order of every overlay and every repeated instance.
    rows = sorted(project.draws(), key=lambda r: r['kind'] == 'Transparent')
    stats = geometry(project, rows, folder/'triangles.bin')
    mesh = np.memmap(folder/'triangles.bin', '<f4', 'r').reshape(-1, 3, 8)
    roles, apertures, ranges = owners(rows, project, policy, lights, mesh)
    print('Geometry', stats, 'emitters', len(apertures), flush=True)
    materials_in = materials(project, policy, folder/'planes.bin')
    write_packet(folder/'scene.bin', rows, materials_in, lights, sky, apertures, ranges, stats['sides'])
    stats.update(instances=project.instances, draws=len(rows), materials=len(materials_in),
                 uniquePrimitives=len({(r['model'], *r['slot'][2:]) for r in rows}),
                 overrides=project.overrides, models=len({r['model'] for r in rows}))
    write(folder/'inventory.json', dict(version=1, scene=policy['scene'], inputs=project.inputs,
          policy=policy, materials=materials_in, draws=rows, stats=stats, excluded=project.excluded,
          lights=lights, environment=sky, regions=roles, apertures=apertures))
    check_files(project.root, project.inputs)
    require(read(ownership) == policy, 'Policy changed during export')
    write(folder/'source.json', dict(version=1, project=str(descriptor), policy=str(ownership),
          policySha=sha(ownership), files=member_hashes(folder, FILES), importer=importer()))
    print('Bound', len(project.inputs), 'project inputs', sha(folder/'source.json'), flush=True)


def importer():
    return member_hashes(Path(__file__).parent, ['records.py', 'export.py', 'geometry.py', 'sources.py'])


def verify(folder):
    rec = read(folder/'source.json')
    require(rec['version'] == 1 and set(rec['files']) == set(FILES) and rec['importer'] == importer()
            and sha(Path(rec['policy'])) == rec['policySha'], 'Stale importer or policy')
    check_files(folder, rec['files'])
    data = read(folder/'inventory.json')
    check_files(Path(rec['project']).parent, data['inputs'])
    return data


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('project', type=Path)
    parser.add_argument('ownership', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    export(args.project.resolve(strict=True), args.ownership.resolve(strict=True), args.output.resolve())
