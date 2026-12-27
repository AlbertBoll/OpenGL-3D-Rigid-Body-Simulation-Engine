"""Measure the two retained linear controls in the Editor display convention.

Use Blender's bundled Python for OpenImageIO and OCIO. Read-only on every
image, no rendering or additional view generation. Outputs numbers only.
"""
from pathlib import Path
import sys,json,shutil
import numpy as np
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'cinematic_bridge'))
from compact_display import bl,oiio,ocio,root,sha,read,D

def source(path,expected):
    assert sha(path)==expected,path

work=root/'logs/pre_editor/gameplay-g1'
config=bl/'4.5/datafiles/colormanagement/config.ocio'
source(config,read(D/'display1/comparison.json')['config'])
conf=ocio.Config.CreateFromFile(str(config))
staged=root/'bin/Development/Release/assets'
lut=staged/'Textures/AgX_Base_sRGB.rgb32f'
shader=staged/'Shaders/display.comp'
for p in (lut,shader):source(p,read(work/'build3/products.json')[p.relative_to(root).as_posix()])
cube=np.fromfile(lut,dtype='<f4').reshape(-1,3)
assert cube.shape==(57**3,3)

def read_array(p):
    f=oiio.ImageInput.open(str(p))
    assert f
    a=f.read_image(format=oiio.FLOAT)[:,:,:3]
    f.close()
    assert np.isfinite(a).all()
    return a

def agx(a,look=None):
    view=ocio.DisplayViewTransform(src='Linear Rec.709',display='sRGB',view='AgX')
    if look:view=ocio.GroupTransform(transforms=[
        ocio.LookTransform(src='Linear Rec.709',dst='Linear Rec.709',looks=look),view])
    proc=conf.getProcessor(view).getDefaultCPUProcessor()
    z=np.ascontiguousarray(a*2**1.43,dtype='f')
    proc.applyRGB(z)
    return z.clip(0.,1.)*255.

def shader_sample(rgb):
    # Independent tessellation of the staged stock 57^3 table on a sparse grid.
    matrix=np.array([[.559463047,.076233261,.065537510],
                     [.304775811,.787952395,.164542730],
                     [.135812941,.135774849,.769741528]],'f')
    p=np.log2(np.maximum((rgb*2**1.43)@matrix,1.17549435e-38))
    q=56*np.clip(p*.0400000028+.498957247,0.,1.)
    base=np.minimum(q.astype(int),55)
    f=q-base
    idx=np.argsort(-f,axis=-1,kind='stable')
    seq=np.take_along_axis(f,idx,axis=-1)
    weights=-np.diff(np.column_stack([np.ones(len(f)),seq,np.zeros(len(f))]),axis=1)
    offsets=np.array([1,57,57**2])
    keys=(base@offsets)[:,None]+np.column_stack([np.zeros(len(idx),int),offsets[idx].cumsum(axis=1)])
    v=(weights[:,:,None]*cube[keys]).sum(1).clip(0,1)
    c=v**2.4
    return np.where(c<=.00303993467,12.9232101*c,1.055*v-.055)*255

def grid(a):
    h,w=a.shape[:2]
    ids=(240*(np.arange(h)*135//h)[:,None]+np.arange(w)*240//w).ravel()
    luma=a@[.2126,.7152,.0722]
    return (np.bincount(ids,weights=luma.ravel())/np.bincount(ids)).reshape(135,240)[28:-1,1:-1]

def assess(key,short):
    recipe=read(work/'reference'/(key+'.json'))
    exr=work/'reference'/(key+'.exr')
    source(exr,recipe['linear'])
    linear=read_array(exr)
    base=agx(linear)
    old=agx(linear,recipe['look'])
    offline=read_array(exr.with_suffix('.png'))*255
    stock=np.abs(shader_sample(linear[::16,::16].reshape(-1,3))-base[::16,::16].reshape(-1,3))
    client=read_array(work/'finalEditor'/(short+'.png'))
    active=grid(client[91:1315,192:2368]*255)
    assert client.shape==(1360,2560,3) and linear.shape==base.shape==(1080,1920,3)
    reference=grid(base)
    err=np.abs(reference-active)
    return dict(editorY=float(active.mean()),referenceBaseY=float(reference.mean()),referenceOriginalY=float(grid(offline).mean()),
                meanAbs=float(err.mean()),p95Abs=float(np.percentile(err,95)),p10=[float(np.percentile(c,10)) for c in (active,reference)],
                maxBaseDifference=float(stock.max()),meanBaseDifference=float(stock.mean()),
                originalLookMeanCheck=float(abs(old-offline).mean()),cells=int(active.size))

if __name__=='__main__':
    assert shutil.disk_usage(work).free>40<<30 and sys.argv[1].isalnum()
    views={k:assess(k,s) for k,s in [('Moon Court','court'),('Silk Arcade','silk')]}
    print(views)
    assert all(r['maxBaseDifference']<.1 and r['originalLookMeanCheck']<.1 for r in views.values())
    result=dict(views=views,config=sha(config),cube=sha(lut),displayShader=sha(shader),ocio=ocio.__version__,
            method='Absolute display luma in 240 x 135 bins, excluding top 28 rows and one bin at other edges')
    with (work/(sys.argv[1]+'.json')).open('x') as f:json.dump(result,f,indent=2,allow_nan=False)
