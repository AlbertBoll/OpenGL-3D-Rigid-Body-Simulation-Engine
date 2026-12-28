"""Normal solution Editor target. Reuse the published build and link safeguards."""
from evidence import G2, W, ROOT, PRODUCTS, read, put, sha, git, recovery, pin
import importlib.util
from pathlib import Path
import sys

def build(label):
    assert label.isalnum() and label.startswith('build') and not (W/label).exists()
    script=Path(__file__).resolve().parents[1]/'g2/release.py'
    spec=importlib.util.spec_from_file_location('g2build',script)
    engine=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(engine)
    engine.W=W
    engine.put=put
    engine.rollback_check=recovery
    # The comparison set for shared files and final deltas is the reviewed G2 build.
    engine.read=lambda path:dict(releaseHashes=read(PRODUCTS)) if path==W/'entry.json' else read(path)
    changed=git('diff','--name-only','--','GEngine','GEngineEditor').decode().splitlines()
    assert changed and all((ROOT/p).stat().st_nlink==1 for p in changed)
    pins={p:sha(ROOT/p) for p in changed}
    engine.build(label)
    for p,h in pins.items():pin(ROOT/p,h)
    put(W/label/'changes.json',dict(sources=pins,driver=sha(Path(__file__)),build=sha(script),
                                   baseline=sha(PRODUCTS),result=sha(W/label/'result.json')))


if __name__=='__main__':
    build(*sys.argv[1:])
