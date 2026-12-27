"""Focused, read-only checks of the complete topology. No receiver is created here."""
import sys,os,subprocess,math,shutil
from pathlib import Path
if sys.argv[1]=='query':
    from layout_input import ROOT,W,G1,HERE,RIG,g,sha,read,put,pin,np
    from rig import cameras
    from trace import World
else:
    from guard import job,build,sha,read,write as put,W,ROOT,HERE
V=ROOT/'docs/pre_editor/static_lighting_visibility'
G=W/'dgeo'

def compile_tool(label):
    cpp=HERE/'support.cpp'
    args=['cl.exe','/nologo','/O2','/MT','/fp:precise','/std:c++20','/EHsc','/I'+str(build.EXTERNAL),'/I'+str(V),str(cpp),'/Fe:support.exe']
    def prep(p):
        (p/'compile.cmd').write_text('@call "'+str(build.VC)+'"\n@if errorlevel 1 exit /b 1\n'+subprocess.list2cmdline(args)+'\n')
    job(label,[os.environ['ComSpec'],'/d','/c','compile.cmd'],[cpp,V/'geometry.h',build.VC],before=prep)
    put(W/label/'binary.json',dict(exe=sha(W/label/'support.exe'),cpp=sha(cpp)))

if __name__=='__main__' and sys.argv[1]=='compile':compile_tool(sys.argv[2])

def query(label):
    g.room(4.21)
    out=W/label
    assert label.startswith('query') and label.isalnum() and out.resolve()==out
    out.mkdir()
    meta=read(G/'meta.json')
    pin(G/'world.f32',meta['world'])
    world=np.memmap(G/'world.f32','<f4','r').reshape(-1,3,3)
    rows=meta['rows']
    end=np.cumsum([r['count'] for r in rows])
    two=np.array([r['two'] for r in rows])
    opaque=np.array([r['opaque'] for r in rows])
    patches={'Silk Arcade':[(1540,910),(1348,878),(1044,26),(1044,111)],
             'Moon Court':[(825,833),(904,135)]}
    entries=[]
    pixels=[]
    labels=[]
    def add(face,uv,reverse,coords):
        ok=(face>=0)&(uv.min(1)>=0.)&(uv.sum(1)<=1.)
        f=face[ok]
        iv=np.searchsorted(end,f,side='right')
        back=reverse[ok]&two[iv]
        lane=(f*2+back).astype('<u4')
        def keep(lanes,values,xy):
            a=np.empty((len(lanes),3),'<u4')
            a[:,0]=lanes
            a[:,1:]=values.astype('<f4').view('<u4')
            entries.append(a)
            pixels.append(xy.astype('<f4'))
        keep(lane,uv[ok],coords[ok])
        pair=two[iv]
        keep(lane[pair]^1,uv[ok][pair],coords[ok][pair])
    with World(world) as w:
        for name,cam in cameras().items():
            if name in ('Gate','PhysCamera003'):continue
            m=np.array(cam['matrix'])
            y,x=np.mgrid[0:1080:6,0:1920:6]
            u=np.column_stack((x.ravel(),y.ravel()))+3.
            sub=np.array([[.375,.125],[.875,.375],[.125,.625],[.625,.875]])
            for a,b in patches.get(name,[]):
                yy,xx=np.mgrid[b-12:b+13,a-12:a+13]
                region=np.column_stack((xx.ravel(),yy.ravel()))
                u=np.vstack((u,(region[:,None]+sub[None,:]).reshape(-1,2)))
            for p in read(RIG)['configs']['C']:
                d=(np.array(p['position'])-m[:3,3])@m[:3,:3]
                f=math.tan(math.radians(cam['vfov'])*.5)
                shift=cam['projection'][1][2]
                if d[2]>=-.03:continue
                cx=int(960+540*d[0]/(-d[2]*f));cy=int(540*(1+shift-d[1]/(-d[2]*f)))
                if 0<=cx<1920 and 0<=cy<1080:
                    yy,xx=np.mgrid[max(0,cy-75):min(cy+76,1080):3,max(0,cx-55):min(cx+56,1920):3]
                    u=np.vstack((u,np.column_stack((xx.ravel(),yy.ravel()))+.5))
            f=math.tan(math.radians(cam['vfov'])*.5)
            shift=cam['projection'][1][2]
            direction=np.column_stack(((u[:,0]-960)*(f/540),((540-u[:,1])/540+shift)*f,-np.ones(len(u))))@m[:3,:3].T
            direction/=np.linalg.norm(direction,axis=1)[:,None]
            # Skip backfaces of single-sided surfaces, as in the ordinary raster view.
            o=np.broadcast_to(m[:3,3],direction.shape).copy()
            face,dist,uv=w.cast(o,direction,near=.025)
            for i in range(10):
                t=world[face].astype(float)
                back=(np.cross(t[:,1]-t[:,0],t[:,2]-t[:,0])*direction).sum(1)>0.
                skip=(face>=0)&back&~two[np.searchsorted(end,face,side='right')]
                if not skip.any():break
                o[skip]+=direction[skip]*(dist[skip,None]+1.e-5)
                face[skip],dist[skip],uv[skip]=w.cast(o[skip],direction[skip])
            face[skip]=-1
            add(face,uv,back,np.column_stack((np.full(len(u),len(labels)),u)))
            labels.append(name)
        # Every housing, pane and cap plus near-axis mount witnesses at all 29 actual lamps.
        sel=np.arange(rows[349]['start'],len(world))
        add(sel,np.full((len(sel),2),1/3),np.zeros(len(sel),bool),np.full((len(sel),3),[len(labels),-1,-1]))
        labels.append('Lanterns')
        for i,row in enumerate(read(RIG)['configs']['C']):
            x,z=np.meshgrid(np.linspace(-.28,.28,17),np.linspace(-.28,.28,17))
            d=np.zeros((x.size,3));d[:,1]=1. if i<23 else -1.
            o=np.column_stack((x.ravel(),np.zeros(x.size),z.ravel()))+row['position']
            face,t,uv=w.cast(o,d,30)
            add(face,uv,np.zeros(len(face),bool),np.full((len(face),3),[len(labels),i,-1]))
        labels.append('Mounts')
    q=np.concatenate(entries)
    p=np.concatenate(pixels)
    assert len(p)==len(q) and (q[:,0]<2*len(world)).all()
    q.tofile(out/'query.bin')
    p.tofile(out/'pixels.bin')
    put(out/'record.json',dict(labels=labels,patches=patches,rows=len(q),geometry=meta['world'],
              camera=cameras(),source=sha(Path(__file__)),query=sha(out/'query.bin'),pixels=sha(out/'pixels.bin')))
    print('Check points',len(q),np.bincount(p[:,0].astype(int)),flush=True)

def test(label,compiled,query):
    folder=W/compiled
    exe=folder/'support.exe'
    home=W/query
    rec=read(home/'record.json')
    assert rec['geometry']==sha(G/'world.f32') and rec['query']==sha(home/'query.bin')
    assert sha(exe)==read(folder/'binary.json')['exe'] and sha(HERE/'support.cpp')==read(folder/'binary.json')['cpp']
    topo=read(W/'complete/structure.json')
    paths=[G/'world.f32',HERE/'support.cpp',home/'query.bin',W/'secondary2/direct.bin']
    assert sha(paths[-1])==topo['direct']
    for name in ['tree.bin','prefix.bin','suffix.bin']:
        path=W/('complete' if name=='tree.bin' else 'topology')/name
        assert sha(path)==topo['files'][name]
        paths.append(path)
    for name in ['planes','cellplan','baseplan']:
        path=W/name/'sites.npy'
        assert sha(path)==read(W/name/'plan.json')['sites']
        paths.append(path)
    paths.append(W/'cover05/sites.bin')
    assert sha(paths[-1])==read(W/'cover05/outputs.json')['sites.bin']
    def prepare(p):
        shutil.copyfile(home/'query.bin',p/'query.bin')
        shutil.copyfile(W/'secondary2/input.txt',p/'input.txt')
    job(label,[exe,G/'world.f32',W],paths,before=prepare)
    print((W/label/'console.log').read_text()[-340:])
    put(W/label/'files.json',{f:sha(W/label/f) for f in ('result.bin','failures.csv','query.bin','input.txt')})

if __name__=='__main__':
    if sys.argv[1]=='query':query(sys.argv[2])
    elif sys.argv[1]=='test':test(*sys.argv[2:])
