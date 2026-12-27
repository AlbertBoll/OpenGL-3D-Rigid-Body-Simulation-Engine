"""Root-last, resumable Jacobi generations. No project-facing format or automatic bake.

One call to advance() writes at most one fixed-range page. Call finish() only
when every page exists. Never derive the previous field from a partial pass.
"""
from pathlib import Path
import tempfile

import numpy as np

from build import engine, program
from export import verify
from planning import LAYOUT, PLANNING, index
from records import GIB, HERE, check_files, identity, member_hashes, read, require, room, sha, write
from runner import launch

BLOCK = 65536
SCHEDULE = [512]*5 + [2048]
PAYLOADS = {'q.f32', 'incident.f32', 'return.f32', 'links.bin', 'offsets.u64'}


def worker_memory(domain, layout, scene, grid):
    # Allow every mapped texture to be resident. Budget 124 bytes of explicit
    # flattened geometry, indices and ownership and 180 for Embree/scratch
    # per face. Retain the measured Sponza launch allowance as a lower bound.
    pixels = 0
    env = scene['environment']
    if env and env['ibl']:
        project = Path(read(domain/'source.json')['project']).parent
        entity = next(e for e in read(project/scene['scene'])['entities'] if e['id'] == env['owner'])
        image = read(project/entity['environment']['uri'][10:])
        pixels = image['sourceWidth']*image['sourceHeight']
    world = 304*scene['stats']['faces'] + (domain/'planes.bin').stat().st_size
    index_bytes = sum((layout/'grid'/p).stat().st_size for p in LAYOUT) + 4*grid['patches']
    working = world + index_bytes + 20*pixels + (128 << 20)
    return max(3400 << 20, working) + 12*grid['sites']


def validate_inputs(domain, layout, worker, survey):
    scene = verify(domain)
    manifest = read(layout/'layout.json')
    require(manifest['version'] == 1 and manifest['source'] == sha(domain/'source.json') and
            manifest['build'] == sha(survey/'build.json') and manifest['planner'] == sha(HERE/'planning.py')
            and set(manifest['files']) == set(LAYOUT) and set(manifest['plans']) == set(PLANNING),
            'Stale layout or missing record')
    check_files(layout/'grid', manifest['files'])
    check_files(layout, manifest['plans'])
    report = index(layout/'grid', scene, manifest['contact'])
    require(all(manifest[k] == v for k, v in report.items()), 'Invalid layout coverage')
    program(survey, 'survey')
    program(worker, 'worker')
    a, b = read(survey/'build.json'), read(worker/'build.json')
    require(a['embree'] == b['embree'] and a['flags'] == b['flags']
            and all(a['sources'][k] == b['sources'][k] for k in a['sources'].keys() & b['sources'].keys()),
            'Survey and worker kernel mismatch')
    return dict(version=1, purpose='surface-Q', domain=manifest['source'], layout=sha(layout/'layout.json'),
                worker=sha(worker/'build.json'), controller=sha(HERE/'checkpoint.py'),
                inputs=member_hashes(HERE, ['runner.py', 'records.py', 'build.py']),
                sites=manifest['sites'], step=BLOCK, lamps=len(scene['apertures']),
                workerMemory=worker_memory(domain, layout, scene, manifest),
                schedule=SCHEDULE, apertureQuality=48, skySamples=2048)


def checked_array(folder, name, count, width):
    path = folder/name
    require(path.stat().st_size == count*width*4, f'Incorrect shape: {name}')
    data = np.fromfile(path, '<f4').reshape(count, width)
    require(np.isfinite(data).all(), f'Unrepresentable FP32: {name}')
    return data


def check_signals(folder, count, stage, lamps, primary=None):
    files = {'q.f32'}
    q = checked_array(folder, 'q.f32', count, 3)
    require(np.all(q >= 0), 'Negative total Q')
    if stage == 0:
        files.add('incident.f32')
        signal = checked_array(folder, 'incident.f32', count, 12)
        analytical, finite, sky, moment = np.split(signal, 4, axis=1)
        require(np.all(signal[:, :9] >= 0) and np.all(np.linalg.norm(moment, axis=1) <= 1.0001) and
                np.array_equal(analytical+finite+sky, q), 'Incident ownership')
        if lamps:
            files.update(('offsets.u64', 'links.bin'))
            offsets = np.fromfile(folder/'offsets.u64', '<u8')
            require((folder/'offsets.u64').stat().st_size == 8*(count+1)
                    and len(offsets) == count+1 and offsets[0] == 0 and (offsets[:-1] <= offsets[1:]).all()
                    and (np.diff(offsets) <= lamps).all()
                    and (folder/'links.bin').stat().st_size == int(offsets[-1])*40, 'Bad finite directory')
            # One site at a time. Link count does not scale the checking workspace.
            with (folder/'links.bin').open('rb') as f:
                for i, size in enumerate(np.diff(offsets)):
                    links = np.fromfile(f, '<f4', int(size)*10).reshape(-1, 10)
                    ids = links[:, 0].view('<u4')
                    require((ids < lamps).all() and (ids[1:] > ids[:-1]).all()
                            and np.isfinite(links[:, 1:]).all() and (links[:, 1:4] >= 0).all()
                            and (np.linalg.norm(links[:, 4:7], axis=1) <= 1.0001).all()
                            and (links[:, 7:] >= 0).all()
                            and np.allclose(links[:, 7:].sum(axis=0), finite[i], rtol=2e-5, atol=0),
                            'Invalid aperture identity, flux or direction')
        else:
            require(not finite.any(), 'Unowned finite energy')
    elif stage == 6:
        files.add('return.f32')
        signal = checked_array(folder, 'return.f32', count, 9)
        indirect, moment, outgoing = np.split(signal, 3, axis=1)
        require(np.all(indirect >= 0) and (outgoing >= 0).all()
                and (np.linalg.norm(moment, axis=1) <= 1.0001).all()
                and np.array_equal(indirect+primary, q), 'Invalid diffuse return')
    require({p.name for p in folder.iterdir()} & PAYLOADS == files, 'Unexpected or missing data')
    return files


class Pages:
    """An ordinal and both parent roots are part of every page's identity."""
    def __init__(self, path, contract, stage, direct=None, previous=None):
        self.path = path
        self.sites = contract['sites']
        self.step = contract['step']
        require(0 < self.step <= BLOCK and 0 < self.sites < 2**31 and 0 <= stage <= 6, 'Invalid page plan')
        self.count = (self.sites+self.step-1)//self.step
        self.stage = stage
        self.lamps = contract['lamps']
        self.header = dict(contract=contract, stage=stage, direct=direct, previous=previous)
        self.generation = identity(self.header)

    def span(self, i):
        require(0 <= i < self.count, 'Page ordinal')
        first = i*self.step
        return first, min(self.sites-first, self.step)

    def record(self, i, folder):
        start, count = self.span(i)
        expected = {'q.f32'}
        if self.stage == 0:
            expected.add('incident.f32')
            if self.lamps:
                expected.update(('links.bin', 'offsets.u64'))
        if self.stage == 6:
            expected.add('return.f32')
        widths = {'q.f32': 12*count, 'incident.f32': 48*count, 'return.f32': 36*count,
                  'offsets.u64': 8*(count+1)}
        require(folder.resolve(strict=True) == folder and
                {p.name for p in folder.iterdir()} & PAYLOADS == expected and
                all((folder/n).resolve(strict=True) == folder/n for n in expected) and
                all((folder/n).stat().st_size == widths[n] for n in expected & widths.keys()) and
                ('links.bin' not in expected or (folder/'links.bin').stat().st_size % 40 == 0),
                'Missing, redirected or short page')
        return dict(generation=self.generation, ordinal=i, start=start, count=count,
                    files=member_hashes(folder, expected))

    def verify(self, i):
        folder = self.path/str(i)
        require(read(folder/'page.json') == self.record(i, folder), 'Page mismatch')
        return sha(folder/'page.json')

    def publish(self, i, tmp, primary=None):
        require(tmp.parent == self.path and not (self.path/'root.json').exists()
                and not (self.path/str(i)).exists(), 'Immutable checkpoint')
        check_signals(tmp, self.span(i)[1], self.stage, self.lamps, primary)
        write(tmp/'page.json', self.record(i, tmp))
        tmp.rename(self.path/str(i))
        return self.verify(i)

    def root(self, finish=False):
        require(self.path.resolve(strict=True) == self.path, 'Redirected checkpoint')
        require({d.name for d in self.path.iterdir() if d.name.isdecimal()} ==
                {str(i) for i in range(self.count)}, 'Incomplete generation')
        record = dict(**self.header, generation=self.generation,
                      pages=[self.verify(i) for i in range(self.count)])
        target = self.path/'root.json'
        if finish and not target.exists():
            with tempfile.TemporaryDirectory(dir=self.path) as staging:
                src = Path(staging)/'root.json'
                write(src, record)
                src.rename(target)
        require(read(target) == record, 'Root mismatch')
        return sha(target)


class Generation:
    """Open exactly one pass for a pinned scene, layout, worker and run directory."""
    def __init__(self, domain, layout, worker, survey, run, stage):
        self.inputs = domain, layout, worker, survey
        self.contract = validate_inputs(*self.inputs)
        self.run = run.resolve()
        self.run.mkdir(exist_ok=True)
        self.stage = stage
        self.pages, _ = self.parents()
        self.pages.path.mkdir(exist_ok=True)
        require(self.pages.path.resolve() == self.pages.path, 'Redirected output')

    def parents(self):
        require(0 <= self.stage <= 6, 'Jacobi schedule')
        direct = previous = None
        for k in range(self.stage+1):
            pages = Pages(self.run/str(k), self.contract, k, direct, previous)
            if k == self.stage:
                return pages, previous
            previous = pages.root()
            if k == 0:
                direct = previous

    def advance(self, ordinal):
        first, n = self.pages.span(ordinal)
        domain, layout, worker, _ = self.inputs
        require(validate_inputs(*self.inputs) == self.contract, 'Changed generation input')
        # Recheck both full parents on resume. One validated generation is
        # resident for lookup, the original Q0 and next output are block-local.
        if self.stage:
            for k, name in {(0, 'direct'), (self.stage-1, 'previous')}:
                path = self.run/str(k)
                root = read(path/'root.json')
                parent = Pages(path, self.contract, k, root['direct'], root['previous'])
                require(parent.root() == self.pages.header[name], 'Parent changed')
        if (self.pages.path/str(ordinal)).exists():
            return self.pages.verify(ordinal)
        require(not (self.pages.path/'root.json').exists(), 'Sealed generation')
        size = n*(12 if self.stage else 60+40*self.contract['lamps']+8)
        if self.stage == 6:
            size += 36*n
        room(self.run, size+4*GIB)
        tmp = Path(tempfile.mkdtemp(prefix='.pending-', dir=self.pages.path))
        args = [domain, engine(), layout/'grid', self.run/str(self.stage-1), self.run/'0',
                self.stage, first, n, self.contract['step']]
        launch(program(worker, 'worker'), args, tmp, size+(4 << 20), self.contract['workerMemory'])
        require(validate_inputs(*self.inputs) == self.contract, 'Changed during generation')
        primary = checked_array(self.run/'0'/str(ordinal), 'q.f32', n, 3) if self.stage == 6 else None
        return self.pages.publish(ordinal, tmp, primary)

    def finish(self):
        require(self.contract == validate_inputs(*self.inputs) and self.parents()[0].header == self.pages.header,
                'Changed checkpoint inputs')
        return self.pages.root(finish=True)
