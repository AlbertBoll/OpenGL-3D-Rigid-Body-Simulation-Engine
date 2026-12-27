"""One enumerated owner per emissive triangle. Proximity is evidence, never a classifier."""
import math
import struct
from collections import defaultdict

import numpy as np

from geometry import ALL
from records import require


def packet(light, pose, layers):
    kind = ['Directional', 'Point', 'Spot'].index(light['kind'])
    axis = -pose[:3, 2]
    axis = axis / np.linalg.norm(axis)
    color = np.array(light.get('color', [1]*3), '<f')
    power = np.float32(light.get('intensity', 1))
    curve = light.get('attenuation', {})
    distance = ['Current', 'Smooth', 'Linear', 'Quadratic'].index(curve.get('distance', 'Current'))
    angular = ['Current', 'Linear', 'Quadratic'].index(curve.get('angular', 'Current'))
    fade = np.float32(curve.get('fadeStartFraction', .5))
    outer = math.radians(light['outerDegrees']) if 'outerDegrees' in light else .6
    inner = math.radians(light['innerDegrees']) if 'innerDegrees' in light else .4
    radius = light.get('range', 10)
    require(0 <= fade < 1 and 0 < radius <= np.finfo('f').max and 0 <= inner <= outer < math.pi and
            color.shape == (3,) and power >= 0 and min(color) >= 0 and
            np.isfinite(color*power).all() and np.isfinite(axis).all(), 'Invalid light')
    return dict(kind=kind, layers=layers, shadows=light.get('castShadows', False),
                distance=distance, angular=angular, fade=float(fade), position=pose[:3, 3].tolist(),
                axis=axis.tolist(), radiance=(color*power).tolist(), radius=radius,
                outer=float(np.cos(np.float32(outer))), inner=float(np.cos(np.float32(inner))))


def pack_light(p):
    return struct.pack('<5I13f', p['kind'], p['layers'], p['shadows'], p['distance'], p['angular'],
                       p['fade'], *p['position'], p['radius'], *p['axis'], p['outer'],
                       *p['radiance'], p['inner'])


def sources(project, policy):
    require(policy['version'] == 1 and policy['analytic'] == 'live-direct', 'Unknown ownership contract')
    lights, env = {}, None
    view = project.scene['view']
    for e in project.entities.values():
        layers = project.layers(e)
        if 'light' in e:
            t = project.matrix(e['id'])
            light = e['light']
            p = packet(light, t, layers)
            active = bool(layers & project.visible and light.get('enabled', True) and max(p['radiance']) > 0)
            lights[e['id']] = dict(authored=light, transform=t.tolist(), packet=p, active=active)
        if 'environment' in e and layers & project.visible:
            require(env is None, 'Ambiguous environment')
            asset = project.asset(e['environment'])
            require(asset['type'] == 'RadiancePanorama' and asset['colorSpace'] == 'Linear' and
                    asset['orientation'] == 'YUpLatLong', 'Expected Y-up linear HDR panorama')
            path = project.path(asset['source'])
            require(project.inputs[path.relative_to(project.root).as_posix()] == asset['revision'],
                    'Stale environment')
            env = dict(id=asset['id'], owner=e['id'], layers=layers, path=str(path),
                       ibl=view.get('iblIntensity', 1) if view.get('iblEnabled', False) else 0,
                       display=view.get('skyIntensity', 1), visible=view.get('skyVisible', True),
                       yaw=view.get('skyRotationDegrees', 0))
            require(min(env['ibl'], env['display']) >= 0, 'Negative sky power')
    require((env and env['id']) == policy['environment'] and (env or not view.get('iblEnabled', False)),
            'Missing or changed environment ownership')
    return lights, env


def owners(rows, project, policy, lights, geometry):
    # A slot can contain many disconnected fixtures. Split explicitly by
    # local triangle ranges, then union arbitrary ranges by named aperture.
    by_slot = defaultdict(list)
    for entry in policy['emission']:
        modes = {'proxy', 'independent', 'visibleOnly'} & entry.keys()
        require(len(modes) == 1 and set(entry) <= modes | {'slot', 'ranges'}, f'Owner conflict: {entry}')
        by_slot[tuple(entry['slot'])].append(entry)
    roles, apertures, assignments = [], {}, []
    for row in rows:
        material = project.materials[row['material']]
        if not any(material.get('emissive', [])):
            continue
        key = tuple(row['slot'])
        entries = by_slot.pop(key, [])
        used = np.zeros(row['count'], dtype=bool)
        for entry in entries:
            ranges = entry.get('ranges', [[0, row['count']]])
            require(bool(ranges), f'Empty emission region {key}')
            bounds = []
            for start, count in ranges:
                require(start >= 0 and count > 0 and start+count <= len(used)
                        and not used[start:start+count].any(), f'Overlapping or invalid ownership: {key}')
                used[start:start+count] = True
                first = row['first']+start
                positions = geometry[first:first+count, :, :3]
                bounds.extend([positions.min((0, 1)), positions.max((0, 1))])
            lo, hi = np.min(bounds, axis=0), np.max(bounds, axis=0)
            center = (lo.astype(float)+hi)/2
            role = dict(entry, center=center.tolist(), extent=(hi-lo).tolist(), material=material['id'])
            if 'proxy' in entry:
                match = lights[entry['proxy']]
                source = match['packet']
                require(match['active'] and source['layers'] & row['layers'] and source['kind'] in (1, 2),
                        f'Inactive, disjoint or nonlocal proxy: {key}')
                role['separation'] = float(np.linalg.norm(center-source['position']))
            elif 'visibleOnly' in entry:
                require(bool(entry['visibleOnly'].strip()), 'Visible-only assignment needs justification')
            else:
                name = entry['independent']
                require(name and name not in lights, 'Duplicate source ID')
                aperture = apertures.setdefault(name, dict(id=name, layers=row['layers'], ranges=[]))
                require(aperture['layers'] == row['layers'], 'Mixed aperture layers')
                aperture['ranges'].extend([[row['first']+i, n] for i, n in ranges])
            roles.append(role)
        require(used.all(), f'Missing emission ownership: {key}')
    require(not by_slot, f'Unknown or non-emitting slots: {list(by_slot)}')
    # A fixture can have several skins. An active analytic light must be
    # accounted for exactly once as either a fixture owner or standalone.
    # Reassigning its last skin to a mesh source leaves an orphaned proxy
    # and is rejected unless the proxy itself is removed or disabled.
    paired = {r['proxy'] for r in roles if 'proxy' in r}
    standalone = set(policy['standalone'])
    active = {key for key, value in lights.items() if value['active']}
    require(len(standalone) == len(policy['standalone']) and paired.isdisjoint(standalone)
            and paired | standalone == active, 'Unclassified or multiply owned analytic source')
    for index, region in enumerate(apertures.values()):
        pieces = [geometry[i:i+n, :, :3] for i, n in region['ranges']]
        lo = np.min([p.min((0, 1)) for p in pieces], axis=0)
        hi = np.max([p.max((0, 1)) for p in pieces], axis=0)
        center = (lo.astype(float)*.5+hi*.5).astype('<f')
        # A conservative sphere, including curved, two-sided and multi-material skins.
        radius = max(np.linalg.norm(p.astype(float)-center, axis=2).max() for p in pieces)*1.0001
        require(np.isfinite(radius) and radius > 0, 'Invalid finite source')
        region.update(center=center.tolist(), radius=float(radius))
        assignments.extend((first, count, index) for first, count in region['ranges'])
    return roles, list(apertures.values()), assignments


def write_packet(path, rows, mats, sources, env, lamps, ranges, sides):
    active = [v['packet'] for v in sources.values() if v['active']]
    hdr = env['path'].encode('utf8') if env and env['ibl'] else b''
    with path.open('xb') as f:
        f.write(struct.pack('<8s8I2f', b'HFSC0002', len(rows), len(mats), len(active), len(lamps),
                            len(ranges), sides, len(hdr), env['layers'] if env else ALL,
                            env['ibl'] if env else 0, math.radians(env['yaw']) if env else 0))
        f.write(hdr)
        for r in rows:
            f.write(struct.pack('<6I', r['first'], r['count'], r['mat'], r['layers'], r['cast'], r['receive']))
        for m in mats:
            f.write(struct.pack('<2I15f', ['Standard', 'Masked', 'Transparent'].index(m['kind']),
                                m.get('doubleSided', False), *m['baseColor'], m.get('metallic', 0),
                                *m.get('emissive', [0]*3), m.get('opacity', 1), m.get('alphaCutoff', .5),
                                *m.get('uvTiling', [1, 1]), *m.get('dielectricReflectance', [.04]*3)))
            for im in m['planes']:
                f.write(struct.pack('<Q3I', *im))
        for light in active:
            f.write(pack_light(light))
        for lamp in lamps:
            f.write(struct.pack('<4fI', *lamp['center'], lamp['radius'], lamp['layers']))
        for row in ranges:
            f.write(struct.pack('<3I', *row))
