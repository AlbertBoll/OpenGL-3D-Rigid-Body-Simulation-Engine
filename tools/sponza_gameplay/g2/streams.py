"""Emit the validated linear GELM directory, unchanged GEHF layout 3 and authenticated streams."""
from pathlib import Path
import sys,struct,hashlib,os,shutil,json
from layout_input import W,ROOT,HERE,NAME,SHOW,SCENE,DEPTH,RIG,BLEND,G1,MiB,g,sha,pin,put,read
G=W/'dgeo'
T=W/'complete'
def part(name):
    return (T if name=='tree.bin' else W/'topology')/name
BASE=NAME+'.gelm'
HIGH=NAME+'.gehf'
PROJECT=SHOW/'GEngine Showcase.geproject'

def current(check=True):
    source=read(G/'source.json')
    cfg=read(T/'structure.json')
    assert cfg['source']==sha(G/'source.json') and cfg['linear']==sha(part('linear.bin'))
    assert cfg['initial']==sha(W/'topology/structure.json') and cfg['secondary']['proof']==sha(W/'cover05/outputs.json')
    assert cfg['forecastFree']>1260*MiB
    pin(W/'entry.json',source['entry'])
    pin(G/'meta.json',source['geometry'])
    pin(G/'input.gescene',source['sourceScene'])
    pin(RIG,source['rig'])
    pin(BLEND,source['blend'])
    if check:pin(SHOW/SCENE,source['scene'])
    for uri,h in source['inputs'].items():
        assert uri.startswith('project://Assets/') and '..' not in uri
        pin(SHOW/uri[10:],h)
    for name,h in cfg['files'].items():pin(part(name),h)
    pin(W/'secondary2/direct.bin',cfg['direct'])
    pin(W/'planes/plan.json',cfg['planes'])
    pin(PROJECT,read(G1/'baseline.json')['paths'][str(PROJECT)])
    return cfg,source

def emit(out,cfg,source,base_stream,coeff_stream):
    assert out.parent==W and out.resolve()==out
    base=out/BASE
    high=out/HIGH
    meta=read(G/'meta.json')
    w,h=source['sizes']['level']
    blob=(G/'input.gescene').read_bytes()
    with base.open('xb') as f:
        f.write(struct.pack('<8s8I',b'GELM0009',w,h,1,len(meta['rows']),meta['total'],0,len(blob),len(source['inputs'])))
        f.write(blob)
        for uri,value in sorted(source['inputs'].items()):
            name=uri.encode('utf8')
            f.write(struct.pack('<I',len(name))+name+bytes.fromhex(value))
        n=0
        for r in meta['rows']:
            assert n==r['first']
            f.write(struct.pack('<Q5I32s',int(r['owner'],16),r['node'],r['mesh'],r['primitive'],r['first'],r['count'],bytes.fromhex(r['shape'])))
            n+=r['count']
        assert n==meta['total'] and f.tell()==cfg['descriptor']
        f.write(part('linear.bin').read_bytes())
        assert f.tell()==cfg['descriptor']+4*cfg['offset']
        base_stream(f,w,h)
        assert f.tell()==cfg['baseFile']
    gelm=sha(base)
    grid=cfg['grid']
    tree=cfg['tree']
    assert grid[1]==3 and grid[4]==cfg['offset'] and tree[7]==grid[2]
    body=hashlib.sha256()
    with high.open('xb') as f:
        def add(b):
            body.update(b)
            f.write(b)
        def attach(name):
            with part(name).open('rb') as src:
                for buf in iter(lambda:src.read(4*MiB),b''):add(buf)
        add(struct.pack('<8s32s4I',b'GEHF0001',bytes.fromhex(gelm),grid[2],tree[1],0,0))
        attach('prefix.bin')
        coeff_stream(add,'planes',grid[7])
        attach('suffix.bin')
        assert f.tell()==56+4*grid[2]
        attach('tree.bin')
        coeff_stream(add,'cellplan',tree[15])
        coeff_stream(add,'coverflow',tree[5]-tree[15])
        attach('tail.bin')
        f.write(body.digest())
        assert f.tell()==cfg['totalBytes']
    return dict(gelm=gelm,gehf=sha(high),body=body.hexdigest(),source=source['scene'],
                config=sha(T/'structure.json'),driver=sha(Path(__file__)),baseBytes=base.stat().st_size,highBytes=high.stat().st_size)

def synthetic():
    cfg,source=current()
    path=W/'scratch'
    assert g.room(4.21)>(40<<30)+cfg['totalBytes']+cfg['baseFile']+8*MiB
    path.mkdir()
    zeros=bytes(4*MiB)
    def clear(write,n):
        for i in range(0,n,len(zeros)):write(zeros[:n-i])
    info=emit(path,cfg,source,lambda f,w,h:clear(f.write,24*w*h),lambda write,_,n:clear(write,24*n))
    put(path/'allocation.json',dict(info,purpose='Private zero-filled GL allocation probe only'))
    print(info,flush=True)

def probe(label,build='probebuild02',folder='scratch'):
    import subprocess
    assert label.startswith('gltest')
    cfg,source=current()
    path=W/folder
    rec=read(path/('allocation.json' if folder=='scratch' else 'package.json'))
    assert rec['config']==sha(T/'structure.json')
    pin(path/BASE,rec['gelm'])
    pin(path/HIGH,rec['gehf'])
    depth=read(G/'input.gescene')['view']['reflectionVisibility']
    assert SHOW/depth['uri'][10:]==SHOW/DEPTH
    pin(SHOW/DEPTH,depth['sha256'])
    exe=W/build/'admission.exe'
    unit=read(W/build/'unit.json')
    pin(exe,unit['sha'])
    pin(HERE/'admission.cpp',unit['driver'])
    lib=ROOT/'bin/Development/Release/GEngine/GEngine.lib'
    pin(lib,read(W/build/'job.json')['files'][str(lib)])
    os.environ['PATH']=str(g.EDITOR.parent)+os.pathsep+os.environ['PATH']
    args=[exe,PROJECT,SHOW/DEPTH,depth['sha256'],path/BASE,rec['gelm'],path/HIGH,cfg['high']]
    # Keep the offline build environment's geometry module separate from the
    # Gameplay source inventory, which has a different module of that name.
    command="from guard import job,Path,sys;job(sys.argv[1],sys.argv[2:10],list(map(Path,sys.argv[10:])),'admit')"
    subprocess.run([sys.executable,'-B','-c',command,label,*map(str,args),lib,HERE/'admission.cpp',Path(__file__),
                    path/BASE,path/HIGH,SHOW/DEPTH,T/'structure.json'],cwd=HERE,check=True)
    result=read(W/label/'cost.json')
    assert result['boardSamples']>5 and result['minimum']['device']>1260
    print((W/label/'charges.csv').read_text())
    print((W/label/'console.log').read_text()[-520:])

if __name__=='__main__':
    if sys.argv[1]=='scratch':synthetic()
    elif sys.argv[1]=='probe':probe(*sys.argv[2:])
    else:raise ValueError(sys.argv)
