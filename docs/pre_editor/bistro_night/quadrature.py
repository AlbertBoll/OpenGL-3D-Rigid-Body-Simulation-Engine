"""Compare a slope-domain GGX boundary integral to independent cap quadrature."""
from aperture import *
def integral(case,n,sample='center'):
    theta,v,offset,azimuth,r=(case[k] for k in ('theta','view','delta','azimuth','r'))
    c,a=np.cos(v),np.sin(v)
    V=np.array([a,0,c]); R=np.array([-a,0,c])
    d1=np.array([c,0,a]);d2=np.array([0.,1.,0.])
    p=d1*np.cos(azimuth)+d2*np.sin(azimuth)
    L=R*np.cos(offset)+p*np.sin(offset)
    b=p*np.cos(offset)-R*np.sin(offset)
    if abs(L[2])<.999999:
        b=np.array([0.,0.,1.])-L*L[2]
        b/=np.linalg.norm(b)
    tangent=np.cross(L,b)
    phi=np.arange(n)*(2*pi/n)
    # Circumradius of an equal-area n-gon in the disk.
    ct=np.cos(theta)
    st=np.sin(theta)*np.sqrt(2*pi/(n*np.sin(2*pi/n)))
    ring=L*np.sqrt(1-st*st)+(np.cos(phi)[:,None]*b+np.sin(phi)[:,None]*tangent)*st
    if ring[:,2].min()<0:
        if ring[:,2].max()<=0:return 0.
        points=[]
        for i,right in enumerate(ring):
            left=ring[i-1]
            if (right[2]>0)!=(left[2]>0):
                on=left+(right-left)*(left[2]/(left[2]-right[2]))
                points.append(on/np.linalg.norm(on))
            right=right.copy();right[2]=max(0.,right[2])
            points.append(right/np.linalg.norm(right))
        ring=np.array(points)
    a2=r**4
    h=ring+V
    u=h[:,:2]/h[:,2:3]
    v2=np.roll(u,-1,axis=0)
    w=v2-u
    x=u[:,0]*v2[:,1]-u[:,1]*v2[:,0]
    den=np.sqrt(np.maximum(1.e-25,x*x+a2*np.sum(w*w,axis=1)))
    C=np.sum(x/den*np.arctan2(den,a2+np.sum(u*v2,axis=1)))/(2*pi)
    # Power weighting describes the region where the BRDF is concentrated.
    # It cannot increase the cap flux or change the material.
    if sample=='center':
        l=L
    else:
        sep=2-2*ct
        if sample=='closest':
            miss=max(0.,offset-theta)
            l=R*np.cos(miss)+p*np.sin(miss)
        if sample in ('centered','centered2'):
            width=(4 if sample=='centered' else 1)*a2
            f=sep/(sep+width+max(0.,(2-2*np.cos(offset))-sep))
            miss=offset-min(theta,f*offset)
            l=R*np.cos(miss)+p*np.sin(miss)
        if sample in ('power','power2'):
            f=sep/(sep+4*a2+max(0.,(2-2*np.cos(offset))-sep))
            miss=offset-min(theta,f*offset)
            l=R*np.cos(miss)+p*np.sin(miss)
            if l[2]<0:l[2]=0
            if L[2]<st:
                nl=max(-1.,min(1.,L[2]/st))
                f=(1-nl*nl)**1.5*(2./3)/(np.arccos(-nl)+nl*np.sqrt(1-nl*nl))
                if sample=='power2':f*=max(0,1.-l[2]/max(1.e-5,st))
                l[2]=max(l[2],L[2]+st*f)
                l/=np.linalg.norm(l)
    nl=l[2]
    if nl<=0:return 0.
    vis=.5/(nl*np.sqrt(a2+(1-a2)*c*c)+c*np.sqrt(a2+(1-a2)*nl*nl))
    h=V+l;h/=np.linalg.norm(h)
    vh=np.dot(V,h)
    F=.04+.96*(1-vh)**5
    return F*np.clip(4*vh*nl*vis*C/h[2],0,1)
def compare(tag):
    out=scratch(tag)
    obs=read(lab/'aperture/study.json')['data']
    ref=np.array([p['quadrature'] for p in obs])
    def score(b):
        err=abs(b-ref)
        def cond(f):
            ids=np.array([f(p) for p in obs])
            return err[ids].sum()/ref[ids].sum()
        return dict(l1=err.sum()/ref.sum(),mae=err.mean(),rmse=np.sqrt((err**2).mean()),peak=err.max(),
                front=cond(lambda p:p['view']<=.53),grazing=cond(lambda p:p['view']>1),horizon=cond(lambda p:p['cosine']<np.sin(p['theta'])),
                shiny=cond(lambda p:p['r']<.5),rough=cond(lambda p:p['r']>=.5))
    result={}
    for n in (8,16):
        for mode in ('center','closest','centered','centered2','power','power2'):
            values=np.array([integral(p,n,mode) for p in obs])
            row=score(values)
            print(n,mode,np.round(list(row.values()),4),flush=True)
            result[str(n)+mode]=dict(stats=row,values=values)
    write(out/'comparison.json',result)
if __name__=='__main__':compare(sys.argv[1])
