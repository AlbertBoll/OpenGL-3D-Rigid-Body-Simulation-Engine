"""Matched first-hit visibility, exact-solid-angle reference and punctual calibration."""
from fixtures import *
from trace import World
import scipy.optimize as opt

def probes(world,glass,two,receivers,normals,taps):
    # Uniform solid angle on the source's actual enclosing cap. Count only
    # first hits on the emitting exterior (both sides on the control pendant).
    radius=np.linalg.norm(glass,axis=2).max()*1.0001
    d=np.linalg.norm(receivers,axis=1,keepdims=True)
    check(d.min()>radius,'Probe inside enclosure')
    z=unit(-receivers)
    x=unit(np.cross(z,[0.,1.,0.]))
    y=np.cross(z,x)
    aperture=1-np.sqrt(1-(radius/d)**2)
    a=np.arange(taps)+.5
    c=1-aperture*(a/taps)
    s=np.sqrt(1-c*c)
    rays=(z[:,None,:]*c[...,None]+x[:,None,:]*(s*np.cos(2.39996323*a))[...,None]+
          y[:,None,:]*(s*np.sin(2.39996323*a))[...,None])
    face,_,_=world.cast(receivers[:,None,:],rays,d+radius)
    ok=(face>=0)&(face<len(glass))
    if not two:
        normals_g=np.cross(glass[:,1]-glass[:,0],glass[:,2]-glass[:,0])
        ok&=np.sum(normals_g[np.where(ok,face,0)]*rays,axis=-1)<0
    scale=2*np.pi*aperture[:,0]
    omega=ok.mean(axis=1)*scale
    E=(ok*np.maximum(0,(rays*normals[:,None,:]).sum(-1))).mean(axis=1)*scale
    return omega,E

def profile(i,mode):
    p=owners()[i]
    parts={k:v-p['center'] for k,v in placed(i,mode).items()}
    glass=parts.pop(GLASS)
    xyz=np.concatenate([glass,*parts.values()])
    directions=sphere(192)
    floor=i>=23
    # A vertical ring facing the source, nearby horizontal paving and the
    # expected longer throws. Same placements, cameras and surfaces throughout.
    levels=np.array([.38,.55,.8,1.15,1.6,2.3] if floor else [1.,1.5,2.,2.8,3.5,4.5,5.5])
    offsets=np.array([.23,.35,.55,.8,1.1,1.55] if floor else [.25,1.,2.,3.,4.,5.])
    def line(d,h):
        return np.stack((.6*d,np.full(len(d),h),.8*d),axis=-1)
    side=line(levels,0)
    ground=line(offsets,-p['center'][1])
    recv=np.concatenate([side,ground])
    normal=np.concatenate([unit(-side),np.tile([0.,1.,0.],(len(ground),1))])
    two=mode=='A' and p['sampling']=='FRONT_BACK'
    with World(xyz) as w:
        t=time.perf_counter()
        a,b=probes(w,glass,two,directions*2,-directions,2048)
        duration=time.perf_counter()-t
        _,irr=probes(w,glass,two,recv,normal,16384)
        # Straight-through rays from the analytic origin encounter the housing.
        # Use only exterior geometry for occlusion of a paired source.
        face,_,_=w.cast(np.zeros(3),directions,1.5)
    band=[directions[:,1]<-.5,abs(directions[:,1])<=.5,directions[:,1]>.5]
    return dict(faces=len(xyz),emitting=len(glass),nearFieldTaps=192*2048,cpuBatchSeconds=duration,
                angularBands=[float((4*a[m]).mean()) for m in band],litDirections=int((a>0).sum()),
                blockedAtCenter=int((face>=0).sum()),projectedArea=4*a,sideMeters=levels,
                pavingOffset=offsets,positions=recv,cosine=(unit(-recv)*normal).sum(-1),irradiancePerLe=irr)

def window(d,reach,start):
    return np.clip((1-d/reach)/(1-start),0,1)**2

def fit(r,red,floor):
    z=len(r['sideMeters'])
    p=np.array(r['positions'])
    d=np.linalg.norm(p,axis=1)
    reference=np.array(r['irradiancePerLe'])*red
    # Include both paving and walls. Use the authored quadratic window and
    # a pedestal in the denominator so that dark tails cannot own the fit.
    denom=reference+(.075 if floor else .17)
    def estimates(params):
        value,reach,fade=params
        return 80*value/d*window(d,reach,fade)*r['cosine']
    bounds=[(.0001,.035),(1.25,2.25),(0,.35)] if floor else [(.005,.2),(4.3,6.1),(0,.32)]
    solution=opt.least_squares(lambda q:(estimates(q)-reference)/denom,
            [.007,1.9,.11] if floor else [.035,5.3,.13],bounds=np.transpose(bounds))
    return dict(intensity=solution.x[0],range=solution.x[1],fadeStart=solution.x[2],
                target=reference,model=estimates(solution.x),relativeL1=abs(estimates(solution.x)-reference).sum()/reference.sum(),
                meanAbsPaving=float(abs(estimates(solution.x)-reference)[z:].mean()))

def compare(out):
    inputs()
    report={}
    for i in (HANGING,FLOOR):
        cfg={m:profile(i,m) for m in 'ABC'}
        p=owners()[i]
        for m,r in cfg.items():
            red=p['Le'][0]*cfg['A']['angularBands'][1]/r['angularBands'][1]
            r['Le']=np.array(p['Le'])*red/p['Le'][0]
            if m!='A':r['point']=fit(r,red,i==FLOOR)
            print(p['pane'],m,r['faces'],np.round(r['angularBands'],4),round(red,3),
                  r['litDirections'],r['blockedAtCenter'],r['cpuBatchSeconds'])
            if m!='A':
                fitrow=r['point']
                print('fit',*[round(fitrow[k],5) for k in ('intensity','range','fadeStart','relativeL1')])
                print('target',fitrow['target'].round(3),'analytic',fitrow['model'].round(3))
        report[str(i)]=cfg
    put(out/'comparison.json',report)

if __name__=='__main__':compare(fresh(sys.argv[1]))
