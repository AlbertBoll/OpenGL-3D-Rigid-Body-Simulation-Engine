"""Prefilter the measured sky + surface term and sample first-return depth in GL cube order."""
import os
os.environ['OPENBLAS_NUM_THREADS']='6'
from placement import PLAN, GRID, X, Z, Y, world_data, opaque, paving
from evidence import G1, G2, W, g, read, put, sha, pin, digest, HERE
from trace import World
import numpy as np
from pathlib import Path
import math
import sys

# Uniform log spacing in GGX alpha above the first finite-width lobe.
ROUGH=np.sqrt(2.**np.arange(-5,1))
EDGE=32
CAPTURE=W/'capture01'


def panorama():
    record=read(CAPTURE/'captures.json')
    pin(PLAN,record['plan'])
    pin(CAPTURE/'lighting.json',record['lighting'])
    pin(HERE/'panoramas.py',record['script'])
    assert read(CAPTURE/'lighting.json')==read(G2/'plane001/lighting.json')
    plan=read(PLAN)
    assert np.array_equal(plan['grid'],GRID)
    w,h=plan['resolution']
    data=[]
    for item in record['chunks']:
        file=CAPTURE/item['file']
        pin(file,item['sha'])
        data.append(np.load(file,allow_pickle=False))
    raw=np.concatenate(data)
    assert raw.shape==(len(GRID),h,w,3)
    u=((np.arange(w)+.5)/w-.5)*2*np.pi
    v=(np.arange(h)+.5)*(np.pi/h)
    a,b=np.meshgrid(u,v)
    rays=np.stack([np.sin(b)*np.cos(a),np.cos(b),np.sin(b)*np.sin(a)],-1)
    solid=np.repeat(2*np.pi/w*-np.diff(np.cos(np.arange(h+1)*np.pi/h)),w)
    return raw.reshape(len(GRID),-1,3), rays.reshape(-1,3).astype('f'),solid.astype('f')


def cube(n,dx=0.,dy=0.):
    t,s=np.mgrid[:n,:n]
    x=2*(s+.5+dx)/n-1
    y=2*(t+.5+dy)/n-1
    one=np.ones_like(x)
    return g.unit(np.array([[one,-y,-x],[-one,-y,x],[x,one,y],[x,-one,-y],
                            [x,-y,one],[-x,-y,-one]]).transpose(0,2,3,1)).astype('f')


def depth(world):
    # 1/d varies smoothly on a plane. At an occluding contour keep the
    # nearer return detected across the texel instead of opening a gap.
    def cast(x,y):
        f,d,_=world.cast(GRID[:,None,None,None],cube(EDGE,x,y),64)
        return np.where(f<0,0,1/np.maximum(d,.01))
    center=cast(0,0)
    corners=np.stack([cast(x,y) for x in (-.45,0,.45) for y in (-.45,0,.45) if x or y])
    close=np.max(corners,0)
    # Compare opposite rays to distinguish a sloping plane from a mixed
    # silhouette. No smoothing across an occluding edge.
    residual=abs(corners[:4]+corners[:3:-1]-2*center).max(0)
    use=residual>.025*np.maximum(close,center)
    return np.where(use,np.maximum(center,close),center),float(use.mean())


def project(d):
    x,y,z=d.T
    s=np.sign(d)
    k=np.argmax(abs(d),axis=1)
    rows=np.arange(len(d))
    face=k*2+(s[rows,k]<0)
    u=np.choose(k,[-z*s[:,0],x,x*s[:,2]])
    v=np.choose(k,[-y,z*s[:,1],-y])
    return face,np.stack([u,v],-1)/abs(d[rows,k,None])


def gather(texture,idx,d):
    edge=texture.shape[2]
    face,uv=project(d)
    st=(uv*.5+.5)*edge-.5
    base=np.floor(st).astype(int)
    weight=st-base
    out=0
    for i in range(4):
        q=np.array([i%2,i//2])
        x,y=np.clip(base+q,0,edge-1).T
        w=np.where(q[None,:],weight,1-weight).prod(1)
        values=texture[idx,face,y,x]
        out=out+(w if values.ndim==1 else w[:,None])*values
    return out


def local_test(world,ranges,levels):
    p=paving()
    x=np.searchsorted(X,p[:,0])-1
    rows=np.arange(len(p))
    tests={}
    for j,location in ((4,'arcade'),(2,'courtAcross')):
        i=(len(X)*j+x[:,None]+[0,1]).ravel()
        point=np.repeat(p,2,axis=0)
        v=point-GRID[i]
        distance=np.linalg.norm(v,axis=1)
        f,t,_=world.cast(GRID[i],g.unit(v),distance-.00025)
        reach=gather(ranges,i,v)*distance
        tests[location]=dict(pairs=len(i),blocked=int((f>=0).sum()),
            residual=np.percentile(reach-1,[0,10,50,95,98,100]),
            openWithinBias=int(((f<0)&(reach<1.02)).sum()),
            blockedWithinBias=int(((f>=0)&(reach<1.02)).sum()))
        if j==4:
            assert tests[location]['blocked']==0
            eye=read(G2/'query02/record.json')['camera']['Silk Arcade']['matrix']
            eye=np.array(eye)[:3,3]
            # Geometric directions only. Final displays use the authored
            # normal map and the BRDF lookup, and are measured separately.
            ray=g.unit((point-eye)*[1,-1,1])
            visible=gather(levels[1],i,ray)[:,:3]
            tests[location]['incidentAtQuarterRoughness']=np.percentile(visible,[10,50,90],axis=0)
    return tests


def main(label):
    g.room(3.7)
    out=W/label
    assert label.startswith('filter') and label.isalnum() and not out.exists()
    raw,rays,solid=panorama()
    triangles,rows=world_data()
    with World(opaque(triangles,rows)) as world:
        indices=np.arange(0,len(GRID),4)
        face=world.cast(GRID[indices,None],rays)[0]
        sky=np.asarray(read(CAPTURE/'lighting.json')['sky'])
        # Discard angular silhouette pixels only in this independent sky check.
        open_mask=(face<0).reshape(len(indices),128,256)
        inner=open_mask.copy()
        for axis in (1,2):
            for offset in (-1,1):
                inner &= np.roll(open_mask,offset,axis)
        miss=abs(raw[indices][inner.reshape(face.shape)]-sky).max(1)
        assert len(miss)>2000 and np.percentile(miss,98)<.001
        radial,mixed=depth(world)
        print('Validated sky orientation',len(miss),np.percentile(miss,[50,98,100]),mixed,flush=True)
        signal=np.ascontiguousarray(raw.transpose(1,0,2)).reshape(len(rays),-1)
        levels=[]
        drift=[]
        for level,r in enumerate(ROUGH):
            n=EDGE>>level
            directions=cube(n).reshape(-1,3)
            result=np.empty((len(GRID),6,n,n,4),'<f2')
            output=result.reshape(len(GRID),-1,4)
            error=0.
            for k in range(0,len(directions),128):
                cosine=directions[k:k+128]@rays.T
                # N=V GGX prefilter. D(N.H) times N.L, using the solid
                # angle of each *input* latitude strip. Fresnel and the
                # correlated visibility term remain on the live surface.
                denom=(1-cosine)+(1+cosine)*np.float32(r**4)
                weight=np.maximum(0,cosine)*solid[None,:]/(denom*denom)
                weight/=weight.sum(1,keepdims=True)
                error=max(error,float(abs(weight.sum(1)-1).max()))
                filtered=weight@signal
                output[:,k:k+len(filtered),:3]=filtered.reshape(len(filtered),len(GRID),3).transpose(1,0,2)
            if level==0:
                result[...,3]=radial
            else:
                result[...,3]=0.
            assert np.isfinite(result).all() and (result>=0).all() and error<1.e-6
            levels.append(result)
            drift.append(error)
            print('Level',n,'roughness',round(r,4),'peak',result[...,:3].max(),flush=True)
        checks=local_test(world,levels[0][...,3],levels)
    data=b''.join(v.tobytes() for v in levels)
    assert len(data)==read(PLAN)['cubeBytes']
    put(out/'radiance.bin',data)
    doc=dict(plan=sha(PLAN),script=sha(Path(__file__)),source=sha(CAPTURE/'captures.json'),
          levels=ROUGH,uniformMaxError=drift,radialEdges=mixed,checks=checks,skyInterior=len(miss),
          skyDelta=np.percentile(miss,[50,98,100]),bytes=len(data),sha=digest(data))
    put(out/'measure.json',doc)
    print(checks)


if __name__=='__main__':
    main(sys.argv[1])
