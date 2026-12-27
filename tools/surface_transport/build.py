"""Build only the selected CPU generator in an empty private directory."""
import argparse
import os
from pathlib import Path
import subprocess

from records import ROOT, HERE, BISTRO, GIB, read, require, room, sha, write, check_files

VC = Path('C:/Program Files/Microsoft Visual Studio/2022/Community/VC/Auxiliary/Build/vcvars64.bat')
REFERENCE = ROOT/'logs/pre_editor/bistro-night'
EXTERNAL = ROOT/'GEngine/include/external'


def engine():
    cmd = read(REFERENCE/'rigged/full/command.json')
    dll = Path(cmd['cmd'][2])
    require(sha(dll) == cmd['lib'] == 'a95b1e4fd229d5a2da694450bbce9fb0bec452297dddacc68bc3017a4bd5f977',
            'Expected original Embree 4.4')
    return dll


def environment(out):
    env = {k: v for k, v in os.environ.items()
           if not k.upper().startswith(('GENGINE', 'GE43_', 'JPH_', 'PYTHONPATH', 'BISTRO_'))
           and k.upper() not in ('CL', '_CL_', 'LINK', '_LINK_')}
    return dict(env, TEMP=str(out), TMP=str(out), OMP_NUM_THREADS='12',
                OPENBLAS_NUM_THREADS='1', PYTHONDONTWRITEBYTECODE='1')


def inputs(target):
    pins = read(REFERENCE/'v20/build.json')
    paths = [HERE/'build.py', HERE/(target+'.cpp')]
    if target == 'tree':
        legacy = ['transport.h', 'sampling.h', 'contact_grid.h', 'integrate.h', 'reflection.h']
    else:
        paths += [HERE/key for key in ['world.h', 'incident.h', 'surface.h']]
        legacy = ['transport.h', 'sampling.h', 'contact_grid.h', 'importance.h', 'proximity.h']
    check_files(BISTRO, {name: pins[name] for name in legacy})
    paths.extend(BISTRO/name for name in legacy)
    paths.append(EXTERNAL/'stb_image/stb_image.h')
    paths.extend(p for p in (EXTERNAL/'glm').rglob('*') if p.is_file() and p.suffix in ('.hpp', '.h', '.inl'))
    return {p.relative_to(ROOT).as_posix(): sha(p) for p in paths}


def build(target, out):
    require(room(out.parent) >= 32*GIB, '32 GiB entry requirement')
    source = inputs(target)
    out.mkdir()
    flags = ['/nologo', '/W3', '/O2', '/arch:AVX2', '/fp:precise', '/openmp', '/EHsc',
             '/std:c++20', '/DNDEBUG', '/I'+str(EXTERNAL)]
    args = ['cl.exe', *flags, str(HERE/(target+'.cpp')), '/Fe:'+target+'.exe']
    job = out/'compile.cmd'
    job.write_text('@call "'+str(VC)+'"\n@if errorlevel 1 exit /b 1\n'+subprocess.list2cmdline(args)+'\n')
    r = subprocess.run([str(job)], cwd=out, env=environment(out), capture_output=True)
    log = r.stdout+r.stderr
    (out/'compile.log').write_bytes(log)
    print(log.decode(errors='replace')[-2600:])
    r.check_returncode()
    require(inputs(target) == source, 'Input changed while building')
    write(out/'build.json', dict(target=target, sources=source, flags=flags,
          program=sha(out/(target+'.exe')), embree=sha(engine()), command=sha(job)))


def program(folder, target):
    rec = read(folder/'build.json')
    exe = folder/(target+'.exe')
    require(rec['target'] == target and inputs(target) == rec['sources'] and
            rec['program'] == sha(exe) and rec['embree'] == sha(engine()), 'Stale solver')
    return exe


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('target', choices=('survey', 'tree', 'worker', 'probe'))
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    build(args.target, args.output.resolve())
