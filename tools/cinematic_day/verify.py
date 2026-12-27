"""Scoped read-only checks of the release, Day project and original comparison assets.

'link' creates hard links only for the measured lossless display PNGs.
'check' writes one new verification record outside the project and installed Release.
"""
from pathlib import Path
import json,hashlib,os,sys,shutil
ROOT=Path(__file__).resolve().parents[2]
W=ROOT/'logs/pre_editor/cinematic-day'
DOC=ROOT/'docs/pre_editor/realtime_lighting/stage3c/sponza-cinematic-day'
RELEASE=ROOT/'bin/DayCinematic/Release'
EDITOR=RELEASE/'GEngineEditor/GEngineEditor.exe'
PROJECT=ROOT/'runtime/DayCinematic'
MAIN=PROJECT/'Sponza Day Cinematic.geproject'
SCENE=PROJECT/'Assets/Scenes/Sponza Day Cinematic.gescene'
B=W.parent/'sponza-cinematic'
VIEWS=[('Upper Gallery','upper-gallery'),('Fountain','fountain'),('Sun Court','sun-court')]
def sha(p):
    h=hashlib.sha256()
    with p.open('rb') as f:
        while chunk:=f.read(1<<20):h.update(chunk)
    return h.hexdigest()
def load(p):return json.loads(p.read_bytes())
def assert_set(values,root):
    for name,pin in values.items():assert sha(root/name)==pin,name
    return len(values)
def screens(qual,comparison,link=False):
    met=load(W/qual/'results.json')
    record=load(W/comparison/'compare.json')
    assert record['label']==qual and record['results']==sha(W/qual/'results.json')
    assert met['tier']==record['tier']=='full'
    assert len(met['runs'])==6 and all(r['intervals']==119 for r in met['runs'].values())
    assert DOC.resolve(strict=True)==DOC and (DOC/'index.html').is_file()
    dests=[]
    for i,(name,slug) in enumerate(VIEWS):
        spec=record['cameras'][name]
        base=B/'jobs/native-day'/spec['name']
        source=W/qual/(name+'.png')
        img=met['images'][str(i)]
        assert sha(base.with_suffix('.png'))==spec['png'] and sha(base.with_suffix('.exr'))==spec['exr']
        assert sha(source)==spec['actual']==img['display'] and spec['viewportDelta']<1.e-5
        assert sha(W/met['session']/(str(i)+'.half'))==spec['half']==img['half']
        assert img['record'][12:17]==['415','1','1','1','2'] and img['record'][-3:]==['1','1','0']
        dest=DOC/(slug+'.png')
        assert dest.resolve()==dest and (not dest.exists() or dest.samefile(source))
        dests.append((source,dest))
    for source,dest in dests:
        if link and not dest.exists():os.link(source,dest)
        assert dest.samefile(source)
    return {p.name:sha(p) for p in [DOC/'index.html',*(d for s,d in dests)]}
def check(label,bind,qual,comparison):
    assert label.isalnum() and not (W/(label+'.json')).exists()
    assert shutil.disk_usage(ROOT).free>20<<30
    files=screens(qual,comparison)
    installed=load(W/bind/'installed.json')
    package=W/installed['package']
    assert sha(package/'package.json')==installed['record']
    result=load(package/'package.json')
    lighting=result['files']
    assert lighting==installed['files'] and len(lighting)==3
    assert sha(SCENE)==result['scene']==installed['scene']==sha(package/'bound.gescene')
    assert sha(W/'dgeo/input.gescene')==result['source']
    pins=load(W/'dgeo/admitted.json')
    assert pins['sourceScene']==result['source']
    deps=assert_set({k[10:]:h for k,h in pins['inputs'].items() if k.startswith('project://Assets/')},PROJECT)
    assert deps==len(pins['inputs'])
    original=load(W/'scene02/links.json')
    for k,desc in original.items():
        a=PROJECT/k[10:]
        assert a.samefile(desc['path']) and pins['inputs'][k]==desc['sha256']
    assert sha(B/'jobs/scene-day-final/Sponza Day Cinematic.blend')==pins['blend']
    assert sha(W.parent/'cinematic-2a/jobs/source02/day.json')==pins['source']
    current=load(SCENE)
    settings=current['view']
    assert settings['lightingQuality']=='High Fidelity'
    assert settings['lightingSha256']==result['body']
    assert settings['directionalLightmap']['sha256']==lighting['Day Cinematic.gelm']
    assert settings['reflectionVisibility']['sha256']==lighting['Day Cinematic.gerv']
    assert load(MAIN)['startupScene']=='project://'+SCENE.relative_to(PROJECT).as_posix()
    profile=Path(str(MAIN)+'.editor.json')
    assert not load(profile)['startupSandbox'] and load(profile)['projectId']==load(MAIN)['projectId']
    for k,v in lighting.items():
        src=PROJECT/'Assets'/('Reflection Visibility' if k.endswith('.gerv') else 'Directional Lightmaps')/k
        assert sha(src)==v and src.samefile(W/'reflection/depth.gerv' if k.endswith('.gerv') else package/k)
        if k.endswith('.gehf'):
            with src.open('rb') as f:
                assert f.read(8)==b'GEHF0001'
                assert f.read(32).hex()==lighting['Day Cinematic.gelm']
                f.seek(-32,2)
                assert f.read().hex()==result['body']
    originalFiles=assert_set(load(W/'entry.json')['resources'],ROOT)
    m=load(W/qual/'results.json')
    sources=assert_set(m['sources'],W/m['session'])
    artifacts=assert_set(m['hashes'],ROOT)
    assert (m['hashes'][str(EDITOR.relative_to(ROOT))]==sha(EDITOR) and m['exit']['code']==0 and
            m['exit']['boardMinimum']>=1260 and int(m['usage']['refusals'])==int(m['usage']['liveAtExit'])==0)
    for f in (RELEASE/'assets/Shaders').rglob('*'):
        if f.is_file():assert sha(f)==sha(ROOT/'GEngine/include/GEngine/Assets/Shaders'/f.relative_to(RELEASE/'assets/Shaders')),f
    for f in (ROOT/'bin/Development/Release/GEngineEditor').glob('*.dll'):
        assert sha(f)==sha(EDITOR.parent/f.name)
    key=RELEASE/'assets/Shaders/pbr_cascade_shadow.frag'
    summary=dict(exe=sha(EDITOR),shader=sha(key),project=sha(MAIN),profile=sha(profile),scene=sha(SCENE),
              summary=sha(W/qual/'results.json'),analysis=sha(W/comparison/'compare.json'),
              captures=files,qual=qual,comparison=comparison,bind=bind,lightmaps=lighting,
              pins=deps,shared=len(original),protected=originalFiles,inputs=artifacts,evidence=sources,
              approved=sha(B/'manifest.json'),measurements=m['session'],free=shutil.disk_usage(ROOT).free)
    with (W/(label+'.json')).open('x') as f:json.dump(summary,f,indent=2)
    print(summary)
if __name__=='__main__':
    assert __debug__ and ROOT==ROOT.resolve() and Path.cwd()==ROOT
    if sys.argv[1]=='link':
        print(screens(*sys.argv[2:],link=True))
    else:
        assert sys.argv[1]=='check'
        check(*sys.argv[2:])
