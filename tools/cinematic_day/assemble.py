"""Write authenticated GELM0005, GEHF layout 3 and keyed GERV v2. Bind only a complete set."""
from field import *
from pack import format_sh
from common import unit
import os,shutil,json

PROJECT=ROOT/'runtime/DayCinematic'
SCENE=PROJECT/'Assets/Scenes/Sponza Day Cinematic.gescene'
STEM='Day Cinematic'
BASE=STEM+'.gelm'
HIGH=STEM+'.gehf'
DEPTH=STEM+'.gerv'

def base(path,cfg,proof,detailed,separate):
    # Reuse the solved single-leaf answers, never the lighting of a different draw.
    from spatial import directory
    seq=np.memmap(W/cfg['secondary']/'direct.bin','<u4','r').reshape(-1,2)
    assert sha(W/cfg['secondary']/'direct.bin')==cfg['direct']
    cells,positions=solved(detailed)
    extra,additional=solved(separate)
    assert read(W/detailed/'result.json')['sites']==read(W/'cellplan/plan.json')['sites']
    assert read(W/separate/'result.json')['sites']==read(W/'baseplan/plan.json')['sites']
    index=directory(N,seq[:,0])
    w=cfg['width'];h=cfg['height']
    direct=np.empty((len(index),3),'<u4')
    direct[:,0]=index[:,0]
    direct[:,1]=index[:,0]
    direct[:,2]=index[:,1]+len(index)-16
    assert direct[0,2]==direct.size and cfg['offset']==direct.size+len(seq)
    planes=np.zeros((3,w*h,2),'<u4')
    for i in range(0,len(seq),32768):
        sl=slice(i,min(len(seq),i+32768))
        which=seq[sl,1]
        values=np.empty((len(which),6),'<u4')
        for use,data,p in [(which<2**31,cells,positions),(which>=2**31,extra,additional)]:
            x=which[use]&np.uint32(0x7fffffff)
            if len(x):
                values[use]=format_sh(data[x,:27].reshape(-1,9,3).astype(float),unit(p[x,3:].astype(float)),'compact')
        planes[:,sl,:]=values.reshape(-1,3,2).transpose(1,0,2)
    source=(geo/'input.gescene').read_bytes()
    with path.open('xb') as f:
        f.write(struct.pack('<8s8I',b'GELM0005',w,h,1,len(meta['rows']),N,0,len(source),len(proof['inputs'])))
        f.write(source)
        for uri,pin in sorted(proof['inputs'].items()):
            name=uri.encode('utf8')
            f.write(struct.pack('<I',len(name))+name+bytes.fromhex(pin))
        current=0
        for r in meta['rows']:
            assert current==r['first']
            f.write(struct.pack('<Q5I32s',int(r['owner'],16),r['node'],r['mesh'],r['primitive'],r['first'],r['count'],bytes.fromhex(r['shape'])))
            current+=r['count']
        assert current==N
        direct.tofile(f)
        for i in range(0,len(seq),65536):
            x=np.arange(i,min(i+65536,len(seq)),dtype='<u4')
            (np.uint32(1<<31)|((x//w)<<12)|(x%w)).tofile(f)
        planes.tofile(f)
        assert f.tell()==cfg['base']
    return sha(path)

def companion(path,layout,cfg,gelm,planes,regions):
    h=cfg['grid'];tree=cfg['tree']
    assert h[1]==3 and h[4]==cfg['offset'] and tree[7]==h[2]
    selection=cfg['selection']
    keep=None
    if selection!='all':
        assert selection==regions and sha(W/regions/'keep.npy')==read(W/regions/'encode.json')['keep']
        keep=np.load(W/regions/'keep.npy',mmap_mode='r')
    def coeff(name,apply):
        rec=read(W/name/'encode.json')
        assert rec['source']==sha(W/rec['solve']/'result.json') and rec['coefficients']==sha(W/name/'sh.bin')
        co=np.memmap(W/name/'sh.bin','<u4','r').reshape(-1,6)
        assert rec['count']==len(co)
        assert rec['samples']==read(W/('cellplan' if apply else 'planes')/'plan.json')['sites']
        count=0
        for i in range(0,len(co),131072):
            sl=slice(i,i+131072)
            data=co[sl]
            if apply and keep is not None:data=data[keep[sl]]
            count+=len(data)
            emit(data.tobytes())
        assert count==(tree[5] if apply else h[7])
    digest=hashlib.sha256()
    with path.open('xb') as f:
        def emit(s):
            digest.update(s)
            f.write(s)
        def attach(name):
            src=layout/name
            assert sha(src)==cfg['files'][name]
            with src.open('rb') as fp:
                for buf in iter(lambda:fp.read(4<<20),b''):emit(buf)
        emit(struct.pack('<8s32s4I',b'GEHF0001',bytes.fromhex(gelm),h[2],tree[1],0,0))
        attach('prefix.bin')
        coeff(planes,False)
        attach('suffix.bin')
        assert f.tell()==56+4*h[2]
        attach('tree.bin')
        coeff(regions,True)
        attach('tail.bin')
        f.write(digest.digest())
        assert f.tell()==cfg['totalBytes']
    return digest.hexdigest()

def package(out,layout,detailed,separate,panels,regions):
    proof=closure()
    shape=W/layout
    cfg=read(shape/'structure.json')
    assert cfg['source']==sha(geo/'admitted.json') and cfg['forecastFree']>max(1260<<20,proof['reserve'])
    assert cfg['planes']==sha(W/'planes/plan.json')
    assert read(W/panels/'encode.json')['solve'] and read(W/regions/'encode.json')['solve']==detailed
    assert sha(W/'cells/sites.bin')==read(W/'cellplan/plan.json')['original']
    assert sha(W/cfg['secondary']/'samples.bin')==read(W/'baseplan/plan.json')['original']
    visibility=W/'reflection/depth.gerv'
    with visibility.open('rb') as f:
        assert f.read(16)==struct.pack('<8sII',b'GERV0002',1024,14)
        f.seek(56)
        assert f.read(32).hex()==meta['key']
    assert visibility.stat().st_size==cfg['gerv']+88
    pin=base(out/BASE,cfg,proof,detailed,separate)
    body=companion(out/HIGH,shape,cfg,pin,panels,regions)
    doc=read(geo/'input.gescene')
    doc['view'].update(directionalLightmap=dict(uri='project://Assets/Directional Lightmaps/'+BASE,sha256=pin),
            lightingSha256=body,lightingQuality='High Fidelity',
            reflectionVisibility=dict(uri='project://Assets/Reflection Visibility/'+DEPTH,sha256=sha(visibility)))
    files={BASE:pin,HIGH:sha(out/HIGH),DEPTH:sha(visibility)}
    candidate=out/'bound.gescene'
    candidate.write_bytes((json.dumps(doc,ensure_ascii=True,allow_nan=False,separators=(',',':'))+'\n').encode())
    stats=dict(geometry=sha(geo/'meta.json'),layout=layout,structure=sha(shape/'structure.json'),
             source=proof['sourceScene'],scene=sha(candidate),files=files,body=body,
             sizes=[cfg['base'],cfg['totalBytes'],cfg['gerv']+88],program=sha(Path(__file__)),
             solutions={key:sha(W/key/'result.json') for key in
                 [read(W/panels/'encode.json')['solve'],detailed,separate]},
             encoding={key:sha(W/key/'encode.json') for key in [panels,regions]},
             reader=sha(ROOT/'tools/cinematic_day/field.py'))
    write(out/'package.json',stats)
    print(stats,flush=True)

def install(out,label):
    folder=W/label
    stats=read(folder/'package.json')
    assert closure()['sourceScene']==sha(SCENE)==stats['source']
    assert SCENE.resolve()==SCENE and SCENE.stat().st_nlink==1
    assert sha(folder/'bound.gescene')==stats['scene']
    assert stats['structure']==sha(W/stats['layout']/'structure.json')
    links={}
    for name,pin in stats['files'].items():
        assert name in (BASE,HIGH,DEPTH)
        source=W/'reflection/depth.gerv' if name==DEPTH else folder/name
        dest=PROJECT/'Assets'/('Reflection Visibility' if name==DEPTH else 'Directional Lightmaps')/name
        assert sha(source)==pin and dest.resolve()==dest
        assert not dest.exists() or dest.samefile(source)
        links[dest]=source
    for dest,source in links.items():
        dest.parent.mkdir(exist_ok=True)
        if not dest.exists():os.link(source,dest)
        assert dest.samefile(source) and sha(dest)==stats['files'][dest.name]
    tmp=out/'install.gescene'
    shutil.copyfile(folder/'bound.gescene',tmp)
    assert sha(SCENE)==stats['source'] and sha(tmp)==stats['scene']
    os.replace(tmp,SCENE)
    assert sha(SCENE)==stats['scene']
    write(out/'installed.json',dict(package=label,record=sha(folder/'package.json'),files=stats['files'],scene=sha(SCENE)))
    print('Installed',stats['scene'],flush=True)
def replace(out,label,previous):
    """Switch this project's two lighting links and descriptor, preserving both packages."""
    proof=closure()
    old=read(W/previous/'installed.json')
    archive=W/old['package']
    folder=W/label
    stats=read(folder/'package.json')
    assert sha(archive/'package.json')==old['record']
    first=read(archive/'package.json')
    assert set(stats['files'])==set(first['files'])=={BASE,HIGH,DEPTH}
    assert stats['source']==proof['sourceScene']==first['source']
    assert first['files']==old['files'] and first['scene']==old['scene']
    assert stats['structure']==sha(W/stats['layout']/'structure.json')
    assert stats['geometry']==first['geometry']==sha(geo/'meta.json')
    assert SCENE.resolve()==SCENE and SCENE.stat().st_nlink==1
    assert sha(SCENE)==sha(archive/'bound.gescene')==old['scene']
    assert sha(folder/'bound.gescene')==stats['scene']
    assert stats['files'][DEPTH]==old['files'][DEPTH]==sha(W/'reflection/depth.gerv')
    assert (PROJECT/'Assets/Reflection Visibility'/DEPTH).samefile(W/'reflection/depth.gerv')
    # Prepare all staging and rollback names on the same volume before any rename.
    pending=[]
    for name in (BASE,HIGH,'bound.gescene'):
        scene=name=='bound.gescene'
        dest=SCENE if scene else PROJECT/'Assets/Directional Lightmaps'/name
        assert dest.resolve()==dest and (scene or dest.samefile(archive/name))
        before=old['scene'] if scene else old['files'][name]
        after=stats['scene'] if scene else stats['files'][name]
        assert sha(dest)==before and sha(folder/name)==after
        for src,prefix in ((archive,'prior-'),(folder,'stage-')):
            if scene:shutil.copyfile(src/name,out/(prefix+name))
            else:os.link(src/name,out/(prefix+name))
        pending.append((dest,out/('stage-'+name),out/('prior-'+name),before,after))
    changed=[]
    try:
        for dest,tmp,backup,before,after in pending:
            assert sha(dest)==before and sha(tmp)==after and sha(backup)==before
            os.replace(tmp,dest)
            changed.append((dest,backup,before,after))
            assert sha(dest)==after
        write(out/'installed.json',dict(package=label,record=sha(folder/'package.json'),
             files=stats['files'],scene=sha(SCENE),previous=sha(W/previous/'installed.json')))
    except BaseException:
        for dest,backup,before,after in reversed(changed):
            assert sha(dest)==after and sha(backup)==before
            os.replace(backup,dest)
            assert sha(dest)==before
        raise
    print('Replaced lighting, retained previous package',stats['scene'],flush=True)

if __name__=='__main__':
    dict(package=package,install=install,replace=replace)[sys.argv[2]](Path(sys.argv[1]),*sys.argv[3:])
