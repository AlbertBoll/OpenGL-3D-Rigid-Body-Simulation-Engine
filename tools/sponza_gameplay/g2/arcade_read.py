"""Cross-check the unresolved Silk Arcade floor with registered hits and a single multilayer EXR."""
import sys
from pathlib import Path

if __name__=='__main__':
    if sys.argv[1]=='packed':
        from check_signal import *
        label,pack=sys.argv[2:]
        assert label.startswith('arcade') and pack.startswith('package') and label.isalnum() and pack.isalnum()
        crop=read(W/label/'crop.json')
        rec,report,p,lane,a,m,row,visible,opposite=queries()
        l,t,r,b=crop['bounds']
        idx=np.flatnonzero(visible & (p[:,0]==rec['labels'].index(crop['camera'])) &
                 (p[:,1]>=l)&(p[:,1]<r)&(p[:,2]>=t)&(p[:,2]<b))
        assert len(idx)==520 and all(m['rows'][i]['material']=='floor_01' for i in row[idx])
        assert (a[idx,0]==3).all()
        cfg=read(T/'structure.json')
        proof=read(W/pack/'package.json')
        assert proof['config']==sha(T/'structure.json') and proof['gehf']==sha(W/pack/HIGH)
        grid=cfg['grid']
        panels=np.memmap(W/pack/HIGH,'<u4','r',offset=56+4*grid[10],shape=(grid[7],6))
        assert hashlib.sha256(panels).hexdigest()==proof['encoding']['planes']['sha']
        tri=words(G/'world.f32',9,'<f4').reshape(-1,3,3)[lane[idx]//2].astype(float)
        normal=unit(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]))*np.where(lane[idx,None]&1,-1.,1.)
        uv=words(W/'query02/query.bin',3)[idx,1:].view('<f4')
        point=tri[:,0]+(tri[:,1]-tri[:,0])*uv[:,0,None]+(tri[:,2]-tri[:,0])*uv[:,1,None]
        box=read(G/'input.gescene')['view']['localLightingProbe']
        assert np.all(point[:,2]>box['maximum'][2]) and box['localSpecular'] and not box['localDiffuse']
        ids=a[idx,1:4]
        weights=a[idx,4:].view('<f4')
        assert (weights>=0).all() and np.allclose(weights.sum(1),1.)
        coeff=decode(panels[ids].reshape(-1,6)).reshape(-1,3,9,3)
        signal=np.einsum('ij,ijkl->ikl',weights,coeff)
        light=np.maximum(0.,np.einsum('ij,ijk->ik',basis(normal),signal))
        out=dict(source=sha(Path(__file__)),package=sha(W/pack/'package.json'),query=sha(W/'query02/record.json'),
             result=sha(W/'support02/result.bin'),crop=sha(W/label/'crop.json'),hits=len(idx),material='floor_01',
             boxUpper=box['maximum'],minimum=point.min(0),maximum=point.max(0),normal=normal.mean(0),
             fieldMean=light.mean(0),fieldY=float((light@Y).mean()),tapCount=len(np.unique(ids[weights>0])))
        write(W/label/'packed.json',out)
        print(out)
    else:
        # Run this half with the same bundled OpenImageIO and OCIO as compare.
        from compare import *
        mode,label,table=sys.argv[1:]
        assert mode=='passes' and label.startswith('arcade') and table.startswith('compare') and label.isalnum() and table.isalnum()
        path=W/label
        meta=read(path/'crop.json')
        entry=read(path/'packed.json')
        assert sha(Path(__file__))==entry['source'] and sha(path/'crop.json')==entry['crop']
        file=path/'paving.exr'
        assert sha(file)==meta['file'] and not meta['adaptive'] and not meta['denoised']
        image=oiio.ImageInput.open(str(file))
        channels=list(image.spec().channelnames)
        a=image.read_image(format=oiio.FLOAT)
        image.close()
        l,t,r,b=meta['bounds']
        assert a.shape[:2]==(b-t,r-l) and np.isfinite(a).all()
        def rgb(passName):
            return a[:,:,[channels.index('ViewLayer.'+passName+'.'+letter) for letter in 'RGB']]
        summed=rgb('Emit')
        passes={}
        for cat in ['Diff','Gloss','Trans']:
            for term in ['Dir','Ind']:
                v=rgb(cat+term)*rgb(cat+'Col')
                passes[cat+term]=v
                summed+=v
        error=abs(summed-rgb('Combined'))
        assert error.max()<1.e-5
        y=np.array([.2126,.7152,.0722])
        def avg(v):return float(np.mean(v@y))
        def display(v):return avg(agx(np.ascontiguousarray(v).copy()))
        total=rgb('Combined')
        overview=read(W/table/'comparison.json')
        targets=overview['views'][meta['camera']]
        off=G1/'reference/Silk Arcade.exr'
        source(off,targets['offline'])
        original=read_array(off)[t:b,l:r]
        editor={}
        for item,img in [('g1',G1/'finalEditor/silk.png'),('g2',W/overview['editor']/'silk.png')]:
            source(img,targets[item])
            pixels=inside(read_array(img))
            editor[item]=avg(pixels[round(t*17/15):round(b*17/15),round(l*17/15):round(r*17/15)])
        out=dict(packed=sha(path/'packed.json'),table=sha(W/table/'comparison.json'),formula='color * lighting, linear Rec.709',
             passEnergy={k:avg(v) for k,v in passes.items()},combinedY=avg(total),reconstruction=float(error.max()),
             glossyFraction=avg(passes['GlossInd'])/avg(total),diffuseIndirect=rgb('DiffInd').mean((0,1),dtype=float).tolist(),
             diffuseIndirectY=avg(rgb('DiffInd')),display=dict(**editor,control=display(original),full=display(total),
             diffuseAndGlossyDirect=display(passes['DiffDir']+passes['DiffInd']+passes['GlossDir'])))
        with (path/'measurement.json').open('x') as f:json.dump(out,f,indent=1,allow_nan=False)
        print(out)
