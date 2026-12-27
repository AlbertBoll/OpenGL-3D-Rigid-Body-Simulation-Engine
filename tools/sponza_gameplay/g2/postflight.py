"""Re-read the delivered scene, exact G1 recovery, solver and unaffected project members after cleanup."""
import zipfile,subprocess
from bind import *
from layout_input import blocks
from preserve import BACKUP

def verified_install(pack,probe,build,install):
    previous=read(W/install/'manifest.json')
    if previous['build']==build:
        run('verify',pack,probe,build,install)
        return
    # The display profile was specialized after the first timed run.
    # Require exact historical sources and products as well as the new build.
    assert (pack,probe,previous['build'],build,install)==('package01','gltest02','build02','build03','install01')
    old=read(W/'post01/integrity.json')
    pin(W/install/'installed.json',old['install'])
    pin(W/install/'manifest.json',old['manifest'])
    assert read(W/install/'installed.json')['identity']==old['manifest']
    assert read(W/install/'installed.json')['current']==old['scene']==sha(scene)
    pin(W/install/'G1.gescene',SCENE_PIN)
    assert not scene.with_name(scene.name+'.gameplay-g2.stage').exists()
    archive=read(W/'preprofile/record.json')
    pin(W/'post01/integrity.json',archive['post'])
    pin(W/'preprofile/release02.zip',archive['zip'])
    with zipfile.ZipFile(W/'preprofile/release02.zip') as z:
        assert {name:digest(z.read(name)) for name in z.namelist()}==archive['items']
    pin(W/'build02/result.json',previous['release'])
    pin(W/'build02/products.json',old['products'])
    pin(W/'build02/input.json',read(W/'build02/result.json')['inputs'])
    for k,h in {**read(W/'build02/input.json')['sources'],**read(W/'build02/products.json')}.items():
        path=Path(k).as_posix()
        if path in archive['items']:assert archive['items'][path]==h
        else:pin(ROOT/k,h)
    current,original=package_check(pack,probe,build,True)
    assert current==dict(previous,build=build,release=sha(W/build/'result.json'))
    assert original==(W/install/'G1.gescene').read_bytes()

def check(pack,probe,build,install,editor,comparison,out):
    assert all(s.isalnum() for s in (pack,probe,build,install,editor,comparison,out))
    assert out.startswith('post') and not (W/out).exists()
    verified_install(pack,probe,build,install)
    base=read(G1/'baseline.json')
    manifest=read(W/install/'manifest.json')
    membership={x.relative_to(SHOW).as_posix() for x in SHOW.rglob('*') if x.is_file()}
    assert membership==set(base['existing'])|set(manifest['files']),membership^(set(base['existing'])|set(manifest['files']))
    original=read(W/'entry.json')
    for rel,h in original['original'].items():pin(ROOT/rel,h)
    for k,h in base['paths'].items():
        p=Path(k)
        if p.is_relative_to(g.RELEASE):p=BACKUP/p.relative_to(ROOT)
        pin(p,h)
    for k,h in read(BACKUP/'entry.json').items():pin(BACKUP/k,h)
    for k,h in read(G1/'inventory/bistro.json')['files'].items():pin(SHOW/k[10:],h)
    with zipfile.ZipFile(G1/original['archive']['path']) as z:
        assert z.testzip() is None and {n:digest(z.read(n)) for n in z.namelist()}==read(G1/'package3/manifest.json')['files']
    prior=blocks()
    print('Verified original G1, protected project and Day',prior,flush=True)
    rec=read(W/pack/'package.json')
    solved={}
    for k,h in rec['results'].items():
        result=W/k/'result.json'
        pin(result,h)
        stats=read(result)
        pin(W/k/'sites.npy',stats['sites'])
        pin(W/k/'plan.json',stats['plan'])
        pos=0
        n=0
        body=hashlib.sha256()
        for part in stats['segments'].split('+'):
            p=W/part
            for fn,expected in stats['records'][part].items():pin(p/fn,expected)
            with (p/'timing.csv').open() as fp:
                import csv
                for row in csv.DictReader(fp):
                    assert int(row['first'])==pos
                    b=(p/(str(pos)+'.f32')).read_bytes()
                    count=int(row['count'])
                    assert len(b)==count*120 and digest(b)==row['sha256']
                    body.update(b);pos+=count;n+=1
        assert pos==stats['count'] and body.hexdigest()==stats['solved'] and n==stats['blocks']
        solved[k]=dict(count=pos,blocks=n,sha256=body.hexdigest(),inputs=h)
        print('Verified',k,pos,n,flush=True)
    for k,folder,proof in [('additional','averages','assessment'),('variance','bandmean','band')]:
        pin(W/k/'plan.json',rec[k])
        pin(W/k/'origins.npz',read(W/k/'plan.json')['origins'])
        evaluation=W/folder/'assessment.json'
        pin(evaluation,rec[proof])
        assert read(evaluation)['plan']==rec[k] and read(evaluation)['solver']==rec['results'][k]
        pin(W/folder/'holdout.npz',read(evaluation)['assessment'])
        for part in ('baseflow','cellplan','coverflow','planes'):
            r=read(W/folder/part/'result.json')['supplement']
            assert r['proof']==rec[proof] and r['record']==rec['results'][part]
            pin(W/folder/part/'averages.npz',r['averages'])
    pin(W/'spread/plan.json',rec['spread'])
    pin(W/'spread/origins.npz',read(W/'spread/plan.json')['origins'])
    pin(W/'refined/assessment.json',rec['refined'])
    refined=read(W/'refined/assessment.json')
    assert refined['plan']==rec['spread'] and refined['solver']==rec['results']['spread']
    pin(W/'refined/averages.npz',refined['assessment'])
    closing={}
    if pack=='package02':
        pin(W/'package01/package.json',rec['earlier'])
        assert set(rec['tails'])=={'priority','microextra'}
        for name,h in rec['tails'].items():
            d=W/'tailscores'/name
            pin(d/'assessment.json',h)
            r=read(d/'assessment.json')
            assert r['plan']==sha(W/name/'plan.json') and r['solver']==rec['results'][name]
            pin(W/name/'origins.npz',read(W/name/'plan.json')['origins'])
            pin(d/'averages.npz',r['assessment'])
        last=W/'lastpass'
        pin(last/'assessment.json',rec['finalAssessment'])
        final=read(last/'assessment.json')
        assert final['plan']==sha(last/'plan.json') and final['solver']==rec['results']['lastpass']
        pin(last/'origins.npz',read(last/'plan.json')['origins'])
        pin(W/'remaining/plan.json',read(last/'plan.json')['supersedes'])
        assert final['residual']==0 and final['final']<final['initial']
        assert read(W/'decode02/signal.json')['package']==sha(W/pack/'package.json')
        assert read(W/'decode02/local.json')['decode']==sha(W/'decode02/signal.json')
        assert sum(v['blocks'] for v in solved.values())==1933
        assert sum(v['count'] for v in solved.values())*2048==sum(rec['generation'][k] for k in ('initial','additional','excludedHoldouts'))
        audit=read(W/'audit03/editor03.json')
        assert editor=='editor03' and audit['through']==sha(W/editor/'timings.json')
        assert not audit['providers'] and audit['boardMinimum']>1260
        for rel,h in audit['evidence'].items():pin(W/editor/rel,h)
        zero=read(W/'decode02/zeros.json')
        assert zero['package']==sha(W/pack/'package.json') and zero['threshold']==1e-5
        assert all(not r['blackLitAboveThreshold'] and not r['aboveThresholdToBlack'] for r in zero['results'].values())
        flight=read(W/'audit04/flight.json')
        pin(HERE/'flight_check.py',flight['driver'])
        pin(W/'editor04/timings.json',flight['evidence']['timings.json'])
        assert flight['original']==audit['through'] and min(flight['free'].values())>1260
        assert flight['conditions']['preferencesRestored'] and flight['conditions']['clean']
        assert read(W/'editor04-profile/restored.json')==read(W/(editor+'-profile')/'restored.json')
        for rel,h in flight['evidence'].items():pin(W/'editor04'/rel,h)
        for name,r in flight['comparison'].items():pin(W/'editor01'/(name+'.png'),r['prior'])
        for name,r in flight['changes'].items():
            if name.endswith('-moving'):assert len(r['opaqueItemsDraws'])>1
        bistro=read(W/'bistro01/cost.json')
        assert not bistro['stop'] and bistro['code']==0 and bistro['minimum']['device']>1260
        for file,h in read(W/'bistro01/job.json')['files'].items():pin(Path(file),h)
        assert 'released live 0' in (W/'bistro01/console.log').read_text()
        cleanup=read(W/'cleanup.json')
        for filename,h in cleanup['ledger'].items():pin(W/filename,h)
        for filename,h in cleanup['archiveProof'].items():pin(HERE/filename,h)
        for folder in ('placement-deltas','provisional'):
            for path,r in cleanup[folder].items():pin(W/path,r['sha256'])
        assert cleanup['net']==sum(cleanup['categories'].values())-sum(cleanup['debits'].values())
        closing={k:sha(W/k) for k in ('audit03/editor03.json','audit04/flight.json','bistro01/job.json',
                 'bistro01/console.log','bistro01/cost.json','decode02/zeros.json','decode02/local.json',
                 'decode02/signal.json','cleanup.json','package02/package.json')}
    summary=read(W/comparison/'comparison.json')
    assert summary['editor']==editor and len(summary['views'])==6
    names={'Moon Court':'court','Silk Arcade':'silk','Lion relief':'lion','Floor lanterns':'floor',
           'Hanging lanterns':'hanging','Grazing paving':'grazing'}
    for title,tag in names.items():
        r=summary['views'][title]
        pin(G1/'finalEditor'/(tag+'.png'),r['g1'])
        pin(W/editor/(tag+'.png'),r['g2'])
        pin(W/summary.get('controls',comparison)/(tag+'-control.png'),r['render'])
    pref=W/(editor+'-profile')
    assert read(pref/'restored.json')==read(pref/'launch.json')['prefs']
    for k,h in read(pref/'restored.json').items():pin(Path(os.environ['LOCALAPPDATA'])/'GEngine/Editor'/k,h)
    roots=subprocess.check_output(['git','-c','safe.directory='+ROOT.as_posix(),'worktree','list','--porcelain'],cwd=ROOT).decode()
    report=dict(install=sha(W/install/'installed.json'),project=sha(PROJECT),sandbox=read(PROJECT.with_suffix('.geproject.editor.json'))['startupSandbox'],
              manifest=sha(W/install/'manifest.json'),scene=sha(scene),preview=sha(SHOW/PROBES),depth=sha(SHOW/DEPTH),
              release=sha(g.EDITOR),products=sha(W/build/'products.json'),old=len(base['existing']),all=len(membership),
              protected=len(base['paths']),G1files=original['archive']['count'],G1backup=len(original['release']),
              shared=len(manifest['shared']),Day=prior,solver=solved,comparison=sha(W/comparison/'comparison.json'),
              worktrees=roots.strip().split('\n\n'),free=g.room(),code=sha(Path(__file__)))
    if closing:report['closeout']=closing
    put(W/out/'integrity.json',report)
    print({k:v for k,v in report.items() if k not in ('solver','worktrees')})
if __name__=='__main__':check(*sys.argv[1:])
