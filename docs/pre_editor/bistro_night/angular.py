"""A controlled linear hemispherical radiance field. Compare closed-form moments,
a finite visible-GGX calculation, and the previous tangent-only response.
Directions and fields are in view-independent physical units."""
from paths import *
import numpy as np
def projected(g,n):
    c=np.clip(n@g,-1,1)
    return np.r_[.5+.5*c,2/(3*np.pi)*((np.pi-np.arccos(c))*n+np.sqrt(1-c*c)*g)]
def cloud(count):
    k=np.arange(count)
    phi=k*np.pi*(3-np.sqrt(5))
    return (k+.5)/count,np.cos(phi),np.sin(phi)
def diffuse(g,samples):
    u,x,y=samples
    r=np.sqrt(u)
    i=np.array([r*x,r*y,np.sqrt(1-u)]).T
    a=(i@g)>0
    return np.r_[a.mean(),i[a].sum(0)/len(i)]
def reflection(g,angle,r,samples,method):
    # The dense reference uses Heitz's projected disk. The candidate
    # integrates the alternate spherical cap parameterization.
    u,x,y=samples
    alpha=r*r
    v=np.array([np.sin(angle),0,np.cos(angle)])
    root=np.hypot(alpha*v[0],v[2])
    vh=np.array([alpha*v[0],0,v[2]])/root
    if method=='heitz':
        p=x*np.sqrt(u)
        s=(1+vh[2])*.5
        q=(1-s)*np.sqrt(1-p*p)+s*y*np.sqrt(u)
        w=np.sqrt(np.maximum(0.,1-p*p-q*q))
        h=np.array([w*vh[0]-q*vh[2],p,w*vh[2]+q*vh[0]]).T
    else:
        z=1-(1+vh[2])*u
        rad=np.sqrt(1-z*z)
        h=vh+np.array([x*rad,y*rad,z]).T
    h[:,:2]*=alpha
    h/=np.linalg.norm(h,axis=1)[:,None]
    hv=h@v
    L=2*h*hv[:,None]-v
    z=np.maximum(0,L[:,2])
    gloss=z*(v[2]+root)/(z*root+v[2]*np.hypot(alpha,np.sqrt(1-alpha**2)*z))
    f=np.clip(1-hv,0,1)**5
    factors=np.array([gloss*(1-f),gloss*f])/len(L)
    hemi=np.column_stack((np.ones(len(L)),L))*((L@g)>0)[:,None]
    return factors@hemi
def study(label):
    out=scratch(label)
    gaxis=np.array([0.,0.,1.])
    reference=cloud(32768)
    counts=[16,32,48,96,192]
    samples={n:cloud(n) for n in counts}
    observations=[]
    for tilt in [0,10,25,45,70]:
        for az in ([0,60,120,180] if tilt else [0]):
            a,b=np.deg2rad([tilt,az])
            g=np.array([np.sin(a)*np.cos(b),np.sin(a)*np.sin(b),np.cos(a)])
            axes=np.array([g,[np.cos(a)*np.cos(b),np.cos(a)*np.sin(b),-np.sin(a)],[-np.sin(b),np.cos(b),0]])
            # L=1+d.w, nonnegative over the whole sphere, normalized so the
            # reference cosine mean about g is exactly 1.
            d=np.concatenate([np.zeros((1,3)),axes,-axes])*.95
            fit=np.column_stack((np.ones(len(d)),d))/(1+2*(d@g)/3)[:,None]
            tangent=(fit[:,1:]-((fit[:,1:]@g)[:,None])*g)*.25
            m=2/3*g+tangent+((fit[:,1:]@g)[:,None])*g/18
            nz=m@g
            k=18*(nz-2/3)
            terms=np.column_stack((1-k*2/3,4*(m-nz[:,None]*g)+k[:,None]*g))
            assert np.allclose(fit,terms)
            diffuse_exact=fit@diffuse(g,reference)
            diffuse_fit=terms@projected(g,gaxis)
            diffuse_old=np.maximum(0,1+2*tangent[:,2])
            for elev in [0,25,50,70,82]:
                theta=np.deg2rad(elev)
                if np.array([np.sin(theta),0,np.cos(theta)])@g<=0:continue
                for r in [.12,.25,.4,.55,.7,.85,1.]:
                    targets=fit@reflection(g,theta,r,reference,'heitz').T
                    by_count={n:fit@reflection(g,theta,r,smp,'sphere').T for n,smp in samples.items()}
                    for metal in (.04,.9):
                        R=np.array([-np.sin(theta),0,np.cos(theta)])
                        F=metal+(max(1-r,metal)-metal)*(1-np.cos(theta))**5
                        factor=[metal,1]
                        old=F*np.maximum(0,1+2*(tangent@R))
                        observations.append(dict(tilt=tilt,azimuth=az,view=elev,roughness=r,f0=metal,
                            reference=targets@factor,old=old,diffuse=diffuse_exact,basic=diffuse_old,fit=diffuse_fit,
                            **{'n'+str(n):np.maximum(0,v@factor) for n,v in by_count.items()}))
    def score(x,y):
        b=np.concatenate([p[y] for p in observations]);a=np.concatenate([p[x] for p in observations])
        error=np.abs(a-b)
        return dict(values=len(a),relativeL1=error.sum()/b.sum(),weightedBias=(a-b).sum()/b.sum(),max=error.max())
    metrics=dict(basic=score('basic','diffuse'),fit=score('fit','diffuse'),start=score('old','reference'))
    for n in counts:metrics[str(n)]=score('n'+str(n),'reference')
    write(out/'study.json',dict(metrics=metrics,observations=observations))
    for k,v in metrics.items():print(k,v['values'],round(v['relativeL1'],5),round(v['weightedBias'],5),round(v['max'],5))
if __name__=='__main__':study(sys.argv[1])
