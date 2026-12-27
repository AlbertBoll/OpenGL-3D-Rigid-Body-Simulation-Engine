"""Install the reviewed Day field in Showcase without baking or changing renderer policy.

The two container headers include project-relative dependencies. Check the original
authentication chain first. Rebind only URIs and hashes, then independently parse the
delivered files and compare the draw table and both payloads to the originals.
"""
import csv
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import struct
import sys

from verify import ROOT, W, PROJECT, SCENE, load, sha, assert_set

if not __debug__:
    raise RuntimeError('Showcase integration requires active integrity checks. Run Python without -O.')

SHOW = Path('C:/dev/GEngine-LocalProjects/GEngineShowcase')
WORK = W.parent / 'standard-day'
NAME = 'Sponza Day Cinematic'
FINAL = SHOW / 'Assets/Scenes/Showcase' / (NAME + '.gescene')
BASE = Path('Assets/Directional Lightmaps/Day Cinematic.gelm')
DEPTH = Path('Assets/Reflection Visibility/Day Cinematic.gerv')
PREFIX = 'project://'
HEADER = struct.Struct('<8s8I')
DRAW = struct.Struct('<Q5I32s')


def packed(value):
    return (json.dumps(value, ensure_ascii=True, allow_nan=False, separators=(',', ':')) + '\n').encode()


def digest(data):
    return hashlib.sha256(data).hexdigest()


def write(path, data):
    assert path.resolve() == path
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open('xb') as f:
        f.write(data)


def generation():
    installed = load(W / 'bind03/installed.json')
    package = W / installed['package'] / 'package.json'
    assert sha(package) == installed['record']
    result = load(package)
    assert sha(SCENE) == result['scene'] == installed['scene']
    assert sha(W / 'dgeo/meta.json') == result['geometry']
    assert sha(W / 'dgeo/input.gescene') == result['source']
    assert sha(W / result['layout'] / 'structure.json') == result['structure']
    assert load(W / result['layout'] / 'structure.json')['source'] == sha(W / 'dgeo/admitted.json')
    assert result['files'] == installed['files'] == load(W / 'postclose01.json')['lightmaps']
    for path in (BASE, BASE.with_suffix('.gehf'), DEPTH):
        assert sha(PROJECT / path) == result['files'][path.name]
    for name, pin in result['encoding'].items():
        folder = W / name
        assert sha(folder / 'encode.json') == pin
        spec = load(folder / 'encode.json')
        assert sha(folder / 'sh.bin') == spec['coefficients']
        if 'keep' in spec:
            assert sha(folder / 'keep.npy') == spec['keep']
        assert result['solutions'][spec['solve']] == spec['source']
    corrected = {}
    for name, pin in result['solutions'].items():
        folder = W / name
        assert sha(folder / 'result.json') == pin
        repair = load(folder / 'result.json')['supplement']
        assert sha(folder / 'averages.npz') == repair['averages']
        assert sha(W / repair['original'] / 'result.json') == repair['record']
        corrected[name] = repair['count']
    # The existing retirement audit verifies range continuity, timing hashes,
    # every retained FP32 block and the original combined stream digests.
    from closeout import plan
    plan()
    blocks = {}
    for source in load(W / 'cleanup.json')['duplicates']:
        solved = ROOT / source
        record = load(solved.parent / 'result.json')
        count = 0
        for segment in record['segments'].split('+'):
            with (W / segment / 'timing.csv').open() as stream:
                count += sum(1 for row in csv.DictReader(stream))
        blocks[solved.parent.name] = count
    assert sum(blocks.values()) == 1783
    return dict(record=installed['record'], blocks=blocks, corrections=corrected)


def uri(path):
    return PREFIX + path.as_posix()


def relocate(value, locations):
    if isinstance(value, dict):
        return {k: relocate(v, locations) for k, v in value.items()}
    if isinstance(value, list):
        return [relocate(v, locations) for v in value]
    if isinstance(value, str) and value.startswith(PREFIX):
        return locations[value]
    return value


def dependencies(before):
    pins = load(W / 'dgeo/admitted.json')['inputs']
    links = load(W / 'scene02/links.json')
    assert len(pins) == 785 and len(links) == 182
    locations = {}
    reused = set()
    for key, pin in pins.items():
        assert key.startswith('project://Assets/')
        path = Path(key[len(PREFIX):])
        src = PROJECT / path
        assert src.resolve() == src and sha(src) == pin
        if key in links:
            assert pin == links[key]['sha256'] and src.samefile(links[key]['path'])
        # Directly reference original immutable Showcase images, including
        # their actual subdirectory, without a second file or directory entry.
        if path.suffix == '.png' and Path(links[key]['path']).is_relative_to(SHOW):
            dest = Path(links[key]['path']).relative_to(SHOW)
            assert before[dest.as_posix()] == pin and (SHOW / dest).samefile(src)
            reused.add(key)
        else:
            dest = Path(*path.parts[:2], NAME, *path.parts[2:])
        locations[key] = uri(dest)
    assert len(reused) == 72 and len(set(locations.values())) == len(pins)
    reverse = {v: k for k, v in locations.items()}
    files, shared, current, direct = {}, {}, {}, {}
    for key, path in locations.items():
        src = PROJECT / key[len(PREFIX):]
        dest = Path(path[len(PREFIX):])
        if key in reused:
            direct[dest] = src
            current[path] = pins[key]
        elif src.suffix in ('.bin', '.png', '.hdr'):
            shared[dest] = src
            current[path] = pins[key]
        else:
            assert src.suffix in ('.gemodel', '.getexture', '.gematerial', '.geenvironment', '.gltf')
            data = src.read_bytes()
            if src.suffix != '.gltf':
                updated = relocate(json.loads(data), locations)
                assert relocate(updated, reverse) == json.loads(data)
                data = packed(updated)
            files[dest] = data
            current[path] = digest(data)
    # An environment preview is a disposable, writable Editor product.
    preview, = (PROJECT / 'Assets/Environments').glob('Preview-*.bmp')
    files[Path('Assets/Environments') / NAME / preview.name] = preview.read_bytes()
    shared[DEPTH] = PROJECT / DEPTH
    return locations, files, shared, current, direct


def read_table(stream, source, pins, meta):
    header = HEADER.unpack(stream.read(HEADER.size))
    magic, _, _, _, draws, triangles, _, size, count = header
    assert magic == b'GELM0005' and draws == len(meta['rows']) == 415
    assert triangles == meta['mapped'] == 5323634 and count == len(pins) == 785
    assert size == len(source) and stream.read(size) == source
    for key, pin in sorted(pins.items()):
        n, = struct.unpack('<I', stream.read(4))
        assert stream.read(n).decode() == key and stream.read(32).hex() == pin
    start = stream.tell()
    first, seen = 0, set()
    for r in meta['rows']:
        values = DRAW.unpack(stream.read(DRAW.size))
        assert values == (int(r['owner'], 16), r['node'], r['mesh'], r['primitive'],
                          first, r['count'], bytes.fromhex(r['shape']))
        assert r['first'] == first and values[:4] not in seen
        seen.add(values[:4])
        first += r['count']
    assert first == triangles
    stream.seek(start)
    return header


def rebind(folder, source, pins, meta):
    # Never edit a reviewed container in place. Copy the authenticated bytes
    # after the dependency table verbatim, including every geometry signature.
    with (PROJECT / BASE).open('rb') as old, (folder / BASE.name).open('xb') as new:
        header = read_table(old, (W / 'dgeo/input.gescene').read_bytes(),
                            load(W / 'dgeo/admitted.json')['inputs'], meta)
        new.write(HEADER.pack(*header[:-2], len(source), len(pins)))
        new.write(source)
        for key, pin in sorted(pins.items()):
            name = key.encode()
            new.write(struct.pack('<I', len(name)) + name + bytes.fromhex(pin))
        shutil.copyfileobj(old, new, 2 << 20)
    base = sha(folder / BASE.name)
    hf = BASE.with_suffix('.gehf')
    with (PROJECT / hf).open('rb') as old, (folder / hf.name).open('xb') as new:
        assert old.read(8) == b'GEHF0001' and old.read(32).hex() == sha(PROJECT / BASE)
        head = b'GEHF0001' + bytes.fromhex(base)
        new.write(head)
        h = hashlib.sha256(head)
        remaining = (PROJECT / hf).stat().st_size - 72
        while remaining:
            data = old.read(min(remaining, 2 << 20))
            assert data
            new.write(data)
            h.update(data)
            remaining -= len(data)
        assert old.read().hex() == load(SCENE)['view']['lightingSha256']
        new.write(h.digest())
    return base, h.hexdigest()


def verify_field(source, pins, meta, scene):
    view = scene['view']
    assert view['directionalLightmap'] == dict(uri=uri(BASE), sha256=sha(SHOW / BASE))
    assert view['reflectionVisibility'] == dict(uri=uri(DEPTH), sha256=sha(SHOW / DEPTH))
    with (SHOW / DEPTH).open('rb') as f:
        assert f.read(16) == struct.pack('<8sII', b'GERV0002', 1024, 14)
        f.seek(56)
        assert f.read(32).hex() == meta['key']
    payload = {}
    for path in (BASE, BASE.with_suffix('.gehf')):
        with (PROJECT / path).open('rb') as a, (SHOW / path).open('rb') as b:
            if path == BASE:
                read_table(a, (W / 'dgeo/input.gescene').read_bytes(), load(W / 'dgeo/admitted.json')['inputs'], meta)
                read_table(b, source, pins, meta)
                trailer = 0
            else:
                old, new = a.read(40), b.read(40)
                assert old == b'GEHF0001' + bytes.fromhex(sha(PROJECT / BASE))
                assert new == b'GEHF0001' + bytes.fromhex(view['directionalLightmap']['sha256'])
                h0, h1 = hashlib.sha256(old), hashlib.sha256(new)
                trailer = 32
            count = (PROJECT / path).stat().st_size - a.tell() - trailer
            assert count == (SHOW / path).stat().st_size - b.tell() - trailer
            h = hashlib.sha256()
            while count:
                data = a.read(min(count, 2 << 20))
                assert data and b.read(len(data)) == data
                h.update(data)
                if trailer:
                    h0.update(data)
                    h1.update(data)
                count -= len(data)
            if trailer:
                assert a.read() == h0.digest() and b.read() == h1.digest()
                assert h1.hexdigest() == view['lightingSha256']
            payload[path.suffix] = h.hexdigest()
    return payload


def check_draws(scene, pins, meta):
    def asset(ref):
        path = ref['uri']
        assert path in pins
        data = load(SHOW / path[len(PREFIX):])
        assert data['id'] == ref['id']
        return data
    slot = 0
    material_ids = set()
    for e in scene['entities']:
        if 'modelInstance' not in e:
            continue
        model = asset(e['modelInstance']['model'])
        assert not e['modelInstance']['overrides'] and not e['modelInstance']['nodeEdits']
        for b in model['defaultBindings']:
            row = meta['rows'][slot]
            assert row['owner'] == e['id'] and all(row[k] == b[k] for k in ('node', 'mesh', 'primitive'))
            material = asset(b)
            assert material['name'] == row['material'].replace(' | ', ' - ')
            if b['id'] not in material_ids:
                assert 'surfaceResponse' in material
                for binding in material['bindings'].values():
                    assert asset(binding)['source'] in pins
                material_ids.add(b['id'])
            slot += 1
    assert slot == 415 and len(material_ids) == 32


def run(mode):
    assert mode in ('check', 'install', 'verify')
    assert Path.cwd() == ROOT and SHOW.resolve(strict=True) == SHOW
    assert shutil.disk_usage(SHOW).free > 40 << 30
    before = load(WORK / 'showcase-before.json')
    info = generation()
    locations, files, shared, pins, direct = dependencies(before)
    for path, src in direct.items():
        # The reviewed project already shares these immutable originals with
        # Showcase. No editable file or third owner may share their identity.
        assert path.suffix == '.png' and (SHOW / path).resolve() == SHOW / path
        assert src.samefile(SHOW / path) and src.stat().st_nlink == 2
    meta = load(W / 'dgeo/meta.json')
    source = packed(relocate(load(W / 'dgeo/input.gescene'), locations))
    bound = load(SCENE)
    view = bound.pop('view')
    scene = relocate(bound, locations)
    scene['view'] = view
    assert scene['entities'] == json.loads(source)['entities']
    hf = BASE.with_suffix('.gehf')
    outputs = [*files, *shared, BASE, hf, FINAL.relative_to(SHOW)]
    assert all(path.as_posix() not in before and (SHOW / path).resolve() == SHOW / path for path in outputs)
    if mode != 'verify':
        assert all(not (SHOW / path).exists() for path in outputs)
        print('Authenticated generation and checked destinations', info, flush=True)
        if mode == 'check':
            return
        import psutil
        assert mode == 'install' and not any(p.name().lower().startswith('gengineeditor') for p in psutil.process_iter())
        for path, src in shared.items():
            # The NTFS read-only flag protects all names of a file. Restrict
            # this to the known frozen media owners, never editable files.
            aliases = 1
            if path == DEPTH:
                assert src.samefile(W / 'reflection/depth.gerv')
                aliases += 1
            elif src.name == 'original.bin' or src.suffix == '.png':
                aliases += 1  # validated against scene02/links.json above
            assert src.stat().st_nlink == aliases, src
        folder = WORK / 'binding'
        folder.mkdir()
        base, body = rebind(folder, source, pins, meta)
        for path in direct:
            os.chmod(SHOW / path, stat.S_IREAD)
        # All writable descriptors get new file identities. Only authenticated
        # immutable streams receive a shared, NTFS read-only directory entry.
        for path, src in shared.items():
            assert src.suffix in ('.hdr', '.bin', '.png', '.gerv')
            dest = SHOW / path
            dest.parent.mkdir(exist_ok=True, parents=True)
            os.link(src, dest)
            os.chmod(dest, stat.S_IREAD)
        for path, data in files.items():
            write(SHOW / path, data)
        for path in (BASE, hf):
            (SHOW / path).parent.mkdir(exist_ok=True, parents=True)
            (folder / path.name).rename(SHOW / path)
    else:
        base = sha(SHOW / BASE)
        with (SHOW / hf).open('rb') as f:
            f.seek(-32, 2)
            body = f.read().hex()
    scene['view']['directionalLightmap']['sha256'] = base
    scene['view']['lightingSha256'] = body
    for path, src in (shared | direct).items():
        dest = SHOW / path
        assert dest.samefile(src) and dest.stat().st_file_attributes & stat.FILE_ATTRIBUTE_READONLY, dest
    for path, data in files.items():
        assert (SHOW / path).stat().st_nlink == 1 and (SHOW / path).read_bytes() == data, path
    assert_set({k[len(PREFIX):]: v for k, v in pins.items()}, SHOW)
    info['payload'] = verify_field(source, pins, meta, scene)
    check_draws(scene, pins, meta)
    assert load(SHOW / 'GEngine Showcase.geproject.editor.json')['startupSandbox']
    if mode == 'install':
        write(FINAL, packed(scene))  # Expose the scene only after the provider checks.
    assert FINAL.stat().st_nlink == 1 and load(FINAL) == scene
    info.update(shared=len(shared), direct=len(direct), sharedBytes=sum(p.stat().st_size for p in shared.values()),
                pins=pins, locations=locations, gervKey=meta['key'], body=body,
                files={k.as_posix(): sha(SHOW / k) for k in outputs})
    if mode == 'install':
        write(WORK / 'binding.json', json.dumps(info, indent=2).encode())
    else:
        assert info == load(WORK / 'binding.json')
    print('Verified', len(pins), 'dependencies, 415 draws, 32 materials, 1783 blocks', info['payload'], flush=True)


if __name__ == '__main__':
    run(sys.argv[1])
