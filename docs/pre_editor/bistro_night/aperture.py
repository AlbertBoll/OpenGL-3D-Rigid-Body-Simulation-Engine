"""Controlled finite-emitter test. Unit radiance circular caps with analytic solid angle."""
from paths import *
import numpy as np
pi=np.pi
def estimate(theta,v_angle,offset,azimuth,r,N):
    c,a=np.cos(v_angle),np.sin(v_angle)
    V=np.array([a,0,c])
    R=np.array([-a,0,c])
    d1=np.array([c,0,a]);d2=np.array([0.,1.,0.])
    p=d1*np.cos(azimuth)+d2*np.sin(azimuth)
    axis=R*np.cos(offset)+p*np.sin(offset)
    b=p*np.cos(offset)-R*np.sin(offset)
    tangent=np.cross(axis,b)
    cos=1-(1-np.cos(theta))*((np.arange(N)+.5)/N)
    sin=np.sqrt(1-cos*cos)
    phi=np.arange(N)*2.399963229728653
    samples=cos[:,None]*axis+(sin*np.cos(phi))[:,None]*b+(sin*np.sin(phi))[:,None]*tangent
    alpha2=r**4
    integral=2*pi*(1-np.cos(theta))
    def eval(d,method):
        nl=np.maximum(0,d[...,2])
        h=V+d
        h*=1/np.maximum(1.e-15,np.linalg.norm(h,axis=-1,keepdims=True))
        vh=np.clip((V*h).sum(-1),0,1)
        nh=np.clip(h[...,2],0,1)
        F=.04+.96*(1-vh)**5
        a2=min(1.,alpha2+integral/(4*pi)) if method=='widened' else alpha2
        w=(1-nh*nh)+a2*nh*nh
        D=a2/(pi*w*w)
        vis=.5/(nl*np.sqrt(a2+(1-a2)*c*c)+c*np.sqrt(a2+(1-a2)*nl*nl))
        if method in ('area','isotropic'):
            area=integral/(4*pi)
            if method=='area':area/=max(.00001,vh)
            x=w-area
            g=np.sqrt(x*x+4*area*a2)
            D=((2*a2)/(g*(g+x)) if x>=0 else (.5-.5*x/g)/area)/pi
        flux=integral*nl*vis*D
        return float(np.mean(F*(flux if method=='quadrature' else np.minimum(1,flux))))
    return dict(theta=theta,view=v_angle,delta=offset,azimuth=azimuth,r=r,cosine=axis[2],
                quadrature=eval(samples,'quadrature'),**{method:eval(axis,method) for method in ('punctual','widened','area','isotropic')})
def test(tag,N=16384):
    out=scratch(tag)
    observations=[]
    for r in [.13,.2,.35,.5,188/255,.95]:
        for v in [0,30,60,75]:
            for t in [.015,.05,.15,.30]:
                for miss in [0,.5,1,1.5,3]:
                    for az in ([0] if miss==0 else [0,pi*.5,pi]):
                        observations.append(estimate(t,np.deg2rad(v),t*miss,az,r,int(N)))
    def table(values):
        result={}
        for method in ('punctual','widened','area','isotropic'):
            a=np.array([p['quadrature'] for p in values])
            b=np.array([p[method] for p in values])
            result[method]=dict(meanAbs=np.abs(a-b).mean(),rmse=np.sqrt(((a-b)**2).mean()),
                relativeFlux=(b-a).sum()/a.sum(),relativeL1=np.abs(a-b).sum()/a.sum(),count=len(a))
        return result
    stats={}
    for k,test in [('all',lambda p:True),('shiny',lambda p:p['r']<.5),('matte',lambda p:p['r']>=.5),
                   ('grazing',lambda p:p['view']>1),('horizon',lambda p:p['cosine']<np.sin(p['theta'])),
                   ('front',lambda p:p['view']<=.53)]:
        stats[k]=table([p for p in observations if test(p)])
        print(k,[(key,round(value['relativeL1'],4)) for key,value in stats[k].items()],flush=True)
    write(out/'study.json',dict(samples=int(N),metrics=stats,data=observations))
if __name__=='__main__':test(*sys.argv[1:])
