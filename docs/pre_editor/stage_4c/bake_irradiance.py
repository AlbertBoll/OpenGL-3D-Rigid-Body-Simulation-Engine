"""Project scene-linear panoramas onto world-space diffuse SH9 and retain the primary RGBE capture."""
import hashlib
import json
from pathlib import Path
import sys

try:
    import numpy as np
except ImportError:
    sys.path.insert(0,"C:/dev/GEngine-LocalProjects/RenderingShowcase-Sources/Tools/python")
    import numpy as np

def directions(w,h):
    lon=((np.arange(w)+.5)/w-.5)*2*np.pi
    lat=(np.arange(h)+.5)*np.pi/h
    a,b=np.meshgrid(lon,lat)
    rays=np.stack((np.sin(b)*np.cos(a),np.cos(b),np.sin(b)*np.sin(a)),axis=-1).reshape(-1,3)
    solid=np.repeat(2*np.pi/w * (np.cos(np.arange(h)*np.pi/h)-np.cos(np.arange(1,h+1)*np.pi/h)),w)
    return rays,solid

def basis(v):
    x,y,z=v.T
    return np.stack([np.full_like(x,.2820947918),.4886025119*y,.4886025119*z,.4886025119*x,
                     1.0925484306*x*y,1.0925484306*y*z,.3153915653*(3*z*z-1),
                     1.0925484306*x*z,.5462742153*(x*x-y*y)],axis=1)

def coefficients(rgb,v,omega):
    factors=np.array([1.]+[2/3]*3+[1/4]*5)
    return (basis(v).T@(omega[:,None]*rgb.reshape(-1,3)))*factors[:,None]

def irradiance(rgb,v,omega,normals):
    return np.maximum(0,normals@v.T)@(rgb.reshape(-1,3)*omega[:,None]/np.pi)

def write_rgbe(path,rgb):
    h,w,_=rgb.shape
    mantissa,exponent=np.frexp(rgb.max(axis=2))
    pixels=np.zeros((h,w,4),dtype="u1")
    lit=mantissa>1e-16
    pixels[lit,:3]=np.clip(np.ldexp(rgb[lit],8-exponent[lit,None]),0,255).astype("u1")
    pixels[lit,3]=(exponent[lit]+128).astype("u1")
    with path.open("xb") as stream:
        stream.write(f"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y {h} +X {w}\n".encode())
        for row in pixels:
            stream.write(bytes((2,2,w>>8,w&255)))
            for channel in row.T:
                for i in range(0,w,127):
                    chunk=channel[i:i+127]
                    stream.write(bytes((len(chunk),))+chunk.tobytes())

def bake(folder,output):
    coverage=json.loads((folder/"coverage.json").read_bytes())
    names=("shade","vault","shade-hold","vault-hold")
    radiance={n:np.load(folder/(n+".npy")) for n in names}
    h,w,_=radiance["shade"].shape
    v,omega=directions(w,h)
    assert abs(omega.sum()-4*np.pi)<1e-10
    index=np.arange(162)+.5
    y=1-2*index/len(index)
    phi=index*np.pi*(3-np.sqrt(5))
    normals=np.stack((np.sqrt(1-y*y)*np.cos(phi),y,np.sqrt(1-y*y)*np.sin(phi)),axis=1)
    coeff={n:coefficients(rgb,v,omega) for n,rgb in radiance.items()}
    estimates={n:irradiance(rgb,v,omega,normals) for n,rgb in radiance.items()}
    analysis={}
    for site,other in (("shade","vault"),("vault","shade")):
        held=estimates[site+"-hold"]
        prediction=basis(normals)@coeff[site]
        metric=lambda a:float(np.abs(a-held).mean())
        N=np.array([coverage["regions"][site]["normal"]])
        analysis[site]=dict(ownQuadratureMAE=metric(estimates[site]),ownSH9MAE=metric(np.maximum(0,prediction)),
            oppositeSiteSH9MAE=metric(np.maximum(0,basis(normals)@coeff[other])),
            compressionOnlyMAE=float(np.abs(prediction-estimates[site]).mean()),negativeComponents=int((prediction<0).sum()),
            targetNormalHeld=irradiance(radiance[site+"-hold"],v,omega,N)[0].tolist(),
            targetNormalSH9=(basis(N)@coeff[site])[0].tolist())
    hdr=output/"sponza-paving.hdr"
    write_rgbe(hdr,radiance["shade"])
    revision=hashlib.sha256(hdr.read_bytes()).hexdigest()
    scene=dict(environment=dict(id="4c92cf804ea8d76a",uri="project://Assets/Environments/Sponza Paving/Sponza Paving.geenvironment"),
        captureRevision=revision,captureGain=1.0,enabled=True,localSpecular=False,localDiffuse=True,boxProjection=False,
        origin=coverage["sites"]["shade"]["position"],minimum=[-0.75,-.42,-1.85],maximum=[3.5,3.30,3.10],blendDistance=.38,
        secondaryDiffuse=dict(enabled=True,parentCaptureRevision=revision,origin=coverage["sites"]["vault"]["position"],
             minimum=[-2.25,2.8,3.0],maximum=[4.8,5.25,5.96],blendDistance=.38,irradianceSH9=coeff["vault"].astype("f4").ravel().tolist()))
    (output/"sponza-irradiance.json").write_text(json.dumps(scene,indent=2)+"\n")
    result=dict(units="scene-linear E/pi",directions=len(v),normals=len(normals),panorama=revision,
                inputs={n:hashlib.sha256((folder/(n+".exr")).read_bytes()).hexdigest() for n in names},
                samples=analysis,shBasis="orthonormal real SH9, orders 0/1/2 scaled by 1, 2/3, 1/4")
    (folder/"representation.json").write_text(json.dumps(result,indent=2))

if __name__=="__main__":
    bake(Path(sys.argv[1]),Path(__file__).resolve().parent)
