"""Re-read final Release, project, original recovery and scoped evidence after cleanup."""
import ast,datetime,re,shutil
from evidence import *

REPORT=ROOT/'docs/pre_editor/realtime_lighting/STAGE_3C_SPONZA_NIGHT_GAMEPLAY_G3_REVIEW.md'
RESULT=W/'postflight.json'

def verify():
    start=shutil.disk_usage('C:/').free
    assert start>40<<30
    entry=read(W/'entry.json')
    assert git('rev-parse','origin/pre-editor/refactor').strip().decode()==BASE
    assert git('cat-file','-t',TAG).strip()==b'tag'
    worktrees=[k[9:] for k in git('worktree','list','--porcelain').decode().splitlines() if k.startswith('worktree ')]
    assert set(worktrees)=={'C:/dev/GEngine'+s for s in ('','-pre-editor','-physics','-rendering')}
    report=REPORT.read_text(encoding='utf-8')
    links=re.findall(r'\]\((.*?)\)',report)
    for rel in links:
        path=(REPORT.parent/rel).resolve()
        assert path.is_relative_to(ROOT) and (path==RESULT or path.exists()),path
    assert 'CLOSEOUT_VALUES' not in report
    tools={}
    for p in HERE.iterdir():
        if p.is_file():
            if p.suffix=='.py':ast.parse(p.read_bytes())
            tools[p.name]=sha(p)
    for key,h in entry['modified'].items():pin(ROOT/key,h)
    for key,h in entry['crop'].items():pin(G2/'arcade01'/key,h)
    for key,h in entry['scenes'].items():
        if key!=GAME.name:pin(GAME.with_name(key),h)
    assert set(entry['scenes'])=={p.name for p in GAME.parent.glob('*.gescene')}
    removal=read(W/'retire-g3cache.json')
    assert read(W/'cache-audit.json')['files']==removal['files']
    assert sum(v['identity'][-1] for v in removal['files'].values())==removal['allocation']
    assert len({v['identity'][0] for v in removal['files'].values()})==len(removal['files'])==256
    assert all(not (W/k).exists() for k in removal['files'])
    out=W/'build05'
    build=read(out/'result.json')
    files=read(out/'products.json')
    sources=read(out/'changes.json')
    pin(out/'products.json',build['products'])
    pin(out/'input.json',build['inputs'])
    pin(out/'msbuild.log',build['msbuild'])
    pin(out/'result.json',sources['result'])
    pin(g.EDITOR,build['editor'])
    assert len(sources['sources'])==14 and len(files)==337
    inputs=read(out/'input.json')
    for k,h in {**inputs['sources'],**sources['sources'],**files}.items():pin(ROOT/k,h)
    for k,(h,ident) in inputs['shared'].items():
        assert files[k]==h and (ROOT/k).stat().st_ino==ident
    assert len(inputs['shared'])==build['shared']==313
    assert set(git('diff','--name-only').decode().splitlines())==set(sources['sources'])|set(entry['modified'])
    assert not git('diff','--check','--','GEngine','GEngineEditor')
    print('Release',len(files),build['editor'],'sources',len(sources['sources']),flush=True)
    installed=W/'install03'
    m=read(installed/'manifest.json')
    checked=read(installed/'installed.json')
    pin(installed/'manifest.json',checked['identity'])
    pin(installed/'g2.gescene',entry['base']['scene'])
    pin(W/'package03/package.json',m['package'])
    pin(out/'changes.json',m['release'])
    pin(W/'gltest03/charges.csv',m['charges'])
    assert m['rollback']==entry['base']['recovery'] and read(PINS)['shared']==m['shared']
    assert len(m['files'])==189 and len(m['shared'])==214
    assert read(W/'package03/package.json')['sizes']['combined']==267752188
    radiance=SHOW/'Assets/Reflection Visibility/Sponza Night Gameplay.gerc'
    pin(radiance,checked['radiance'])
    pin(GAME,checked['current'])
    assert radiance.stat().st_nlink==GAME.stat().st_nlink==1
    pin(W/'package03'/radiance.name,checked['radiance'])
    pin(W/'package03/bound.gescene',checked['current'])
    addition=b',"radianceSha256":"'+sha(radiance).encode()+b'"'
    assert GAME.read_bytes().count(addition)==1
    assert GAME.read_bytes().replace(addition,b'')==G2SCENE.read_bytes()
    assert read(GAME)['sceneId']==m['sceneId']=='96dcf5ea39ca73fb'
    assert {k:v for k,v in m['files'].items() if k not in [SCENE.as_posix(),radiance.relative_to(SHOW).as_posix()]}=={
       k:v for k,v in read(PINS)['files'].items() if k!=SCENE.as_posix()}
    assert m['files'][SCENE.as_posix()]==checked['current']
    assert m['files'][radiance.relative_to(SHOW).as_posix()]==checked['radiance']
    print('Project and G2 recovery',flush=True)
    original=base()
    assert original==entry['base']
    print('Solver blocks',sum(v['blocks'] for v in original['solvers']['Gameplay'].values()),original['solvers']['Day'],flush=True)
    q6=ROOT/'bin/Recovery/NightQ6/Release'
    archive=W.parent/'unified-showcase/stage3c/reference-r3c'
    runtime=read(W.parent/'standard-day/preserved.json')['q6']
    snap=read(archive/'inspection.json')
    assert len(runtime)==182
    for k,h in runtime.items():pin(q6/k,h)
    pin(q6/'GEngineEditor/GEngineEditor.exe',snap['runtime']['ordinary'])
    pin(q6/'assets/Shaders/pbr_cascade_shadow.frag','e93804b2faff1d3843b61e5b7aa5a07c20f8a1b97de321898b958a33bd17c381')
    for k,h in snap['files'].items():
        if k.endswith(('.gescene','.gehf','.gelm')):pin(archive/'Review'/k,h)
    print('Q6 recovery',len(runtime),flush=True)
    a=read(W/'audit01/stock.json')
    assert a['frames']==2680 and a['worstMs']<1000/30
    for k,h in a['evidence'].items():pin(W/'editor01'/k,h)
    for k,h in a['settings'].items():pin(Path(read(W/'editor01/plan.json')['profile'])/k,h)
    for k,h in read(W/'editor01-profile/launch.json')['inputs'].items():pin(Path(k),h)
    study=W/'study04'
    assert read(study/'exit.json')['code']==0 and read(study/'exit.json')['freeMiB']>1260
    for k,h in read(study/'start.json')['inputs'].items():pin(Path(k),h)
    live=read(study/'live.json')
    pin(study/'received.csv',live['series'])
    for k,h in live['hashes'].items():pin(study/(k+'.half'),h)
    for k,h in read(study/'isolation.json')['readbacks'].items():pin(study/k,h)
    for row in read(study/'motion.json')['records']:
        pin(study/(str(row['shot'])+'.rgba'),row['sha'])
        pin(study/(str(row['shot'])+'.vp'),row['project'])
    for item in read(W/'capture01/captures.json')['chunks']:pin(W/'capture01'/item['file'],item['sha'])
    for folder,name in [('filter01','radiance.bin'),('mask01','window.bin')]:
        pin(W/folder/name,read(W/folder/'measure.json')['sha'])
    for label in ['bistro01','receivers01','gltest03']:
        cost=read(W/label/'cost.json')
        assert cost['code']==0 and cost['minimum']['device']>1260
        for k,h in read(W/label/'job.json')['files'].items():pin(Path(k),h)
    viewer=read(W/'viewer02.json')
    pin(HERE/'review.html',viewer['page'])
    pin(W/'viewer02.png',viewer['screenshot'])
    assert len(viewer['cases'])==19
    print('Editor, diagnostic, compatibility and capture inputs verified',flush=True)
    others=git('ls-files','--others','--exclude-standard','-z').split(b'\0')[:-1]
    old=sorted(k for k in others if not k.startswith(b'tools/sponza_gameplay/g3/') and k!=REPORT.relative_to(ROOT).as_posix().encode())
    assert len(old)==entry['untracked'] and digest(b'\0'.join(old))==entry['originalPaths']
    assert not git('diff','--cached','--name-only')
    direct=[(REPORT.parent/p).resolve() for p in links]
    records={p.relative_to(ROOT).as_posix():sha(p) for p in direct if p!=RESULT and p.is_file()}
    result=dict(utc=datetime.datetime.now(datetime.timezone.utc).isoformat(),head=BASE,tag=TAG,worktrees=worktrees,
       original=original,preservedChanges=entry['modified'],preexistingPaths=len(old),tools=tools,build=build,
       production=sources['sources'],releaseCount=len(files),installed=checked,shared=len(m['shared']),q6=len(runtime),
       editorInputs=len(a['evidence']),preferences=a['settings'],viewer=viewer['page'],review=sha(REPORT),linked=records,
       cleanup=sha(W/'retire-g3cache.json'),allocatedReclaimed=removal['allocation'],beforeCheck=start,
       diskFree=shutil.disk_usage('C:/').free,board=subprocess.check_output(
           ['nvidia-smi','--query-gpu=memory.free','--format=csv,noheader']).decode().strip())
    assert result['diskFree']>40<<30
    if not RESULT.exists():put(RESULT,result)
    else:
        saved=read(RESULT)
        for k,v in result.items():
            if k not in ['utc','beforeCheck','diskFree','board']:assert saved[k]==v,k
    print('PASS',result['diskFree'],result['board'],result['review'],flush=True)

if __name__=='__main__':verify()
