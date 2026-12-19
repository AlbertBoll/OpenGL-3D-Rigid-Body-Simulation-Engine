"""Measure linear renderer output with the three installed display transforms."""
from paths import *
import subprocess
import numpy as np
from PIL import Image
def exr(path):
    # Use the same offline decoder as the Cycles installation.
    prog="import OpenImageIO as oiio,sys,numpy as np; p=oiio.ImageInput.open(sys.argv[1]); a=p.read_image(format=oiio.FLOAT); sys.stdout.buffer.write(a[:,:,:3].tobytes())"
    return np.frombuffer(subprocess.check_output([str(blender/'4.5/python/bin/python.exe'),'-B','-c',prog,str(path)],cwd=lab),'<f4').reshape(1080,1920,3)
def raw(a,ev):
    c=np.clip(a*(2.**ev),0,1)
    return np.where(c<=.0031308,12.92*c,1.055*c**(1./2.4)-.055)*255.
def filmic(h,ev):
    # Narkowicz 2016 fit. Use the curve on linear RGB before sRGB encoding.
    c=h*2.**float(ev)
    return raw(c*(2.51*c+.03)/(c*(2.43*c+.59)+.14),0)
def softFilmic(h,ev):
    # The review shoulder and the earlier filmic pilot have the same
    # value and derivative at scene-linear white after exposure.
    x=h*2.**float(ev)
    u=1.-.8037974683544302
    w=1.-u/np.sqrt(1.+2.*1.0795222539812164*np.maximum(x-1,0))
    return raw(np.where(x>1,w,x*(2.51*x+.03)/(x*(2.43*x+.59)+.14)),0)
def agx(a,ev):
    lut=np.fromfile(release/'assets/Textures/AgX_Base_sRGB.rgb32f','<f').reshape((57**3,3))
    M=np.array([[.559463047,.076233261,.065537510],[.304775811,.787952395,.164542730],[.135812941,.135774849,.769741528]],'f')
    rgb=np.maximum(a.reshape(-1,3),0)*np.float32(2.**float(ev))
    p=56.*np.clip(np.log2(np.maximum(rgb@M,1.17549435e-38))*.0400000028+.498957247,0,1)
    cell=np.minimum(p.astype('i'),55)
    f=p-cell.astype('f')
    k=np.array([1,57,57*57],'i')
    first=k[f.argmax(axis=1)]
    last=k[2-f[:,::-1].argmin(axis=1)]
    low,mid,high=[x[:,None] for x in np.sort(f,axis=1).T]
    at=cell@k
    end=at+k.sum()
    h=(1.-high)*lut[at]+(high-mid)*lut[at+first]+(mid-low)*lut[end-last]+low*lut[end]
    c=np.maximum(h,0.)**2.4
    return np.clip(np.where(c<=.00303993467,c*12.9232101,1.055*c**(1/2.4)-.055),0.,1.).reshape(a.shape)*255.
def neutral(rgb,ev):
    a=rgb*np.float32(2.**float(ev))
    black=a.min(axis=2,keepdims=True)
    a-=np.where(black<.08,black-6.25*black*black,.04)
    peak=np.maximum(1.e-7,a.max(axis=2,keepdims=True))
    shoulder=1.-.0576/(np.maximum(.76,peak)-.52)
    saturation=1./(1.+.15*(peak-shoulder))
    return raw(np.where(peak<.76,a,a*(shoulder*saturation/peak)+shoulder*(1.-saturation)),0)
def display(a,fn,ev):
    return Image.fromarray(np.rint(fn(a,ev)).astype('uint8'))
if __name__=='__main__':
    out=scratch(sys.argv[1])
    frame=exr(lab/'pilot/cafe.exr')
    ref=np.array(Image.open(target).convert('RGB'),float)
    def stats(a):
        return [*a.mean((0,1)),*np.percentile(a@[.2126,.7152,.0722],[5,50,90,99]),(a.max(2)>=254.5).mean()*100]
    report={'original':stats(ref)}
    for f in [raw,neutral,agx]:
        for ev in [6.5,7,7.5,8]:
            key=f.__name__+str(ev)
            a=f(frame,ev)
            report[key]=stats(a)
            display(frame[::2,::2],f,ev).save(out/(key+'.png'))
    write(out/'study.json',report)
    for k,v in report.items():print(k,np.round(v,2))
