"""Probe geometric normal validity and unresolved highlights on the same fixtures."""
from variant import *

base='    if(!gl_FrontFacing)N=-N;'
valid=r'''
    // When a smooth normal sends the reflected ray below the surface,
    // find the shortest correction towards the face in that normal plane.
    // Solve reflect(-V, normalize(N+t*g)).g = z. Keep the grazing limit
    // used by Cycles, including at nearly tangent view angles.
    float faceView=clamp(dot(V,geSunPlane),0.,1.);
    float faceNormal=dot(N,geSunPlane),nv=dot(N,V);
    float z=min(.9*faceView,.01);
    float gap=faceView+z-2.*nv*faceNormal;
    if(faceNormal<=0. || faceView<=0.)N=geSunPlane;
    else if(gap>0.){
        float a=faceView-z,b=nv-z*faceNormal;
        float d=sqrt(b*b+a*gap);
        float t=b<0. ? (d-b)/max(a,1.e-12) : gap/max(b+d,1.e-12);
        N=unitOr(N+t*geSunPlane,geSunPlane);
    }'''
filtering=r'''
    // Projected-space geometric GGX filtering. Use the maximum eigenvalue
    // of the smooth-normal covariance over one MSAA stratum. Texture
    // normals retain their own anisotropically filtered detail.
    vec3 smoothN=unitOr(fs_in.Normal,geSunPlane);
    vec3 nx=dFdx(smoothN),ny=dFdy(smoothN);
    float xx=dot(nx,nx),xy=dot(nx,ny),yy=dot(ny,ny);
    float width=xx+yy+sqrt((xx-yy)*(xx-yy)+4.*xy*xy);
    float kernel=width/(2.*PI*float(max(1,gl_NumSamples)));
    float alpha=max(.045,roughness);
    alpha*=alpha;
    roughness=sqrt(sqrt(min(1.,alpha*alpha+min(.18,kernel))));'''
def trial(probe):
    # Retain the same secondary-ray count and source separation.
    template=read(lab/(probe+'lobe7')/'metadata.json')['edits']
    variants(probe,{tag:template+[(base,base+code)] for tag,code in
             (('saa',filtering),('horizon',valid),('both',filtering+valid))})
def verify(tag):
    import numpy as np
    out=scratch(tag)
    rng=np.random.default_rng(1337)
    n=2**20
    # Use rotational invariance to align the face with +Z and the
    # tangential component of the shading normal with +X.
    cv=rng.uniform(0,1,n).astype('f')
    azimuth=rng.uniform(0,2*np.pi,n).astype('f')
    ct=rng.uniform(0,1,n).astype('f')
    cv[:1024]=np.geomspace(1.e-9,1.,1024)
    st=np.sqrt(np.maximum(0,1-ct*ct))
    stv=np.sqrt(np.maximum(0,1-cv*cv))*np.cos(azimuth)
    nv=st*stv+ct*cv
    h=np.minimum(.9*cv,.01)
    gap=cv+h-2*nv*ct
    a,b=cv-h,nv-h*ct
    d=np.sqrt(np.maximum(0,b*b+a*gap))
    t=np.where(gap>0,np.where(b<0,(d-b)/np.maximum(a,1.e-12),gap/np.maximum(b+d,1.e-12)),0)
    zz=ct+t
    inv=1/np.sqrt(st*st+zz*zz)
    corrected=np.clip((st*inv)*stv+(zz*inv)*cv,0,1)
    z=2*corrected*(zz*inv)-cv
    delta=abs(z[gap>0]-h[gap>0])
    assert np.isfinite(z).all() and delta.max()<2.e-6 and not t[gap<=0].any()
    # Independent check of the isotropic kernel bound against symmetric EVD.
    J=rng.uniform(-1,1,(50000,3,2))
    M=J.transpose(0,2,1)@J
    xx,xy,yy=M[:,0,0],M[:,0,1],M[:,1,1]
    top=xx+yy+np.sqrt((xx-yy)**2+4*xy**2)
    error=abs(top/2-np.linalg.eigvalsh(M)[:,-1])
    assert error.max()<1.e-12
    result=dict(orientations=n,corrected=int((gap>0).sum()),residual=float(delta.max()),
                differentials=len(J),eigenError=float(error.max()))
    write(out/'metrics.json',result)
    print(result)
if __name__=='__main__':trial(sys.argv[1]);verify(sys.argv[2])
