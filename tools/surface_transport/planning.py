"""Bistro placement rules on the measured scene. Never allocate by a target byte count."""
import argparse
from pathlib import Path
import struct

import numpy as np

from build import program
from export import verify
from records import HERE, GIB, member_hashes, read, require, room, sha, write
from runner import survey

GUIDE = ['guides.bin', 'contact.bin']
LAYOUT = ['starts.bin', 'addresses.bin', 'patches.bin', 'columns.bin', 'refinement.bin',
          'normals.bin', 'counts.bin', 'legs.bin']
PLANNING = ['spacing.bin', 'extra.bin']
BAND = .064
STEPS = 8


def density(directory, count, pilot):
    # Same physical Q reference and error weights as density.py. No exposure,
    # light-count or scene multiplier. Saturation here only bounds placement
    # weights. It cannot change the original linear signal.
    guide = np.memmap(pilot/'guides.bin', '<f4', 'r').reshape(-1, 10)
    contacts = np.memmap(pilot/'contact.bin', '<f4', 'r').reshape(-1, 4)
    require(len(guide) == count == len(contacts), 'Incomplete side guide')
    saturated = 0
    with (directory/'spacing.bin').open('xb') as f:
        for i in range(0, count, 131072):
            rows = guide[i:i+131072]
            peak, mean, low, coverage, maximum = rows[:, 2:7].T
            partial, opened = contacts[i:i+131072, 2:].T
            flux = (.14*np.minimum(peak, 4*mean+.0001)+.86*mean)*1000
            contrast = np.clip((peak-low)/(mean+peak+.0001), 0, 1)
            scale = 1+8*contrast+5*maximum/(1+4*coverage)+4*coverage
            crossing = 4*partial*opened
            base = 3+72*scale*flux**1.5/(1+flux**1.5/5)
            detail = 730*np.minimum(2, flux)**1.6*crossing/(1+7*coverage)
            spacing = 1/np.sqrt(base+detail)
            require(np.isfinite(spacing).all() and spacing.min() > 0, 'Invalid density')
            saturated += int((flux >= 2).sum())
            spacing.astype('<f').tofile(f)
    steps = np.fromfile(directory/'spacing.bin', '<f4')
    return dict(pilot=int(guide[:, 9].view('<u4').sum(dtype=np.uint64)), contactFluxCapped=saturated,
                quantiles=[0, 5, 25, 50, 75, 95, 100],
                pitchMetres=np.percentile(steps, [0, 5, 25, 50, 75, 95, 100]).tolist())


NEIGHBORS = [(-1, 0), (1, 0), (0, -1), (0, 1), (-1, -1), (1, -1), (-1, 1), (1, 1)]


def adjacent(keys, origins, x, y):
    xx = (origins & 65535)+x
    yy = ((origins >> 16) & 65535)+y
    inside = (xx >= 0) & (xx < 65536) & (yy >= 0) & (yy < 65536)
    target = origins+x+(y << 16)
    at = np.minimum(np.searchsorted(keys, target), len(keys)-1)
    return at, inside & (keys[at] == target)


def tiles(guide_dir, survey_dir, pilot):
    raw = np.fromfile(survey_dir/'support.bin', '<u4').reshape(-1, 8)
    info = np.memmap(pilot/'guides.bin', '<f4', 'r').reshape(-1, 10)[raw[:, 2]]
    pitch = np.memmap(guide_dir/'spacing.bin', '<f4', 'r')[raw[:, 2]]
    contrast, near = raw[:, 4:6].view('<f4').T
    length, height, _, mean, _, coverage = info[:, :6].T
    score = contrast*np.sqrt(np.minimum(mean*1000, 2))/(1+near/.04)
    score *= np.minimum(1, pitch/.04)*np.minimum(1, height/.32)*np.minimum(1, length/.48)/(1+8*coverage)
    keys = (raw[:, 0].astype('i8') << 32) + raw[:, 3]
    require(np.isfinite(score).all() and (np.diff(keys) > 0).all(), 'Invalid contact survey')
    selected = score >= .20
    seeds = keys[selected]
    for x, y in NEIGHBORS:
        at, valid = adjacent(keys, seeds, x, y)
        selected[at[valid & (score[at] >= .06)]] = True
    keys = keys[selected]
    flags = np.zeros(len(keys), '<u4')
    for bit, (x, y) in enumerate(NEIGHBORS):
        _, valid = adjacent(keys, keys, x, y)
        flags |= valid.astype('<u4') << bit
    with (guide_dir/'extra.bin').open('xb') as f:
        f.write(struct.pack('<If', STEPS, BAND))
        np.column_stack((raw[selected, :4], flags)).astype('<u4').tofile(f)
    return dict(candidates=len(raw), seeds=len(seeds), selected=len(keys),
                sides=len(np.unique(raw[selected, 2])), sites=len(keys)*(STEPS+1)**2)


def index(directory, data, expected):
    base, total, zero, checked = map(int, np.fromfile(directory/'counts.bin', '<u4'))
    sides = data['stats']['sides']
    zero_sides = sum(len(r['zero'])*(1+r['two']) for r in data['draws'] if 'firstSide' in r)
    require(zero == zero_sides and total == base+expected['sites'], 'Coverage discrepancy')
    addresses = np.fromfile(directory/'addresses.bin', '<u4')
    starts = np.fromfile(directory/'starts.bin', '<u4')
    patches = np.fromfile(directory/'patches.bin', '<u4').reshape(-1, 12)
    columns = np.fromfile(directory/'columns.bin', '<u4').reshape(-1, 2)
    tiles = np.fromfile(directory/'refinement.bin', '<u4')
    many = (addresses >> 31) != 0
    require(len(addresses) == sides and len(starts) == sides+1 and starts[0] == 0 and starts[-1] == base
            and np.all(starts[1:] > starts[:-1]) and np.array_equal(addresses[~many], starts[:-1][~many])
            and np.array_equal(addresses[many] & 0x7fffffff, np.arange(len(patches))), 'Side directory')
    require(np.array_equal(patches[:, 10], np.cumsum(patches[:, 11]+1, dtype='i8')-patches[:, 11]-1)
            and np.sum(patches[:, 11]+1) == len(columns) and (columns[:, 1] > 0).all()
            and np.all((columns[1:, 0] == columns[:-1, 0]+columns[:-1, 1]) |
                       np.isin(np.arange(1, len(columns)), patches[:, 10]))
            and np.array_equal(columns[patches[:, 10], 0], starts[:-1][many])
            and np.array_equal(np.add.reduceat(columns[:, 1], patches[:, 10].astype('i8')),
                               np.diff(starts)[many]), 'Patch columns')
    if expected['selected']:
        prefix = tiles[4:5+len(patches)]
        require(len(tiles) == 5+len(patches)+2*expected['selected'] and tiles[0] == 0x314c5443
                and tiles[1] == base and tiles[3] == 8 and prefix[0] == 0 and prefix[-1] == expected['selected']
                and (prefix[1:] >= prefix[:-1]).all(), 'CTL1 directory')
    else:
        require(len(tiles) == 0, 'Unexpected refinement')
        prefix = np.zeros(len(patches)+1, dtype='u4')
    legs = np.fromfile(directory/'legs.bin', '<u8').reshape(-1, 3)
    # Native packet order follows entity insertion order, independent of JSON key sorting.
    require(len(legs) == sum(v['active'] for v in data['lights'].values()), 'Analytic directory')
    draws = []
    patch = 0
    for row in data['draws']:
        if 'firstSide' not in row:
            continue
        a, b = row['firstSide'], row['firstSide']+row['sides']
        end = patch+int(many[a:b].sum())
        first_column = int(patches[patch, 10]) if patch < len(patches) else len(columns)
        after = int(patches[end, 10]) if end < len(patches) else len(columns)
        draws.append(dict(slot=row['slot'], first=int(starts[a]), count=int(starts[b]-starts[a]),
                          firstSide=a, sides=b-a, firstPatch=patch, patches=end-patch,
                          columns=after-first_column, firstTile=int(prefix[patch]),
                          tiles=int(prefix[end]-prefix[patch])))
        patch = end
    require(sum(d['count'] for d in draws) == base and sum(d['columns'] for d in draws) == len(columns)
            and sum(d['tiles'] for d in draws) == expected['selected'], 'Unaccounted receivers')
    return dict(sides=sides, zeroNormals=zero, matchedSitePositions=checked,
                centroids=sides-len(patches), patches=len(patches), columns=len(columns),
                base=base, sites=total, legs=legs.tolist(), analytic=legs.sum(axis=0).tolist(), draws=draws)


def run(domain, build, guide, out):
    data = verify(domain)
    require(room(out.parent) >= 32*GIB, '32 GiB entry requirement')
    stamp = sha(build/'build.json')
    if not guide.exists():
        survey(build, domain, 'guide', domain, guide)
        require(data == verify(domain), 'Domain changed during survey')
        write(guide/'pilot.json', dict(source=sha(domain/'source.json'), build=stamp,
              outputs=member_hashes(guide, GUIDE+['total.rgb', 'addresses.bin', 'command.json'])))
    pin = read(guide/'pilot.json')
    require(pin == dict(source=sha(domain/'source.json'), build=stamp, outputs=member_hashes(
            guide, GUIDE+['total.rgb', 'addresses.bin', 'command.json'])), 'Stale pilot')
    require(read(guide/'command.json')['argv'][1] == str(domain) and
            read(guide/'command.json')['program'] == sha(program(build, 'survey')) and
            read(guide/'resource.json')['code'] == 0, 'Invalid pilot')
    out.mkdir()
    density_stats = density(out, data['stats']['sides'], guide)
    survey(build, domain, 'proximity', out, out/'near', guide)
    contact = tiles(out, out/'near', guide)
    survey(build, domain, 'layout', out, out/'grid')
    report = index(out/'grid', data, contact)
    doc = read(Path(read(domain/'source.json')['project']).parent/data['scene'])
    report['analyticIds'] = [e['id'] for e in doc['entities'] if 'light' in e and data['lights'][e['id']]['active']]
    require(sha(out/'near/patches.bin') == sha(out/'grid/patches.bin'), 'Changed patches')
    require(verify(domain) == data and stamp == sha(build/'build.json') and
            pin['outputs'] == member_hashes(guide, pin['outputs']), 'Stale survey')
    program(build, 'survey')
    report.update(contact=contact, density=density_stats, version=1, source=sha(domain/'source.json'),
                  build=stamp, pilot=sha(guide/'pilot.json'), planner=sha(HERE/'planning.py'),
                  files=member_hashes(out/'grid', LAYOUT),
                  plans=member_hashes(out, PLANNING), surveys=member_hashes(out, ['near/support.bin']))
    write(out/'layout.json', report)
    print({k: v for k, v in report.items() if k not in ('legs', 'draws')}, flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    for entry in ['domain', 'build', 'guide', 'output']:
        parser.add_argument(entry, type=Path)
    args = parser.parse_args()
    run(*(p.resolve() for p in vars(args).values()))
