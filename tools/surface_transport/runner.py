"""One bounded offline process. Reserve real physical, commit and disk headroom."""
import ctypes
import shutil
import subprocess
import time

import psutil

from build import engine, environment, program
from records import GIB, require, room, sha, write


def capacity(folder):
    # Same per-process physical/commit readings used by the GEHF reader.
    fields = (ctypes.c_uint64*8)()
    fields[0] = ctypes.sizeof(fields)
    require(ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(fields)), 'GlobalMemoryStatusEx')
    return dict(physical=fields[1], available=fields[2], commitLimit=fields[3],
                commitFree=fields[4], disk=shutil.disk_usage(folder).free)


def monitor(proc, out, forecast):
    started = time.monotonic()
    info = psutil.Process(proc.pid)
    peak = dict(rss=0, private=0)
    low = capacity(out)
    samples = 0
    try:
        while proc.poll() is None:
            now = capacity(out)
            for key in low:
                low[key] = min(low[key], now[key])
            require(now['available'] > 600 << 20 and now['commitFree'] > 600 << 20
                    and now['disk'] > 24*GIB, f'Reserve guard: {now}')
            try:
                m = info.memory_info()
                peak['rss'] = max(peak['rss'], m.peak_wset)
                peak['private'] = max(peak['private'], m.private)
                samples += 1
                proc.wait(timeout=.5)
            except subprocess.TimeoutExpired:
                pass
            except psutil.NoSuchProcess:
                break
        proc.wait()
    finally:
        if proc.poll() is None:
            proc.terminate()
            proc.wait()
        record = dict(entry=forecast, peak=peak, minimum=low, samples=samples,
                      seconds=round(time.monotonic()-started, 3), code=proc.returncode)
        write(out/'resource.json', record)
        print(record, flush=True)
    require(proc.returncode == 0, f'Offline process failed, see {out}')


def launch(exe, args, out, disk, memory):
    entry = capacity(out)
    require(min(entry['available'], entry['commitFree']) > memory+(640 << 20),
            f'Insufficient headroom for projected {memory} bytes: {entry}')
    require(room(out, disk) >= max(32*GIB, 24*GIB+disk), 'Insufficient working volume')
    cmd = [str(exe), *map(str, args)]
    write(out/'command.json', dict(argv=cmd, program=sha(exe), disk=disk, memory=memory))
    with (out/'console.log').open('xb') as log:
        proc = subprocess.Popen(cmd, cwd=out, env=environment(out), stdout=log, stderr=log,
                                creationflags=subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS)
        try:
            monitor(proc, out, entry)
        finally:
            print((out/'console.log').read_text(errors='replace')[-1150:], flush=True)


def survey(build, domain, action, source, out, *extra):
    out.mkdir()
    exe = program(build, 'survey')
    memory = (3600 if action == 'guide' else 2200) << 20
    launch(exe, [domain, engine(), action, source, *extra], out, 3*GIB, memory)
