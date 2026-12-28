"""Bind the static return and the normalized aperture basis to the exact lighting trio."""
import struct
import sys
from evidence import W, G2SCENE, SHOW, SCENE, PINS, read, put, pin, sha, digest, g
from pathlib import Path

RADIANCE = Path('Assets/Reflection Visibility/Sponza Night Gameplay.gerc')
BUDGET = 256<<20
GELM = 164731812
GERV = 92274688
GEHF = 508346372


def make(label, filtered='filter01', mask='mask01'):
    g.room()
    assert label.startswith('package') and label.isalnum() and not (W/label).exists()
    assert all(x.isalnum() for x in (filtered,mask))
    plan=read(W/'placement.json')
    assert plan['source']==sha(G2SCENE)
    cube=read(W/filtered/'measure.json')
    assert cube['plan']==sha(W/'placement.json')
    window=read(W/mask/'measure.json')
    sources=(W/filtered/'radiance.bin',W/mask/'window.bin')
    for p,record in zip(sources,[cube,window]):
        pin(p,record['sha'])
    rig=window['rows']
    v=read(G2SCENE)['view']
    # The scene pins the GEHF body. The live companion exposes the full
    # file digest, including the trailing 32-byte body digest.
    surface,=[p for p in read(PINS)['files'] if p.endswith('.gehf')]
    with (SHOW/surface).open('rb') as f:
        f.seek(-32,2)
        assert f.read().hex()==v['lightingSha256']
    refs=[v['reflectionVisibility']['sha256'],v['directionalLightmap']['sha256'],read(PINS)['files'][surface]]
    for ext,h in zip(['.gerv','.gelm','.gehf'],refs):
        name,=[k for k,x in read(PINS)['files'].items() if x==h and k.endswith(ext)]
        pin(SHOW/name,h)
    x,y,z=plan['x'],plan['y'],plan['z']
    width=len(x)
    assert len(rig)==29 and len(y)==2 and len(z)==5 and z==[-z[4],-z[3],0,z[3],z[4]]
    assert max(abs(a-x[0]-i*(x[1]-x[0])) for i,a in enumerate(x))<.000001
    assert len(plan['grid'])==width*10 and len(window['shapes'])==2
    params=struct.pack('<8s32s32s32s4I8f',b'GERC0001',*map(bytes.fromhex,refs),width,2,len(rig),0,
                       x[0],x[1]-x[0],y[0],y[1]-y[0],z[2],z[3],z[4],0)
    corridors=read(W/'corridors.json')
    assert corridors['panes']==sha(W/mask/'measure.json') and corridors['world']==sha(W.parent/'gameplay-g2/dgeo/meta.json')
    # Both projected dimensions are measured in units of glass radius.
    # Use the same conservative half-height above and below the centre.
    from apertures import records,geometry,BRONZE,GOLD
    import numpy as np
    shapes,_=records()
    dims=[]
    for j in corridors['accepted']:
        parts,_,_=geometry(shapes[int(j)])
        posts=parts[BRONZE].reshape(-1,3)
        bar=posts[(abs(posts[:,1])>1.34)&(abs(posts[:,1])<1.35)&(posts[:,0]>.95)&(abs(posts[:,2])<.1)]
        trim=parts[GOLD][...,1]
        dims.append([np.sin(np.pi/8)-abs(bar[:,2]).max(),-trim[trim<0].max()])
    assert np.max(np.ptp(dims,axis=0))<.0001
    units=np.rint(np.mean(dims,axis=0)*16384).astype(int)
    assert 0<units[0]<.383*16384 and 0<units[1]<3*16384
    params=params[:116]+struct.pack('<HH',*units)+params[120:]
    for i,r in enumerate(rig):
        dx,dz=corridors['proof'][str(i)]['run'] if str(i) in corridors['accepted'] else (0,0)
        params+=struct.pack('<8f',r['radius'],r['yaw'],r['style']*51,dx,*r['emission'],dz)
    payload=b''.join(p.read_bytes() for p in sources)
    assert len(payload)==width*60*1365*8+2*51*5461*4
    assert len(payload)+GELM+GERV<=BUDGET
    data=params+payload
    output=W/label
    put(output/RADIANCE.name,data)
    raw=G2SCENE.read_bytes()
    key=refs[0].encode()+b'"}'
    assert raw.count(key)==1
    updated=raw.replace(key,key[:-1]+b',"radianceSha256":"'+digest(data).encode()+b'"}')
    put(output/'bound.gescene',updated)
    doc=read(output/'bound.gescene')
    assert doc['view']['reflectionVisibility'].pop('radianceSha256')==digest(data)
    assert doc==read(G2SCENE)
    record=dict(script=sha(Path(__file__)),source=sha(G2SCENE),inputs=refs,corridors=sha(W/'corridors.json'),
                filtered=sha(W/filtered/'measure.json'),aperture=sha(W/mask/'measure.json'),
                paneHalfExtents=units/16384.,rawDimensions=dims,
                files={SCENE.as_posix():digest(updated),RADIANCE.as_posix():digest(data)},
                sizes=dict(metadata=len(params),cube=cube['bytes'],window=window['bytes'],transfer=len(data),
                charge=GERV+len(payload),combined=GELM+GERV+len(payload),
                margin=BUDGET-GELM-GERV-len(payload),includingSurface=GELM+GERV+len(payload)+GEHF))
    put(output/'package.json',record)
    print(record,flush=True)


if __name__=='__main__':
    make(*sys.argv[1:])
