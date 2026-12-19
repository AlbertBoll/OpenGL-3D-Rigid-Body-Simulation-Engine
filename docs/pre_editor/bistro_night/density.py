"""Adapt only spatial sampling frequency. Every side and light remains eligible."""
from paths import *
import numpy as np
def density(tag):
    out=scratch(tag,3)
    source=lab/'guide/guides.bin'
    contacts=lab/'contact/contact.bin'
    survey=np.memmap(source,'<f4','r').reshape(-1,10)
    L,H,peak,mean,lo,occupancy,maximum,nearest=survey[:,:8].T
    material,initial=survey[:,8:10].view('<u4').T
    close,hits,partial,open_fraction=np.fromfile(contacts,'<f4').reshape(-1,4).T
    # Dimensionless relative flux drives error allocation. The bounded peak
    # keeps an isolated hot sample on a very large roof from taking the
    # entire atlas. Spatial variation and mixed contacts demand extra detail.
    flux=(np.minimum(peak,4*mean+.0001)*.14+mean*.86)*1000
    contrast=np.clip((peak-lo)/(mean+peak+.0001),0,1)
    scale=1+8*contrast+5*maximum/(1+4*occupancy)+4*occupancy
    crossing=4*partial*open_fraction
    base=3+72*scale*flux**1.5/(1+flux**1.5/5)
    detail=730*np.minimum(2,flux)**1.6*crossing/(1+7*occupancy)
    spacing=1/np.sqrt(base+detail)
    assert np.isfinite(spacing).all() and spacing.min()>0
    spacing.astype('<f').tofile(out/'spacing.bin')
    columns=np.ceil(L/spacing)
    estimate=np.where((L>1.45*spacing)&(H>=1e-7),1+columns+np.ceil(.5*L*H/spacing**2+columns*np.minimum(H/spacing,1)*.23),1)
    offsets=np.fromfile(lab/'first/links.bin','<u4').reshape(-1,3)[:,0]
    words=np.add.reduceat(np.diff(offsets).astype('d'),np.cumsum(initial,dtype='i8')-initial)/initial
    report=dict(guide=sha(source),contacts=sha(contacts),sides=len(spacing),pilot=int(initial.sum()),estimated=int(estimate.sum()),
                estimatedBytes=int((estimate*(12+4*words)).sum()),spacing=np.percentile(spacing,[0,5,25,50,75,95,100]),
                sha=sha(out/'spacing.bin'))
    print(report)
    write(out/'record.json',report)
if __name__=='__main__':density(sys.argv[1])
