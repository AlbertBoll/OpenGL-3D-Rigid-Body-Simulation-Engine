"""C: closeout, limited to reproducible outputs of this integration. Audit by default."""
from pathlib import Path
from collections import Counter
import csv,hashlib,sys,json,subprocess,re,psutil
from verify import ROOT,W,EDITOR,MAIN,SCENE,load,sha
sys.path.insert(0,str(ROOT/'logs/pre_editor/retirement-20261222'))
from inventory import actual,room

INT=ROOT/'bin-int/DayCinematic'
CACHE=W/'prefs'
def safe(p):
    assert ROOT in p.parents and p.resolve(strict=True)==p
    cur=p
    while cur!=ROOT:
        assert not cur.lstat().st_file_attributes&1024,cur
        cur=cur.parent
    return p

def identity(p):
    s=safe(p).stat()
    assert p.is_file()
    a,n,links=actual(p)
    assert links==s.st_nlink==1 and n==s.st_size and s.st_ino
    return (s.st_ino,n,s.st_mtime_ns,a)

def guard():
    for p in psutil.process_iter(['name']):
        name=(p.info['name'] or '').lower()
        assert not name.startswith(('gengineeditor','blender','resident','worker.exe','msbuild.exe','cl.exe','link.exe')),name
    return room()

def untracked(roots):
    arguments=[p.relative_to(ROOT).as_posix() for p in roots]
    tracked=subprocess.check_output(['git','-c','safe.directory='+ROOT.as_posix(),'ls-files','--',*arguments])
    assert not tracked,tracked[:300]

def inputs(doc):
    for path,key in [(EDITOR,'exe'),(MAIN,'project'),(SCENE,'scene'),(W/doc['qual']/'results.json','summary')]:
        assert sha(path)==doc[key]

def plan():
    roots=[]
    items={}
    def include(cat,p):
        assert p not in items
        items[p]=(cat,identity(p))
    for d,pattern in [('DerivedTextures-v1','gdt'),('DerivedMeshes-v1','gdm'),('ShaderPrograms/v1','gegl')]:
        folder=safe(CACHE/d)
        roots.append(folder)
        for p in folder.iterdir():
            if re.fullmatch(r'[a-f0-9]{64}\.'+pattern,p.name):include('private Editor '+pattern,p)
    roots.extend([INT,W/'optix-cache'])
    for p in safe(INT).rglob('*'):
        if p.is_file() and p.suffix in ('.pch','.obj','.tlog','.recipe','.lastbuildstate'):
            include('MSVC intermediates',p)
    for p in safe(W/'optix-cache').iterdir():
        if p.name in ('optix7cache.db','optix7cache.db-wal','optix7cache.db-shm'):
            include('OptiX cache',p)
    # The concatenations are exact copies of complete numbered blocks.
    # Keep all hashes, source data, solver output and final coefficients.
    duplicates={}
    for r in W.glob('*/result.json'):
        rec=load(r)
        if not ('segments' in rec and 'solved' in rec):continue
        blob=r.parent/'solved.bin'
        ident=identity(blob) if blob.exists() else None
        h=hashlib.sha256()
        offset=0
        for key in rec['segments'].split('+'):
            assert re.fullmatch('[a-z]+[0-9]+',key)
            run=safe(W/key)
            roots.append(run)
            meta=load(run/'start.json')
            assert meta['first']==offset and meta['plan']==rec['job']
            assert sha(run/'timing.csv')==rec['timing'][key]
            with (run/'timing.csv').open() as f:
                for b in csv.DictReader(f):
                    assert int(b['first'])==offset
                    data=safe(run/(str(offset)+'.f32')).read_bytes()
                    assert hashlib.sha256(data).hexdigest()==b['sha256'] and len(data)==120*int(b['count'])
                    h.update(data)
                    offset+=int(b['count'])
            if (run/'done.json').exists() and load(run/'cost.json')['code']==0:
                # Per-block custom camera ray tables are derived from the
                # retained sites and recorded RNG state. Keep radiance.exr.
                for p in run.glob('frames-*.exr'):
                    if re.fullmatch(r'frames-\d+\.exr',p.name):include('Cycles camera tables',p)
                for p in (run/'TEMP').glob('*.oso'):
                    if re.fullmatch(r'tmp\w+\.oso',p.name):include('OSL compiler objects',p)
        assert offset==rec['count'] and h.hexdigest()==rec['solved']
        if ident:
            assert sha(blob)==h.hexdigest() and identity(blob)==ident
            duplicates[str(blob.relative_to(ROOT))]=dict(hash=h.hexdigest(),segments=rec['segments'],bytes=offset*120)
            roots.append(blob)
            include('verified duplicate solve streams',blob)
    assert len(set(i[0] for _,i in items.values()))==len(items)
    untracked(roots)
    return roots,items,duplicates

def main(label,action='audit'):
    assert __debug__ and Path.cwd()==ROOT and action in ('audit','apply')
    assert label.isalnum()
    guard()
    doc=load(W/(label+'.json'))
    inputs(doc)
    roots,items,copies=plan()
    before=guard()
    counted=Counter()
    for cat,ident in items.values():counted[cat]+=ident[-1]
    print('C: before',before,'eligible',len(items),dict(counted),flush=True)
    if action!='apply' or not items:return
    report=W/'cleanup.json'
    assert not report.exists()
    inputs(doc)
    guard()
    untracked(roots)
    for f,(_,expected) in items.items():assert identity(f)==expected
    freed=Counter()
    for f,(cat,expected) in items.items():
        assert identity(f)==expected
        f.unlink()
        assert not f.exists()
        freed[cat]+=expected[-1]
    finish=guard()
    assert freed==counted
    inputs(doc)
    result=dict(check=label,entry=load(W/'entry.json')['diskEntry'],before=before,after=finish,
                allocation=sum(freed.values()),files=len(items),categories=freed,duplicates=copies)
    with report.open('x') as fp:json.dump(result,fp,indent=2)
    print(result,flush=True)
if __name__=='__main__':main(*sys.argv[1:])
