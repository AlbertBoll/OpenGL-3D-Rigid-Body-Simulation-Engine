"""Static project import. Keep the ProjectModelInstance owner and slot, even for shared meshes."""
from functools import lru_cache
import hashlib
import json
import struct

import numpy as np
from scipy.spatial.transform import Rotation

from records import read, require, sha

ALL = 0xffffffff


def transform(t):
    m = np.eye(4)
    m[:3, :3] = Rotation.from_quat(t['rotationXYZW']).as_matrix() @ np.diag(t['scale'])
    m[:3, 3] = t['position']
    require(np.isfinite(m).all() and np.linalg.det(m[:3, :3]) != 0, 'Invalid instance transform')
    return m


def slot(row):
    return row['node'], row['mesh'], row['primitive']


def bindings(model, instance):
    default = {slot(b): b for b in model.get('defaultBindings', [])}
    edits = {slot(b): b['material'] for b in instance.get('overrides', [])}
    nodes = {e['node']: transform(e['transform']) for e in instance.get('nodeEdits', [])}
    require(len(default) == len(model.get('defaultBindings', [])) and
            len(edits) == len(instance.get('overrides', [])) and
            len(nodes) == len(instance.get('nodeEdits', [])), 'Conflicting instance keys')
    matrices = []
    for i, node in enumerate(model['nodes']):
        local = nodes.pop(i, np.array(node['localMatrix']).reshape(4, 4, order='F'))
        world = local if node['parent'] is None else matrices[node['parent']] @ local
        matrices.append(world)
        for j in node['meshes']:
            for k, part in enumerate(model['meshes'][j]['primitives']):
                key = i, j, k
                imported = default.pop(key, model['materials'][part['slot']])
                yield key, edits.pop(key, imported), world, part
    require(not (edits or default or nodes), 'Missing primitive or node in model')


class Project:
    def __init__(self, descriptor, policy):
        self.root = descriptor.resolve(strict=True).parent
        self.inputs = {}
        self.materials = {}
        self.instances = 0
        self.overrides = 0
        self.excluded = []
        require(read(self.bind(descriptor))['format'] == 'GEngineProject', 'Expected project')
        scene = self.bind(self.root / policy['scene'])
        require(self.inputs[policy['scene']] == policy['sceneSha256'], 'Ownership needs review for this scene')
        self.scene = read(scene)
        self.entities = {e['id']: e for e in self.scene['entities']}
        require(self.scene['format'] == 'GEngineScene' and len(self.entities) == len(self.scene['entities']),
                'Invalid scene or duplicate entity')
        self.visible = self.scene['view'].get('visibleLayers', ALL)

    def bind(self, path):
        name = path.relative_to(self.root).as_posix()
        require(path.resolve(strict=True) == path, f'Non-canonical dependency: {path}')
        if name not in self.inputs:
            self.inputs[name] = sha(path)
        return path

    def path(self, uri):
        require(uri.startswith('project://Assets/'), uri)
        return self.bind(self.root / uri[10:])

    @lru_cache(None)
    def document(self, uri):
        return read(self.path(uri))

    def asset(self, ref):
        data = self.document(ref['uri'])
        require(data['id'] == ref['id'], f'Asset ID mismatch: {ref}')
        return data

    @lru_cache(None)
    def matrix(self, key):
        e = self.entities[key]
        require(e.get('body', {}).get('motion', 'Static') == 'Static' and
                not any(k in e for k in ['skinnedMesh', 'animation']), f'Nonstatic input: {key}')
        m = transform(e['transform'])
        return self.matrix(e['parent']) @ m if e.get('parent') else m

    def layers(self, entity):
        vis = entity.get('visibility', {})
        return vis.get('layers', ALL) if vis.get('enabled', True) else 0

    @lru_cache(maxsize=3)
    def mesh(self, uri):
        model = self.document(uri)
        src = self.bind(self.path(uri).parent / 'Source' / model['primary'])
        raw = src.read_bytes()
        if src.suffix.lower() == '.glb':
            magic, version, size, n, kind = struct.unpack_from('<4s4I', raw)
            require((magic, version, size, kind) == (b'glTF', 2, len(raw), 0x4e4f534a)
                    and struct.unpack_from('<I4s', raw, 20+n) == (len(raw)-28-n, b'BIN\0'), src)
            data = json.loads(raw[20:20+n])
            buffers = [memoryview(raw)[28+n:]]
        elif src.suffix.lower() == '.gltf':
            data = read(src)
            buffers = [self.bind(src.parent / b['uri']).read_bytes() for b in data['buffers']]
        else:
            raise ValueError(f'Unsupported model source: {src}')
        require(not data.get('animations') and not data.get('skins') and
                len(buffers) == len(data['buffers']) and len(data['meshes']) == len(model['meshes']),
                f'Unsupported geometry: {src}')
        for mesh, entry in zip(data['meshes'], model['meshes']):
            require(len(mesh['primitives']) == len(entry['primitives']), 'Primitive count mismatch')

        def array(i, width, floating=True):
            a = data['accessors'][i]
            dtype = np.dtype({5126: '<f4', 5125: '<u4', 5123: '<u2', 5121: 'u1'}[a['componentType']])
            view = data['bufferViews'][a['bufferView']]
            buf = buffers[view['buffer']]
            offset = a.get('byteOffset', 0)
            start = view.get('byteOffset', 0)
            n = width * dtype.itemsize
            stride = view.get('byteStride', n)
            require('sparse' not in a and not a.get('normalized') and (dtype.kind == 'f') == floating
                    and a['type'] == ('SCALAR' if width == 1 else f'VEC{width}')
                    and stride >= n and a['count'] > 0 and min(offset, start) >= 0
                    and offset+(a['count']-1)*stride+n <= view['byteLength'] <= len(buf)-start,
                    f'Unsupported or invalid accessor: {src}')
            return np.ndarray((a['count'], width), dtype=dtype, buffer=buf, offset=start+offset,
                              strides=(stride, dtype.itemsize))
        return data, array

    def draws(self):
        keys = set()
        for e in self.entities.values():
            require('meshRenderer' not in e and 'installedVisual' not in e,
                    'Cannot omit standalone mesh or installed visual')
            if 'modelInstance' not in e:
                continue
            layers = self.layers(e)
            if not layers & self.visible:
                self.excluded.append(e['id'])
                continue
            instance = e['modelInstance']
            ref = instance['model']
            model = self.asset(ref)
            self.instances += 1
            self.overrides += len(instance.get('overrides', []))
            for key, material, node, part in bindings(model, instance):
                uid = e['id'], *key
                require(uid not in keys, 'Ambiguous repeated mesh within a node')
                keys.add(uid)
                mat = self.asset(material)
                self.materials.setdefault(material['uri'], mat)
                matrix = self.matrix(e['id']) @ node
                det = np.linalg.det(matrix[:3, :3])
                require(np.isfinite(matrix).all() and det != 0 and part['indexCount'] % 3 == 0,
                        f'Invalid draw: {uid}')
                yield dict(slot=list(uid), model=ref['uri'], material=material['uri'],
                           count=part['indexCount']//3, matrix=matrix.tolist(),
                           mirrored=bool(det < 0), layers=layers, cast=True, receive=True,
                           kind=mat['kind'], two=mat.get('doubleSided', False), order=len(keys)-1)

    def triangles(self, row):
        data, array = self.mesh(row['model'])
        _, _, j, k = row['slot']
        prim = data['meshes'][j]['primitives'][k]
        require(prim.get('mode', 4) == 4 and not prim.get('targets'), 'Expected static triangles')
        a = prim['attributes']
        vertices = array(a['POSITION'], 3)
        ix = (array(prim['indices'], 1, False).ravel() if 'indices' in prim
              else np.arange(len(vertices)))
        require(ix.size == 3*row['count'] and ix.size and ix.max() < len(vertices), 'Bad index stream')
        if row['mirrored']:
            ix = ix.reshape(-1, 3)[:, [0, 2, 1]].ravel()
        local = vertices[ix]
        local[local == 0] = 0
        row['positionSha256'] = hashlib.sha256(local.tobytes()).hexdigest()
        m = np.array(row['matrix'])
        tri = np.empty((len(ix), 8), '<f')
        tri[:, :3] = local @ m[:3, :3].T + m[:3, 3]
        if 'NORMAL' in a:
            normal = array(a['NORMAL'], 3)[ix] @ np.linalg.inv(m[:3, :3])
            tri[:, 3:6] = normal / np.maximum(1.e-25, np.linalg.norm(normal, axis=1, keepdims=True))
        else:
            positions = tri[:, :3].reshape(-1, 3, 3).astype(float)
            n = np.cross(positions[:, 1]-positions[:, 0], positions[:, 2]-positions[:, 0])
            tri[:, 3:6] = np.repeat(n / np.maximum(1.e-25, np.linalg.norm(n, axis=1, keepdims=True)), 3, 0)
        if 'TEXCOORD_0' in a:
            # glTF and the unflipped TopLeft images both count v from the top.
            tri[:, 6:] = array(a['TEXCOORD_0'], 2)[ix]
        else:
            require(not self.materials[row['material']].get('bindings'), 'Missing texture coordinates')
            tri[:, 6:] = 0
        require(np.isfinite(tri).all(), 'Nonfinite geometry')
        return tri.reshape(-1, 3, 8)
