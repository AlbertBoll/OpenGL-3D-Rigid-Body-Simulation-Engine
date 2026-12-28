"""Compare fixed-camera readbacks on the existing G2 image grids."""
import csv,sys
from pathlib import Path
import numpy as np
from PIL import Image
from evidence import W,G2,G1,read,sha,put
LABELS=['court','silk','lion','floor','hanging','grazing']
Y=np.array([.2126,.7152,.0722])
def array(out,i):
    return np.fromfile(out/f'{i}.rgba',dtype='u1').reshape(1080,1920,4)[::-1,:,:3]
def linear(out,i):
    return np.fromfile(out/f'{i}.half','<f2').reshape(1080,1920,4)[::-1,:,:3].astype('f')
def normal(p):
    return np.array(Image.open(p))[:,:,:3]
def bins(a):
    h,w=a.shape[:2]
    if w%240==0 and h%135==0:return a.astype('f').reshape(135,h//135,240,w//240,3).mean((1,3))
    ix=(240*(np.arange(h)*135//h)[:,None]+np.arange(w)*240//w).ravel()
    return np.stack([np.bincount(ix,weights=q.ravel())/np.bincount(ix) for q in a.transpose(2,0,1)],axis=-1).reshape(135,240,3)
def inside(p):
    a=normal(p)
    assert a.shape==(1360,2560,3)
    return a[91:1315,192:2368]
def compare(folder):
    out=W/folder
    for i,short in enumerate(LABELS):
        c=normal(G2/'compare01'/(short+'-control.png'))
        p=inside(G2/'editor03'/(short+'.png'))
        t=array(out,i)
        roi=slice(28,-1),slice(1,-1)
        a,b,d=[bins(v)[roi]@Y for v in (c,p,t)]
        print(short,'screen',np.round([a.mean(),b.mean(),d.mean(),abs(a-b).mean(),abs(a-d).mean(),abs(d-b).mean()],3))
        if short=='silk':
            for lab,r in [('control',c[880:1000,1120:1280]),('prior',p[997:1133,1269:1451]),('G3',t[880:1000,1120:1280]),
                          ('linear',linear(out,i)[880:1000,1120:1280])]:
                print(lab,'paving',np.round(r.mean((0,1),dtype=float),6),np.round((r@Y).mean(),6))
    print('Motion return exact',np.array_equal(array(out,1),array(out,9)),np.array_equal(array(out,6),array(out,8)))
    received=list(csv.DictReader((out/'received.csv').open()))
    timings={int(r['frame']):int(r['gpu_ns'])/1.e6 for r in csv.DictReader((out/'passes-1.csv').open())
        if r['pass']=='opaque' and r['gpu_ns']}
    for left in [0,106]:
        region=received[left+20:left+105]
        gpu=[timings[int(r['clock'])] for r in region if int(r['clock']) in timings]
        print(left,'frame ms',np.diff([int(r['qpc']) for r in region]).mean()/1.e4,
              'opaque GPU',np.mean(gpu) if gpu else '-',region[-1]['grid'],region[-1]['stationary'])
if __name__=='__main__':compare(sys.argv[1])
