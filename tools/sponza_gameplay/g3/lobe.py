"""Independent emitter-only response for the existing Grazing paving cameras.
The G2 full-frame references exclude the visible pane on reflected paths.
This local control integrates just the first-hit glass against the renderer's
correlated specular BRDF. It has no sky, analytic point, bounce or diffuse.
"""
from apertures import records,W,g,sha,put,read,World,GLASS,BRONZE,GOLD,GAME
from pathlib import Path
import numpy as np
import sys
PI=np.pi

def norm(a):
    return a/np.linalg.norm(a,axis=-1,keepdims=True)
def smooth(x):
    y=np.clip(x,0,1)
    return y*y*(3-2*y)

def planar_grid(r,origin,radius,side=160):
    mesh=np.vstack([r['geometry'][k] for k in (GLASS,BRONZE,GOLD)])
    L=norm(np.array(r['position'])-origin)
    right=norm(np.array([-L[2],0,L[0]]))
    up=np.cross(right,L)
    v,u=((np.mgrid[:side,:side].reshape(2,-1)+.5)/side-.5)
    span=radius/np.linalg.norm(np.array(r['position'])-origin)
    rays=L+span*(u[:,None]*right*2.25+v[:,None]*up*3.3)
    weights=span**2*2.25*3.3/side**2/np.linalg.norm(rays,axis=1)**3
    with World(mesh) as world:
        face=world.cast(origin,norm(rays),20)[0]
        visible=(face>=0)&(face<len(r['geometry'][GLASS]))
    return norm(rays)[visible],weights[visible]

def response(lights,weights,V,F,a2):
    # Unit pane power, multiply by actual emission only in shading.
    nv=V[:,1]
    nl=lights[:,1]
    vh=np.sqrt(np.clip((1+V@lights.T)*.5,1.e-12,1))
    nh=(nl[None,:]+nv[:,None])/(2*vh)
    D=a2/(PI*(1-(1-a2)*np.minimum(1.,nh*nh))**2)
    G=0.5/(nl[None,:]*np.sqrt(a2+(1-a2)*nv**2)[:,None]+
           nv[:,None]*np.sqrt(a2+(1-a2)*nl**2)[None,:])
    return (D*G*(F+(1-F)*(1-vh)**5))@(weights*nl)

def lut(nv,F,a2):
    i=np.arange(256)
    angle=2*PI*i/256
    u=sum(((i>>k)&1)*2.**(-1-k) for k in range(8))
    nh=np.sqrt((1-u)/(1+(a2-1)*u))
    v=(np.maximum(nv,.0001))[:,None]
    vh=np.maximum(0,np.sqrt(1-v*v)*np.sqrt(1-nh*nh)*np.cos(angle)+v*nh)
    nl=np.maximum(0,2*vh*nh-v)
    w=2*nl*vh/(nl*np.sqrt(a2+(1-a2)*v*v)+v*np.sqrt(a2+(1-a2)*nl*nl))/nh
    return (w*(F+(1-F)*(1-vh)**5)).mean(axis=1)

def sample(level,st):
    n=len(level)
    uv=np.clip(st*n-.5,0,n-1-1.e-6)
    ij=np.minimum(np.floor(uv).astype(int),max(0,n-2))
    if n==1:return np.full(len(st),level[0,0])
    f=uv-ij
    out=0.
    for i in range(4):
        step=np.array([i%2,i//2])
        x,y=(ij+step).T
        out+=level[y,x]*np.where(step,f,1-f).prod(1)
    return out

def coverage(shape,delta,V,F,a2):
    span=shape['radius']/np.linalg.norm(delta)
    L=norm(delta)
    R=V*[-1,1,-1]
    right=norm(np.array([-L[2],0,L[0]]))
    up=np.cross(right,L)
    uv=np.stack([R@right,R@up],axis=1)/(6*span*(R@L)[:,None])
    az=(np.arctan2(-right[0],right[2])+shape['yaw']+PI/8)%(PI/4)-PI/8
    if az<0:uv[:,0]*=-1
    angle=np.array([abs(az),np.arcsin(L[1])])*16/PI+[0,8]
    cell=np.minimum(angle.astype(int),[1,15])
    q=min(7.5*span,3.)
    band=min(int(q),2)
    data=np.fromfile(W/'mask01/window.bin','u1')
    levels=[]
    for i in range(7):
        n=64>>i
        a=102*n*n*4
        masks=data[:a].reshape(102,n,n,4)
        data=data[a:]
        target=np.zeros((n,n))
        for j in range(8):
            b=np.array([j&1,(j>>1)&1,j>>2])
            x,y,z=b+[*cell,band]
            w=np.r_[angle-cell,q-band]
            target+=masks[51*shape['style']+x+3*y,:,:,z]*np.prod(np.where(b,w,1-w))/255.
        levels.append(sample(target,uv+.5))
    width=2*np.sqrt(a2*V[:,1])
    lod=np.clip(np.log2(width*64/(6*span)),0,6)
    interpolation=np.maximum(0,1-np.abs(lod-np.arange(7)[:,None]))
    pane=np.sum(interpolation*levels,axis=0)
    return pane*lut(V[:,1],F,a2)*(1.-smooth((abs(uv).max(axis=1)-.4)/.1))

def edge(a,b,a2):
    x=np.cross(a,b)[:,1]
    d=b*a[:,1:2]-a*b[:,1:2]
    z=np.sqrt(np.maximum(1.e-26,x*x+a2*(d*d).sum(1)))
    return x/z*np.arctan2(z,(a*b).sum(1)+(a2-1)*a[:,1]*b[:,1])

def panels(shape,delta,V,F,a2,bands=1):
    nv=V[:,1]
    root=np.sqrt(a2+(1-a2)*nv*nv)
    f=shape['radius']
    w,hgt=shape['paneHalfExtents']
    total=0.
    for i in range(8):
        angle=(i+.5)*PI/4-shape['yaw']
        radial=np.array([np.cos(angle),0,np.sin(angle)])
        axis=np.array([-radial[2],0,radial[0]])
        middle=delta+radial*(np.cos(PI/8)*f)
        if middle@radial>=0:continue
        half=axis*(w*f)
        high=np.array([0.,hgt*f,0.])
        for j in range(bands):
            a=middle+high*(2*j/bands-1)
            b=a+high*2/bands
            h=[V+norm(q) for q in [a-half,a+half,b+half,b-half]]
            slope=abs(sum(edge(h[k-1],h[k],a2) for k in range(4)))/(2*PI)
            light=norm(a+b)
            L=light[1]
            h=norm(V+light)
            vh=np.sum(V*h,1)
            g=.5/(L*root+nv*np.sqrt(a2+(1-a2)*L**2))
            total+=slope*(F+(1-F)*(1-vh)**5)*4*L*g*vh/h[:,1]
    return total

def run(label):
    rig,shapes=records()
    package=W/'package03'
    info=read(package/'package.json')
    payload=next(package.glob('*.gerc'))
    assert sha(payload)==next(h for k,h in info['files'].items() if k.endswith('.gerc'))
    half=np.fromfile(payload,'<u2',offset=116,count=2)/16384.
    assert np.array_equal(half,info['paneHalfExtents'])
    out=[]
    for ix in [25,26]:
        shape=dict(shapes[ix],paneHalfExtents=half)
        lantern=rig[ix]
        p=read(W/'corridors.json')['proof'][str(ix)]['cameras']['Grazing paving']['specular']
        delta=np.array(lantern['position'])-p
        L=norm(delta)
        R=L*[-1,1,-1]
        span=shape['radius']/np.linalg.norm(delta)
        rays,weights=planar_grid(lantern,p,shape['radius'])
        for mode in ['across','vertical']:
            N=np.array([0.,1.,0.])
            right=norm(np.cross(R,N))
            direction=right if mode=='across' else np.cross(right,R)
            offset=np.linspace(-3,3,61)
            V=norm(R+direction*span*offset[:,None])
            V=V[V[:,1]>.012]
            center=np.argmin(np.linalg.norm(V-R,axis=1))
            for r in [.211,.275,.348333,.425,.515]:
                a2=r**4
                F=.04
                target=response(rays,weights,V,F,a2)
                estimates=[coverage(shape,delta,V,F,a2),panels(shape,delta,V,F,a2),panels(shape,delta,V,F,a2,2)]
                e=[float(abs(z-target).sum()/target.sum()) for z in estimates]
                c=[float(z[center]) for z in [target,*estimates]]
                out.append(dict(lamp=ix+1,axis=mode,r=r,rayCount=len(weights),count=len(V),middle=c,
                                targetSum=target.sum(),errors=e))
                print(ix+1,mode,r,np.round(c,4),np.round(e,4))
    relative=np.average([v['errors'] for v in out],axis=0,weights=[v['targetSum'] for v in out])
    print('relative',relative)
    put(W/label,dict(driver=sha(Path(__file__)),records=out,mask=sha(W/'mask01/window.bin'),bounds=sha(W/'corridors.json'),
              half=half,profile=sha(payload),relative=relative))

if __name__=='__main__':run(sys.argv[1])
