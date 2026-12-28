"""Build and run a local diagnostic against the Release library, using G2's guards."""
from pathlib import Path
import sys,os
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent/'g2'))
import guard
import compile as compiler
from guard import ROOT,read,sha
G2=guard.W
guard.W=compiler.W=W=G2.parent/'gameplay-g3'
compiler.HERE=HERE
assert __debug__ and W.resolve()==W


def check(label,probe,build,package):
    assert label.startswith('gltest') and all(s.isalnum() for s in (label,probe,build,package))
    assert probe.startswith('probebuild') and build.startswith('build') and package.startswith('package')
    lib=ROOT/'bin/Development/Release/GEngine/GEngine.lib'
    assert sha(lib)==read(W/build/'products.json')[lib.relative_to(ROOT).as_posix()]
    driver=W/probe/'admission.exe'
    if not driver.exists():compiler.compile_probe(probe)
    assert read(W/probe/'unit.json')==dict(sha=sha(driver),driver=sha(HERE/'admission.cpp'),result='PASS')
    assert read(W/probe/'job.json')['files'][str(lib)]==sha(lib)
    prefix=read(G2/'gltest03/job.json')['cmd'][1:7]
    current=read(W/package/'package.json')
    name,=[k for k in current['files'] if k.endswith('.gerc')]
    field=W/package/Path(name).name
    os.environ['PATH']=str(ROOT/'bin/Development/Release/GEngineEditor')+os.pathsep+os.environ['PATH']
    guard.job(label,[driver,*prefix,field,current['files'][name]],
              [Path(__file__),lib,field,HERE/'admission.cpp',*[Path(prefix[k]) for k in [0,1,3,5]]],'admit')
    print((W/label/'charges.csv').read_text())


if __name__=='__main__':
    if sys.argv[1]=='compile':compiler.compile_probe(sys.argv[2])
    else:check(*sys.argv[1:])
