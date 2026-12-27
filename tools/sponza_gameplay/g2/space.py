"""G2 private allocation accounting. No writes to historical trees or shared assets."""
import sys,os,subprocess,re,json,shutil,hashlib,csv
from pathlib import Path
from collections import Counter
HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
W=ROOT/'logs/pre_editor/gameplay-g2'
sys.path.insert(0,str(ROOT/'tools/cinematic_day'))
from closeout import identity,untracked,guard,load,sha,safe
assert __debug__ and ROOT==Path('C:/dev/GEngine-pre-editor') and ROOT==Path.cwd() and safe(W)
MiB=1<<20

def write(path,data):
    assert path.parent==W
    with path.open('x') as f:json.dump(data,f,indent=1)

def compress(key,*folders):
    # NTFS compression is lossless. Test all bytes before and after, including library backup.
    assert key.isalnum()
    dest=W/('allocation-'+key+'.json')
    assert not dest.exists()
    prior=guard()
    untracked([W])
    files=[]
    for folder in folders:
        assert re.fullmatch('[a-z0-9-]+',folder)
        d=safe(W/folder)
        if (d/'job.json').exists() and load(d/'cost.json')['code']!=0:
            assert folder in ('secondary2-clearance','secondary2-clearance2')
            assert all(sha(d/k)==v[1] for k,v in load(d/'preserved.json').items())
        for f in d.rglob('*'):
            if not f.is_file() or f.suffix not in ('.lib','.exe','.npy','.f32','.bin') or f.stat().st_size<MiB:continue
            if f.stat().st_file_attributes&2048:continue
            files.append(f)
    before={f:(identity(f),sha(f)) for f in files}
    assert len(set(i[0] for (i,h) in before.values()))==len(files)
    report={}
    for j in range(0,len(files),15):
        batch=files[j:j+15]
        guard()
        for f in batch:assert identity(f)==before[f][0]
        result=subprocess.run(['compact.exe','/C','/Q',*map(str,batch)],capture_output=True,creationflags=subprocess.CREATE_NO_WINDOW)
        for f in batch:
            k,h=before[f]
            cur=identity(f)
            assert k[:2]==cur[:2] and h==sha(f)
            report[f.relative_to(W).as_posix()]=dict(before=k,after=cur,sha256=h)
        if result.returncode:print(result.stdout,result.stderr,flush=True);break
    recovered=sum(i['before'][-1]-i['after'][-1] for i in report.values())
    print(key,len(report),recovered,'bytes saved, free',guard(),flush=True)
    write(dest,dict(before=prior,after=guard(),savings=recovered,files=report))

def retire(key,files,apply):
    assert key.isalnum()
    dest=W/('retire-'+key+'.json')
    assert not dest.exists()
    untracked([W])
    old=guard()
    report={}
    counted=Counter()
    seen=set()
    for path,kind,digest in files:
        assert path.is_relative_to(W) and path.resolve()==path
        k=identity(path)
        assert k[0] not in seen and sha(path)==digest
        seen.add(k[0])
        rel=path.relative_to(W).as_posix()
        report[rel]=dict(identity=k,sha256=digest,kind=kind)
        counted[kind]+=k[-1]
    print('Eligible',len(seen),counted,'free',old,flush=True)
    if not apply or not report:return
    untracked([W])
    guard()
    for name,r in report.items():assert identity(W/name)==r['identity']
    for name,r in report.items():
        path=W/name
        assert identity(path)==r['identity']
        path.unlink()
        assert not path.exists()
    now=guard()
    write(dest,dict(before=old,after=now,allocation=sum(counted.values()),categories=counted,files=report))
    print('Removed allocated bytes',sum(counted.values()),'free',now,flush=True)

def layout():
    shape=load(W/'topology/structure.json')
    assert shape['stages']==sha(W/'topology/stages.json')
    assert all(sha(W/'topology'/k)==h for k,h in shape['files'].items())
    assert all(sha(W/k/'sites.npy')==load(W/k/'plan.json')['sites'] for k in ('cellplan','baseplan','planes'))
    assert shape['direct']==sha(W/'secondary2/direct.bin')
    assert load(W/'cellplan/plan.json')['layout']==load(W/'baseplan/plan.json')['layout']==sha(W/'topology/structure.json')
    # Never release the source geometry, final topology, signed sites, stencils,
    # measured coverage, solver blocks, failure records or G1/Day inputs.
    stages=load(W/'topology/stages.json')
    for name,parts in {
        'regions':'sites.bin roots.bin nodes.bin','rowners':'owners.bin sites.npy',
        'residual':'risk.bin','rlift':'risk.bin','rvolume':'risk.bin states.bin used.bin',
        'rescue':'sites.bin roots.bin nodes.bin prior.bin','cells':'prior.bin sites.bin',
        'powners':'sites.npy owners.bin','fowners':'sites.npy owners.bin',
        'geoidx':'mesh.bin','secondary2':'samples.bin',
        'psupport':'faces.bin','fsupport':'faces.bin',
        'pchecked':'risk.bin states.bin used.bin','fchecked':'risk.bin states.bin used.bin',
        'triangulate':'panels/mesh.bin facets/mesh.bin'
    }.items():
        folder=W/name
        assert sha(folder/'outputs.json')==stages[name] and load(folder/'cost.json')['code']==0
        expected=load(folder/'outputs.json')
        for item in parts.split():
            p=W/item if name=='triangulate' else folder/item
            yield p,'completed receiver intermediates',expected[p.relative_to(W).as_posix()]
    for name in ['query.bin','pixels.bin']:
        yield W/'query01'/name,'verified duplicate query',sha(W/'query02'/name)
    for name in ('draws.json','stages.json','tree.bin','prefix.bin','suffix.bin','tail.bin','linear.bin'):
        yield W/'topology-pre-record'/name,'verified duplicate topology',sha(W/'topology'/name)

def packed():
    # Every byte of the superseded tree can be reconstructed from v4.
    # Preserve both descriptors, the complete packed representation, the
    # receiver plans and all solver and validation data.
    import numpy as np
    proof=load(W/'support02/summary.json')
    assert proof['paths']==1152354 and not proof['failedSegments'] and not proof['failedReceivers']
    first=load(W/'topology/structure.json')
    last=load(W/'complete/structure.json')
    assert last['initial']==sha(W/'topology/structure.json') and last['tree'][11]==4
    for k,h in last['files'].items():assert sha(W/('complete' if k=='tree.bin' else 'topology')/k)==h
    for k in ['planes','cellplan','baseplan','baseflow','coverflow','microplan']:
        assert sha(W/k/'sites.npy')==load(W/k/'plan.json')['sites']
    mem=np.memmap(W/'complete/tree.bin','<u4','r')
    digest=hashlib.sha256(np.array(first['tree'],'<u4').tobytes())
    digest.update(mem[16:first['tree'][9]])
    begin=last['tree'][9]
    digest.update(mem[begin:begin+first['tree'][4]*3])
    assert digest.hexdigest()==first['files']['tree.bin']
    yield W/'topology/tree.bin','superseded packed tree',digest.hexdigest()
    stages=load(W/'topology/stages.json')
    assert first['stages']==sha(W/'topology/stages.json')
    for d,parts in [('ddomains',['patches.bin']),('grid',['grid.bin']),('cells',['nodes.bin','roots.bin'])]:
        assert stages[d]==sha(W/d/'outputs.json') and load(W/d/'cost.json')['code']==0
        for name in parts:
            yield W/d/name,'completed receiver intermediates',load(W/d/'outputs.json')[d+'/'+name]

def compact_files(key,items):
    dest=W/('allocation-'+key+'.json')
    assert key.isalnum() and not dest.exists()
    prior=guard()
    untracked(items)
    report={}
    for f in items:
        before=identity(f)
        h=sha(f)
        assert before==identity(f)
        if not f.stat().st_file_attributes&2048:
            subprocess.run(['compact.exe','/C','/Q',str(f)],check=True,capture_output=True,creationflags=subprocess.CREATE_NO_WINDOW)
        after=identity(f)
        assert before[:2]==after[:2] and h==sha(f)
        report[f.relative_to(ROOT).as_posix()]=dict(before=before,after=after,sha256=h)
    recovered=sum(i['before'][-1]-i['after'][-1] for i in report.values())
    print(key,'savings',recovered,'free',guard(),flush=True)
    write(dest,dict(before=prior,after=guard(),savings=recovered,files=report))

def scratch(probe):
    assert probe.startswith('gltest') and probe.isalnum()
    assert load(W/probe/'cost.json')['code']==0 and 'zero retained bytes' in (W/probe/'console.log').read_text()
    files=load(W/probe/'job.json')['files']
    info=load(W/'scratch/allocation.json')
    for k in ('gelm','gehf'):
        p=W/'scratch'/('Sponza Night Gameplay.'+k)
        assert info[k]==files[str(p)]
        yield p,'zero-filled storage test',info[k]

def transient(part):
    assert re.fullmatch('[a-z]+[0-9]+',part)
    d=W/part
    assert load(d/'cost.json')['code']==0
    if (d/'start.json').exists():
        cfg=load(d/'start.json')
        status=load(d/'complete.json')
        assert status['blocks']==sha(d/'timing.csv') and status['end']==sha(d/'done.json')
        offset=cfg['first']
        with (d/'timing.csv').open() as f:
            for row in csv.DictReader(f):
                p=d/(str(offset)+'.f32')
                assert int(row['first'])==offset and p.stat().st_size==120*int(row['count']) and sha(p)==row['sha256']
                offset+=int(row['count'])
        assert offset==cfg['until'] and cfg['sites']==sha(W/cfg['plan']/'sites.npy')
    else:assert (d/'pilot.json').exists() and load(d/'pilot.json')['sites']==8192
    for p in d.glob('frames-*.exr'):
        if re.fullmatch(r'frames-\d+\.exr',p.name):yield p,'Cycles camera tables',sha(p)
    for p in (d/'TEMP').glob('*.oso'):
        if re.fullmatch(r'tmp\w+\.oso',p.name):yield p,'OSL compiler objects',sha(p)

if __name__=='__main__':
    if sys.argv[1]=='pch':
        compact_files(sys.argv[2],[ROOT/'bin-int/Development/Release/GEngine/GEngine.pch'])
    elif sys.argv[1] in ('layout','scratch','transient','packed'):
        name,key,action,*args=sys.argv[1:]
        assert action in ('audit','apply')
        retire(key,dict(layout=layout,scratch=scratch,transient=transient,packed=packed)[name](*args),action=='apply')
        if name=='transient' and action=='apply':
            compact_files('log'+key,[W/args[0]/'console.log'])
    else:compress(*sys.argv[1:])
