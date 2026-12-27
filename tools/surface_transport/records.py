"""Shared checks for private, immutable surface-transport data. No project writer."""
import hashlib
import json
import os
from pathlib import Path
import shutil

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
BISTRO = ROOT / 'docs/pre_editor/bistro_night'
GIB = 1 << 30


def require(ok, message):
    if not ok:
        raise ValueError(message)


def room(folder, additional=0):
    free = shutil.disk_usage(folder).free
    require(free > 20 * GIB + additional, f'Disk reserve, {free} free with {additional} pending')
    return free


def sha(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        for chunk in iter(lambda: f.read(2 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def identity(obj):
    return hashlib.sha256(json.dumps(obj, sort_keys=True, allow_nan=False,
                                     separators=(',', ':')).encode()).hexdigest()


def read(path):
    def unique(items):
        d = dict(items)
        require(len(d) == len(items), f'Duplicate key in {path}')
        return d
    return json.loads(path.read_bytes(), object_pairs_hook=unique)


def write(path, data):
    with path.open('x', encoding='utf8', newline='\n') as f:
        json.dump(data, f, sort_keys=True, indent=2, allow_nan=False)
        f.write('\n')
        f.flush()
        os.fsync(f.fileno())


def check_files(root, files):
    for name, digest in files.items():
        path = root / name
        require(path.resolve(strict=True) == path and path.is_relative_to(root)
                and sha(path) == digest, f'Input changed: {path}')


def member_hashes(directory, names):
    return {name: sha(directory / name) for name in sorted(names)}
