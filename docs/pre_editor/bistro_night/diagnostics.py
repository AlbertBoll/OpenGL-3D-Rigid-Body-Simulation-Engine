"""Material, texture-frequency and directional diagnostics. Never used to shade a frame."""
from geometry import *
from compare import *
from collections import Counter
from scipy.ndimage import minimum_filter, maximum_filter
def layer(view,folder):
    triid=np.fromfile(lab/folder/(view+'.depth'),'<u4')[1::2]
    source=read((lab/folder).parent/'mesh/mesh.json')
    assert source['mats']==mesh['mats']
    idx=np.searchsorted([r['first'] for r in source['rows']],triid,side='right')-1
    mat=np.array([r['mat'] for r in source['rows']])[idx]
    return np.where(triid<source['count'],mat,-1).reshape(675,1200)
def scan(a,b,m):
    y,z=luma(a),luma(b)
    interior=(maximum_filter(m,5)==minimum_filter(m,5))
    u=y-gaussian_filter(y,1.3);v=z-gaussian_filter(z,1.3)
    rows={}
    for k,n in Counter(m[interior].ravel()).most_common():
        if n<300 or k<0:continue
        selected=(m==k)&interior
        f=u[selected];g=v[selected]
        num=lambda x:float(np.mean(x))
        name=names[k]
        rows[name]=dict(count=n,render=num(y[selected]),target=num(z[selected]),
           error=num(np.abs((a-b)[selected])),rgb=(a-b)[selected].mean(0),dark=num(y[selected]<12),
           delta=num(y[selected]-z[selected]),renderDetail=num(abs(f)),targetDetail=num(abs(g)),
           corr=float(np.dot(f,g)/max(1.e-10,np.linalg.norm(f)*np.linalg.norm(g))))
    return rows
def at(p):
    with Image.open(p) as im:return np.array(im.convert('RGB').resize((1200,675),Image.Resampling.LANCZOS),'f')
def measure(tag,depth,render,view,compare,ref):
    a=at(lab/render/(view+'.png'));b=at(target if compare=='owner' else lab/compare/(ref+'.png'))
    m=layer(view,depth)
    rows=scan(a,b,m)
    for k,r in list(rows.items())[:14]:
        print(k[:32],r['count'],*np.round([r['error'],r['render'],r['target'],r['renderDetail'],r['targetDetail'],r['corr']],2))
    write(scratch(tag)/'materials.json',dict(layers=rows,render=render,view=view,compare=compare,reference=ref))
if __name__=='__main__':measure(*sys.argv[1:])
