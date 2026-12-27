"""Read only the installed Bistro Night descriptor and its original pair under G2's GL guard."""
from guard import *

def run(release,compile_label,probe):
    assert release.startswith('build') and release.isalnum()
    assert compile_label.startswith('compatbuild') and compile_label.isalnum() and probe.startswith('bistro') and probe.isalnum()
    earlier=W/'probebuild02'
    recipe=earlier/'compile.cmd'
    assert sha(recipe)=='bb784c58a273af7e29162e87ff5d30e091d369da0dc370a3eaf23c6101b45092'
    bindir=ROOT/'bin/Development/Release'
    lib=bindir/'GEngine/GEngine.lib'
    report=W/release/'products.json'
    assert sha(report)==read(W/release/'result.json')['products']
    assert sha(lib)==read(report)[lib.relative_to(ROOT).as_posix()]
    sources=read(earlier/'job.json')['files']
    for k,h in sources.items():
        if Path(k)!=lib:assert sha(Path(k))==h
    cpp=HERE/'bistro.cpp'
    cmd=recipe.read_text().replace(str(HERE/'admission.cpp'),str(cpp)).replace('/Fe:admission.exe','/Fe:bistro.exe')
    assert cmd.count(str(cpp))==1 and cmd.count('/Fe:bistro.exe')==1
    def before(d):
        with (d/'compile.cmd').open('x') as f:f.write(cmd)
    exe=W/compile_label/'bistro.exe'
    if not exe.exists():
        job(compile_label,[Path(os.environ['ComSpec']),'/d','/c','compile.cmd'],
            [Path(k) for k in sources]+[Path(__file__),cpp,recipe,report],pending=12*M,before=before)
        write(exe.with_suffix('.json'),dict(exe=sha(exe),job=sha(exe.parent/'job.json'),cmd=sha(exe.parent/'compile.cmd')))
    pin=read(exe.with_suffix('.json'))
    assert pin==dict(exe=sha(exe),job=sha(exe.parent/'job.json'),cmd=sha(exe.parent/'compile.cmd'))
    assert not read(exe.parent/'cost.json')['code']
    assert all(sha(Path(k))==h for k,h in read(exe.parent/'job.json')['files'].items())
    show=ROOT.parent/'GEngine-LocalProjects/GEngineShowcase'
    project=show/'GEngine Showcase.geproject'
    scene=show/'Assets/Scenes/Showcase/Bistro Night.gescene'
    base=show/'Assets/Directional Lightmaps/Bistro Night.gelm'
    high=base.with_suffix('.gehf')
    previous=W.parent/'gameplay-g1/baseline.json'
    old=read(previous)['paths']
    inputs=[project,scene,base,high]
    for p in inputs:assert p.resolve(strict=True)==p and sha(p)==old[str(p)]
    view=read(scene)['view']
    assert view['directionalLightmap']['uri']=='project://'+base.relative_to(show).as_posix()
    assert view['directionalLightmap']['sha256']==old[str(base)] and view['lightingQuality']=='High Fidelity'
    with base.open('rb') as f:assert f.read(8)==b'GELM0005'
    with high.open('rb') as f:
        assert f.read(40)==b'GEHF0001'+bytes.fromhex(old[str(base)])
        f.seek(-32,2)
        assert f.read().hex()==view['lightingSha256']
    os.environ['PATH']=str(bindir/'GEngineEditor')+os.pathsep+os.environ['PATH']
    cost=job(probe,[exe,project,base,old[str(base)],high,view['lightingSha256']],
             [*inputs,cpp,lib,report,previous,Path(__file__)],'admit',pending=8*M)
    assert cost['boardSamples']>5 and cost['minimum']['device']>1260
    print((W/probe/'console.log').read_text())
if __name__=='__main__':run(*sys.argv[1:])
