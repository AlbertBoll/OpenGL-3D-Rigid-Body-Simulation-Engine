"""Read already-rendered pairs and apply the original Blender OCIO look to solver outputs."""
from pathlib import Path
import sys,os,json,hashlib,shutil
import numpy as np
root=Path(__file__).resolve().parents[2]
lab=root/'logs/pre_editor'
old=lab/'sponza-cinematic'
D=lab/'cinematic-2cr'
bl=Path(sys.executable).resolve().parents[3]
dll=os.add_dll_directory(str(bl/'blender.shared'))
import OpenImageIO as oiio
import PyOpenColorIO as ocio
def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def read(path):return json.loads(path.read_bytes())
def source(path,key):
    assert sha(path)==key
    f=oiio.ImageInput.open(str(path))
    assert f
    rgb=f.read_image(format=oiio.FLOAT)
    f.close()
    assert rgb.shape[:2]==(1080,1920)
    return rgb[:,:,:3].copy()
def run(label):
    assert label.isalnum() and shutil.disk_usage(root).free>40<<30
    out=D/label
    out.mkdir()
    doc=read(D/'plan1/schedule.json')
    assert sha(old/'manifest.json')=='14aaadfb236a9b83b7e8ce27e888396db0b4d5605a0ac004143105e8ef670c03'
    refs=read(old/'manifest.json')['sets']['native-night-final']['frames']
    cfg=bl/'4.5/datafiles/colormanagement/config.ocio'
    conf=ocio.Config.CreateFromFile(str(cfg))
    look='AgX - Medium High Contrast'
    proc=conf.getProcessor(ocio.GroupTransform(transforms=[
        ocio.LookTransform(src='Linear Rec.709',dst='Linear Rec.709',looks=look),
        ocio.DisplayViewTransform(src='Linear Rec.709',display='sRGB',view='AgX')])).getDefaultCPUProcessor()
    def display(rgb):
        z=np.ascontiguousarray(rgb*2**1.43,dtype='f4')
        proc.applyRGB(z)
        return z.clip(0,1)*255
    inputs=D/'metrics1/linear.npz'
    source_images=np.load(inputs)
    history=dict(look=look,ev=1.43,config=sha(cfg),ocio=ocio.__version__,sceneLinear=sha(inputs),regions={})
    frames={}
    samples={}
    for j,(name,camera,x,y,w,h) in enumerate(doc['tiles']):
        a=refs[camera]
        assert a['look']==look and abs(a['ev']-1.43)<1.e-5 and a['transform']=='AgX'
        if camera not in frames:
            path=old/'jobs/native-night-final'/camera
            frames[camera]=source(path.with_suffix('.exr'),a['linear']),source(path.with_suffix('.png'),a['display'])*255
        ref,png=[v[y:y+h,x:x+w] for v in frames[camera]]
        stat={}
        samples[str(j)+'approved']=png
        for k in ['roundtrip','control','diffuse','bounded','compact','noDirectCompression']:
            rgb=ref if k=='roundtrip' else source_images[str(j)+k]
            image=display(rgb)
            samples[str(j)+k]=image
            diff=abs(image-png)
            entry=dict(beautyL1=float(abs(rgb-ref).sum()/ref.sum()),codeMAE=float(diff.mean()),codeMax=float(diff.max()),
                     codeP95=float(np.percentile(diff,95)),Y=float((rgb@[.2126,.7152,.0722]).mean()))
            if k not in ('roundtrip','control'):
                err=abs(image-samples[str(j)+'control'])
                entry.update(vsControl=float(err.mean()),maxControl=float(err.max()),pixelsOver5=int((err.max(2)>5).sum()))
            stat[k]=entry
        stat['camera']=camera
        history['regions'][name]=stat
        print(name,[(k,round(v['codeMAE'],3),round(v['beautyL1']*100,3)) for k,v in stat.items() if isinstance(v,dict)])
    np.savez(out/'display.npz',**samples)
    with (out/'comparison.json').open('x') as f:json.dump(history,f,indent=2)
if __name__=='__main__':run(sys.argv[1])
