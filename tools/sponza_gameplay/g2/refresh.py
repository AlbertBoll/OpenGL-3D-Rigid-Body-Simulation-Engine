"""Replace just the two G2-owned directory entries under closed Editor and switch scene last.
No writes through existing shared files. The previous G2 pair and the G1 descriptor remain recoverable."""
from postflight import *
import streams
PACK='package02'
TEST='gltest03'
BUILD='build03'
INSTALL='install02'
FIRST='package01'
READY=W/INSTALL/'installed.json'
MANIFEST_NEW=W/INSTALL/'manifest.json'

def verify_first():
    import backing
    backing.mount(streams,FIRST)
    verified_install(FIRST,'gltest02',BUILD,'install01')
    pin(W/'post02/integrity.json','8d9356cbfc9a2c51374637a7ef3c17ec42c44f4fab64e16b6fd90f7cb3b41f10')
    pin(scene,read(W/'post02/integrity.json')['scene'])
    pin(g.EDITOR,read(W/'post02/integrity.json')['release'])
    assert not READY.exists()

def probe():
    verify_first()
    def original_and_installed():
        cfg,source=current(False)
        pin(W/'install01/G1.gescene',source['scene'])
        pin(scene,read(W/'install01/installed.json')['current'])
        return cfg,source
    streams.current=original_and_installed
    streams.probe(TEST,'probebuild03',PACK)

def record():
    verify_first()
    prior=read(W/'install01/manifest.json')
    new=read(W/PACK/'package.json')
    archived=read(W/FIRST/'package.json')
    assert new['earlier']==prior['record']==sha(W/FIRST/'package.json')
    for k in ('config','source','driver','baseBytes','highBytes','inputs','rig','archive','additional','assessment',
              'variance','band','spread','refined'):
        assert new[k]==archived[k]
    for k,h in new['code'].items():pin(Path(k),h)
    for k,h in new['results'].items():pin(W/k/'result.json',h)
    assert set(new['results'])==set(archived['results'])|{'priority','microextra','lastpass'} and set(new['tails'])=={'priority','microextra'}
    pin(W/'lastpass/assessment.json',new['finalAssessment'])
    last=read(W/'lastpass/assessment.json')
    assert last['final']<last['initial'] and last['solver']==new['results']['lastpass']
    for k,h in new['tails'].items():
        proof=W/'tailscores'/k/'assessment.json'
        pin(proof,h)
        a=read(proof)
        assert a['plan']==sha(W/k/'plan.json') and a['solver']==new['results'][k]
        pin(proof.parent/'averages.npz',a['assessment'])
        assert all(v['finalMAE']<v['initialMAE'] for v in a['groups'].values())
    costs=read(W/TEST/'cost.json')
    assert not costs['code'] and not costs['stop'] and costs['minimum']['device']>1260
    assert costs['minimum']['disk']>35<<30 and costs['boardSamples']>5
    assert 'zero retained bytes' in (W/TEST/'console.log').read_text()
    pins=read(W/TEST/'job.json')['files']
    pin(SHOW/DEPTH,pins[str(SHOW/DEPTH)])
    files=dict(prior['files'])
    pin(W/PACK/'bound.gescene',new['scene'])
    desc=read(W/PACK/'bound.gescene')
    assert desc['view'].pop('directionalLightmap')==dict(uri='project://'+(folder/BASE).as_posix(),sha256=new['gelm'])
    assert desc['view'].pop('lightingSha256')==new['body'] and desc['view'].pop('lightingQuality')=='High Fidelity'
    assert desc==read(G/'input.gescene')
    files[prior['scene']]=new['scene']
    for n,k in [(BASE,'gelm'),(HIGH,'gehf')]:
        src=W/PACK/n
        old=W/FIRST/n
        assert src.resolve()==src and src.stat().st_nlink==1 and not src.stat().st_file_attributes&1024
        assert src.stat().st_dev==old.stat().st_dev and src.stat().st_size==old.stat().st_size
        assert old.samefile(directory/n) and old.stat().st_nlink==2
        pin(src,new[k])
        assert new[k]==pins[str(src)] and new[k]!=archived[k]
        files[(folder/n).as_posix()]=new[k]
    with (W/PACK/HIGH).open('rb') as f:
        assert f.read(40)==b'GEHF0001'+bytes.fromhex(new['gelm'])
        f.seek(-32,2)
        assert f.read().hex()==new['body']
    return dict(prior,build=BUILD,release=sha(W/BUILD/'result.json'),charges=sha(W/TEST/'charges.csv'),
                files=files,test=TEST,record=sha(W/PACK/'package.json'),package=PACK)

def change(mode):
    assert mode in ('audit','apply')
    check=record()
    files=check['files']
    before=read(W/'install01/manifest.json')['files']
    targets=[directory/BASE,directory/HIGH,scene]
    tmp={p:p.with_name(p.name+'.gameplay-g2-next.stage') for p in targets}
    for p,f in tmp.items():assert f.parent==p.parent and not os.path.lexists(f) and f.resolve()==f
    assert not (W/INSTALL).exists()
    print('New scene',files[SCENE.as_posix()],'checked',len(files),len(check['shared']),flush=True)
    if mode=='audit':return
    (W/INSTALL).mkdir()
    put(MANIFEST_NEW,check)
    put(W/INSTALL/'G1.gescene',(W/'install01/G1.gescene').read_bytes())
    pin(W/INSTALL/'G1.gescene',SCENE_PIN)
    put(W/INSTALL/'prior.json',dict(previous=sha(W/'install01/installed.json'),old=sha(W/FIRST/'package.json'),
              post=sha(W/'post02/integrity.json'),driver=sha(Path(__file__)),checks=sha(W/TEST/'cost.json')))
    closed()
    for p,f in tmp.items():
        if p==scene:
            with f.open('xb') as fp:
                fp.write((W/PACK/'bound.gescene').read_bytes())
                fp.flush()
                os.fsync(fp.fileno())
            assert f.stat().st_nlink==1
        else:
            assert (W/PACK/p.name).stat().st_nlink==1
            os.link(W/PACK/p.name,f)
            assert f.samefile(W/PACK/p.name) and f.stat().st_nlink==2
        pin(f,files[p.relative_to(SHOW).as_posix()])
    for p in targets:
        pin(p,before[p.relative_to(SHOW).as_posix()])
        if p!=scene:assert p.samefile(W/FIRST/p.name) and p.stat().st_nlink==2
    closed()
    for p,f in tmp.items():
        rel=p.relative_to(SHOW).as_posix()
        pin(p,before[rel])
        if p!=scene:assert p.samefile(W/FIRST/p.name) and p.stat().st_nlink==2
        os.replace(f,p)
        assert not f.exists()
        pin(p,files[rel])
        if p!=scene:assert p.samefile(W/PACK/p.name) and (W/FIRST/p.name).stat().st_nlink==1
    assert package_check(PACK,TEST,BUILD,True)[0]==check==read(MANIFEST_NEW)
    put(READY,dict(identity=sha(MANIFEST_NEW),current=sha(scene),free=g.room(),
                   time=datetime.datetime.now(datetime.timezone.utc).isoformat()))
    print('Verified',scene,read(READY),flush=True)
if __name__=='__main__':
    if sys.argv[1:]==['probe']:probe()
    else:change(*sys.argv[1:])
