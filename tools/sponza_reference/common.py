"""Shared paths and immutable inputs for the private Sponza Night reference."""
from pathlib import Path
import os
import subprocess
import sys

os.environ['OPENBLAS_NUM_THREADS'] = '1'
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
TRANSPORT = HERE.parent/'surface_transport'
sys.path[:0] = [str(TRANSPORT), str(HERE.parent/'mixed_surface')]
import build
import checkpoint
import runner
from records import GIB, read, require, sha, write, member_hashes, room, check_files, identity

STAGE = ROOT/'logs/pre_editor/unified-showcase/stage3c'
SRC = STAGE/'transport-r3a/current'
INPUTS = tuple(SRC/key for key in ('domain', 'layout', 'worker', 'survey'))
MIXED = STAGE/'mixed-r3b'
RUNTIME = STAGE/'mixed-r3bp3'
DOCS = ROOT/'docs/pre_editor/realtime_lighting'
CSV = DOCS/'stage3c/R3A_SPONZA_NIGHT_LAYOUT.csv'
OUT = STAGE/'reference-r3c'
BIN = OUT/'resident'
RUN = OUT/'field'
PROJECT = Path('C:/dev/GEngine-LocalProjects/GEngineShowcase')
NIGHT = 'Assets/Scenes/Sponza/Sponza Night.gescene'
GATES = {'r3a': '8ef6bdb8fad4314b9785c11c883c57b6a15d57b01bba6543736d0b72a1843758',
         'r3b': '800d153dd167b9ca843b6df6c180d35ba8e4f4d5ecc2f8fd60d6d6478888f8df',
         'p3': 'ffe3d835b488f3f0aa77692f4ea95c253cf61be9196f5e7dff041acc4e043b0b'}
SITES = 23708569
BASE = 22956322
SCHEDULE = [512]*5+[2048]
PAYLOAD = [60*SITES]+[12*SITES]*5+[48*SITES]


def inputs():
    for name, directory in zip(('r3a','r3b','p3'), (SRC,MIXED,RUNTIME)):
        require(sha(directory/'delivery.json') == GATES[name], f'Stale {name} receipt')
    expected = read(SRC/'delivery.json')
    require(expected['ledger'] == sha(CSV) and OUT.resolve()==OUT and ROOT==Path('C:/dev/GEngine-pre-editor'),
            'Layout ledger or destination')
    c = checkpoint.validate_inputs(*INPUTS)
    require(c == expected['contract'] and c['purpose']=='surface-Q' and c['sites']==SITES and
            c['schedule']==SCHEDULE and not c['lamps'] and c['skySamples']==2048 and
            c['step']==65536 and sha(PROJECT/NIGHT)=='223693e500cd1177de603552a853c065a5e207ed14e55e91eb76459fa03697e3',
            'Unrecognized transport inputs')
    return c


def board():
    raw = subprocess.check_output(['nvidia-smi','--query-gpu=name,memory.total,memory.free,driver_version',
                                   '--format=csv,noheader,nounits'], text=True, creationflags=subprocess.CREATE_NO_WINDOW)
    name, total, free, driver = (x.strip() for x in raw.strip().split(','))
    require(int(free)>1024 and int(total)==8192, 'Device reserve')
    return dict(name=name, totalMiB=int(total), freeMiB=int(free), driver=driver)


def source():
    # The worker kernels and arithmetic come from the pinned TU. Only extend
    # the two immutable allocations to pass lifetime. The direct interval stays local.
    prefix,main = (TRANSPORT/'worker.cpp').read_text().split('int main(')
    require('hf::primaryBlock' in main and 'hf::update' in main, 'Worker entry')
    for declaration in ('Sky sky(w,skyRays);','const auto previous=field(parent,page,g.count,0,g.count);'):
        require(prefix.count(declaration)==1, 'Worker definition changed')
        prefix = prefix.replace(declaration, 'static '+declaration)
    return (prefix+(HERE/'resident.inl').read_text()).encode('utf8')


def build_record():
    ref = read(SRC/'worker/build.json')
    require((BIN/'stage.cpp').read_bytes()==source(), 'Worker allocation wrapper drift')
    return dict(r3a=GATES['r3a'], kernel=sha(SRC/'worker/build.json'), reference=ref['program'],
                flags=ref['flags'], embree=sha(build.engine()), loop=sha(HERE/'resident.inl'),
                files=member_hashes(BIN, ['stage.cpp','compile.cmd','compile.log','resident.exe']))


def compile_worker():
    require(not BIN.exists() and room(STAGE,4*GIB)>32*GIB, 'Private build directory or budget')
    c = inputs()
    OUT.mkdir(exist_ok=True)
    BIN.mkdir()
    ref = read(SRC/'worker/build.json')
    (BIN/'stage.cpp').write_bytes(source())
    args = ['cl.exe', *ref['flags'], '/I'+str(TRANSPORT), 'stage.cpp', '/Fe:resident.exe']
    job = BIN/'compile.cmd'
    job.write_text('@call "'+str(build.VC)+'"\n@if errorlevel 1 exit /b 1\n'+subprocess.list2cmdline(args)+'\n')
    p = subprocess.run([str(job)], cwd=BIN, env=build.environment(BIN), stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, creationflags=subprocess.CREATE_NO_WINDOW)
    (BIN/'compile.log').write_bytes(p.stdout)
    print(p.stdout.decode(errors='replace')[-3000:])
    p.check_returncode()
    require(inputs()==c, 'Inputs changed during build')
    write(BIN/'build.json', build_record())
    print(sha(BIN/'build.json'), runner.capacity(OUT), board(), flush=True)


if __name__ == '__main__':
    compile_worker()
