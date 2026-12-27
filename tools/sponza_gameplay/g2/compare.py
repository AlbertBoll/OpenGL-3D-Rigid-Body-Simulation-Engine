"""Measure ordinary Editor presentations and scene-linear Cycles controls with G1's display transfer."""
from pathlib import Path
import sys,json,math,shutil,hashlib
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE.parent))
from display_check import np,oiio,ocio,root,work as G1,read,read_array,config,agx,grid,lut,shader,source,sha,shader_sample
W=G1.parent/'gameplay-g2'
G=W/'dgeo'
views={'Moon Court':'court','Silk Arcade':'silk','Lion relief':'lion','Floor lanterns':'floor',
       'Hanging lanterns':'hanging','Grazing paving':'grazing'}
old=read(G1/'matched.json')
entry=read(W/'entry.json')
query=W/'query02'
geometry=read(G/'meta.json')
registration=read(query/'record.json')
assert registration['geometry']==geometry['world'] and sha(config)==old['config']
assert sha(query/'query.bin')==registration['query'] and sha(query/'pixels.bin')==registration['pixels']
hits=np.memmap(query/'query.bin','<u4','r').reshape(-1,3)
screen=np.memmap(query/'pixels.bin','<f4','r').reshape(-1,3)
world=np.memmap(G/'world.f32','<f4','r').reshape(-1,3,3)
poses={e['name']:e for e in read(G/'input.gescene')['entities'] if 'camera' in e}
def inside(a):
    assert a.shape==(1360,2560,3)
    return a[91:1315,192:2368]*255.
def bins(a):
    h,w=a.shape[:2]
    ids=(240*(np.arange(h)*135//h)[:,None]+np.arange(w)*240//w).ravel()
    return np.stack([np.bincount(ids,weights=q.ravel())/np.bincount(ids) for q in a.transpose(2,0,1)],axis=-1).reshape(135,240,3)
def at_camera(name):
    record=poses[name]
    cam=registration['camera'][name]
    m=np.eye(4)
    tr=record['transform']
    x,y,z,w=tr['rotationXYZW']
    m[:3,:3]=[[1-2*y*y-2*z*z,2*x*y-2*z*w,2*x*z+2*y*w],
              [2*x*y+2*z*w,1-2*x*x-2*z*z,2*y*z-2*x*w],
              [2*x*z-2*y*w,2*y*z+2*x*w,1-2*x*x-2*y*y]]
    m[:3,3]=tr['position']
    assert np.max(abs(m[:3]-np.array(cam['matrix'])[:3]))<1.e-5
    return record['camera'],m
def view_masks(name):
    # Each screen bin is counted once per applicable material class. Material
    # boundaries may share bins. Only first-hit geometry contributes.
    rows=geometry['rows']
    ids=np.flatnonzero(screen[:,0]==registration['labels'].index(name))
    row=np.searchsorted(np.cumsum([r['count'] for r in rows]),hits[ids,0]//2,side='right')
    n=len(ids)-int(np.array([r['two'] for r in rows])[row].sum())//2
    ids=ids[:n]
    row=row[:n]
    iy,ix=(screen[ids,1:]//8).astype(int).T[::-1]
    mat=np.array([r['material'] for r in rows])[row]
    q=hits[ids]
    side=q[:,0]&1
    cloth=np.char.startswith(mat,'Velvet')
    floor=mat=='floor_01'
    arch=(mat=='arch_stone_wall_01')|np.char.startswith(mat,'ceiling_plaster')
    def region(sel):
        a=np.zeros((135,240),bool)
        a[iy[sel],ix[sel]]=True
        return a
    near=np.zeros(len(q),bool)
    if floor.any():
        t=world[q[floor,0]//2].astype(float)
        uv=q[floor,1:].view('<f4')
        xyz=t[:,0]+(t[:,1]-t[:,0])*uv[:,0,None]+(t[:,2]-t[:,0])*uv[:,1,None]
        loc=xyz[:,[0,2]]
        lights=read(G1/'rig/fixtures.json')['configs']['C']
        distance=np.min([np.linalg.norm(loc-np.array(r['position'])[[0,2]],axis=1) for r in lights[23:]],axis=0)
        near[floor]=distance<.45
    groups=dict(vault=arch&(iy<65),lion=mat=='ornament_lion',front=cloth&(side==0),reverse=cloth&(side==1),
             floor=floor,foot=near,fixture=row>=349,wall=np.char.startswith(mat,'door_stoneframe'),
             column=np.char.startswith(mat,'column'),decal=mat=='dirt_decal')
    return {k:region(v) for k,v in groups.items() if v.any()}

def compare(control,prior,test,regions):
    luma=np.array([.2126,.7152,.0722])
    y=control@luma
    valid=np.zeros_like(y,dtype=bool)
    valid[28:-1,1:-1]=True
    d10=float(np.percentile(y[valid],10))
    fields=dict(all=valid,dark=y<=d10,**regions)
    summary={}
    for label,mask in fields.items():
        use=valid&mask
        if not use.any():continue
        expected=y[use]
        row=dict(count=int(len(expected)),target=float(expected.mean()),refP10=float(np.percentile(expected,10)))
        for k,rgb in [('g1',prior),('g2',test)]:
            if rgb is None:continue
            measured=rgb[use]@luma
            err=measured-expected
            row[k]=dict(mean=float(measured.mean()),p10=float(np.percentile(measured,10)),
                         bias=float(err.mean()),mae=float(abs(err).mean()),p95=float(np.percentile(abs(err),95)),
                         rgb=float(abs(rgb[use]-control[use]).mean()))
        summary[label]=row
    return summary

def scan(name,short,editor,folder):
    cam,m=at_camera(name)
    original=name in old['views']
    path=G1/'reference' if original else folder
    rec=read(path/(name+'.json'))
    file=path/(name+'.exr')
    assert rec['camera']==name and rec['depth']==[10,6,5] and rec['spp']==96 and rec['texture']=='OFF'
    assert rec['device']=='cpu' and rec['seed']==31397 and rec['transform']==cam['toneMapping']=='AgX'
    assert abs(rec['ev']-cam['exposureEV'])<1.e-5 and abs(cam['exposureEV']-1.43)<1.e-5
    assert np.max(abs(m-np.array(rec['matrix'])))<1.e-5 and rec['fit']=='HORIZONTAL'
    vfov=math.degrees(2*math.atan(.5*rec['sensor']*9/16/rec['lens']))
    assert abs(rec['shiftY']*16/9-cam['shiftY'])<1.e-5 and abs(vfov-cam['verticalFovDegrees'])<1.e-4
    if original:assert entry['original'][file.relative_to(root).as_posix()]==rec['linear']
    else:assert rec['scene']==sha(G/'input.gescene') and rec['rig']==sha(G1/'rig/fixtures.json')
    source(file,rec['linear'])
    signal=read_array(file)
    assert list(signal.shape[:2][::-1])==rec['dims']
    display=agx(signal)
    stock=np.abs(shader_sample(signal[::16,::16].reshape(-1,3))-display[::16,::16].reshape(-1,3))
    assert stock.max()<.1
    base=G1/'finalEditor'/(short+'.png')
    source(base,entry['original'][base.relative_to(root).as_posix()])
    a=inside(read_array(base))
    r=bins(display)
    before=bins(a)
    after=None
    if editor:
        latest=editor/(short+'.png')
        b=inside(read_array(latest))
        after=bins(b)
    metrics=compare(r,before,after,view_masks(name))
    assert metrics['all']['count']==25228
    if original:
        g1=old['views'][name]
        assert abs(metrics['all']['target']-g1['referenceBaseY'])<1.e-5
        assert abs(metrics['all']['g1']['mean']-g1['editorY'])<1.e-5
        assert abs(metrics['all']['g1']['mae']-g1['meanAbs'])<1.e-5
    probe={}
    for x,y in registration['patches'].get(name,[]):
        # Center top toolbar obstructs the (1044,26) location in both UIs.
        if y<65:
            probe[f'{x},{y}']=dict(hidden='Use the surface and decoded transport witness only.')
            continue
        data={}
        for tag,item in [('offline',r),('g1',before),('g2',after)]:
            if item is None:continue
            sl=item[y//8-1:y//8+2,x//8-1:x//8+2]
            data[tag]=float((sl@[.2126,.7152,.0722]).mean())
        probe[f'{x},{y}']=data
    summary=dict(g1=sha(base),g2=sha(latest) if editor else None,offline=rec['linear'],config=sha(path/(name+'.json')),
               resolution=rec['dims'],maxBaseDifference=float(stock.max()),comparisons=metrics,local=probe)
    return summary,display

def main(control,session,key):
    assert control.isalnum() and session.isalnum() and key.isalnum() and key.startswith('compare')
    folder=W/control
    pilot=session=='pilot'
    editor=None if pilot else W/session
    if not pilot:
        assert session.startswith('editor') and read(editor/'cost.json')['clean'] and read(folder/'cost.json')['code']==0
        assert shutil.disk_usage(W).free>40<<30
        dest=W/key
        dest.mkdir()
    measured={}
    for name,short in views.items():
        if pilot and name not in old['views']:
            print(name,{k:int(v[28:-1,1:-1].sum()) for k,v in view_masks(name).items()})
            at_camera(name)
            continue
        result,rgb=scan(name,short,editor,folder)
        print(name,result['comparisons']['all'],result['comparisons']['dark'],flush=True)
        if not pilot:
            # A single native sRGB display transform of the existing linear
            # control, with no contrast look, crop, scaling or annotation.
            out=dest/(short+'-control.png')
            o=oiio.ImageOutput.create(str(out))
            h,w=rgb.shape[:2]
            assert o.open(str(out),oiio.ImageSpec(w,h,3,oiio.UINT8))
            assert o.write_image(np.rint(rgb).astype('uint8')) and o.close()
            assert abs(read_array(out)*255.-rgb).max()<.501
            result['render']=sha(out)
        measured[name]=result
    if not pilot:
        summary=dict(views=measured,old=sha(G1/'matched.json'),lut=sha(lut),shader=sha(shader),
               transfer=sha(config),ocio=ocio.__version__,script=sha(Path(__file__)),editor=session,
               region=[192,91,2176,1224],grid=[240,135],omit=[28,1,1,1],upper=65,votiveRadius=.45)
        with (dest/'comparison.json').open('x') as f:json.dump(summary,f,indent=1,allow_nan=False)
if __name__=='__main__':main(*sys.argv[1:])
