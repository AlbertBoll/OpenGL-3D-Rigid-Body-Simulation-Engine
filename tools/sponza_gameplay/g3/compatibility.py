"""Use the installed Bistro Night pair with the previous GL reader under current Release."""
from residency import HERE, ROOT, G2, W, read, sha, guard
from pathlib import Path
import sys,os

def build(source,exe,unit,build):
    # Same include and link flags as the current release admission probe.
    recipe=W/unit/'compile.cmd'
    sources=read(W/unit/'job.json')['files']
    report=W/build/'products.json'
    lib=ROOT/'bin/Development/Release/GEngine/GEngine.lib'
    assert read(W/build/'result.json')['products']==sha(report)
    assert sha(lib)==read(report)[lib.relative_to(ROOT).as_posix()]==sources[str(lib)]
    assert all(sha(Path(p))==h for p,h in sources.items())
    assert exe.parent.parent==W and exe.parent.name.isalnum() and exe.parent.name.startswith('compatbuild')
    cmd=recipe.read_text().replace(str(HERE/'admission.cpp'),str(source)).replace('/Fe:admission.exe','/Fe:'+exe.name)
    assert cmd.count(str(source))==1 and cmd.count('/Fe:'+exe.name)==1
    def before(d):
        with (d/'compile.cmd').open('x') as f:f.write(cmd)
    if not exe.exists():
        guard.job(exe.parent.name,[Path(os.environ['ComSpec']),'/d','/c','compile.cmd'],
            [*map(Path,sources),Path(__file__),source,recipe,report],pending=12*guard.M,before=before)
        guard.write(exe.with_suffix('.json'),dict(exe=sha(exe),job=sha(exe.parent/'job.json')))
    assert exe.with_suffix('.json').exists() and not read(exe.parent/'cost.json')['code']
    assert (exe.parent/'compile.cmd').read_text()==cmd
    assert read(exe.with_suffix('.json'))==dict(exe=sha(exe),job=sha(exe.parent/'job.json'))
    assert all(sha(Path(k))==h for k,h in read(exe.parent/'job.json')['files'].items())
    os.environ['PATH']=str(lib.parent.parent/'GEngineEditor')+os.pathsep+os.environ['PATH']
    return [lib,report,Path(__file__),source,recipe,exe.with_suffix('.json')]

def bistro(compile_label,probe):
    assert probe.startswith('bistro') and probe.isalnum()
    cpp=HERE.parent/'g2/bistro.cpp'
    exe=W/compile_label/'bistro.exe'
    inputs=build(cpp,exe,'probebuild03','build05')
    prev=G2/'bistro01/job.json'
    original=G2.parent/'gameplay-g1/baseline.json'
    old=read(original)['paths']
    assert read(prev)['files'][str(cpp)]==sha(cpp)
    cmd=read(prev)['cmd'][1:]
    project,base,high=[Path(cmd[i]) for i in (0,1,3)]
    scene=project.parent/'Assets/Scenes/Showcase/Bistro Night.gescene'
    for f in [project,scene,base,high]:
        assert f.resolve(strict=True)==f and sha(f)==old[str(f)]
    view=read(scene)['view']
    assert view['directionalLightmap']['sha256']==old[str(base)]==cmd[2]
    assert view['lightingQuality']=='High Fidelity' and view['lightingSha256']==cmd[4]
    with base.open('rb') as f:assert f.read(8)==b'GELM0005'
    with high.open('rb') as f:
        assert f.read(40)==b'GEHF0001'+bytes.fromhex(cmd[2])
        f.seek(-32,2)
        assert f.read().hex()==cmd[4]
    cost=guard.job(probe,[exe,*cmd],[*inputs,prev,original,project,base,high,scene],'admit',pending=8*guard.M)
    assert cost['boardSamples']>5 and cost['minimum']['device']>1260
    print((W/probe/'console.log').read_text())
if __name__=='__main__':bistro(*sys.argv[1:])
