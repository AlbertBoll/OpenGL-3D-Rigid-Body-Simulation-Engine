"""Receiver-plane sampling for lighting evaluation, never referenced by runtime or packaging."""
import numpy as np
from paths import *
def probe_points(tag):
    out=scratch(tag)
    ground={q['name']:q for q in read(base_lab/'ground/supports.json').values()}
    points={'stand':ground['Vespa']['foot'][0],'back':ground['Vespa']['foot'][2],
            'pivot':ground['Paris_StreetPivot']['foot'][0],'menu':ground['MenuSign_01']['foot'][3],
            'chair':[-3.2204642,.37058723,-6.385224]}
    np.array(list(points.values()),'<f4')[:,[0,2]].tofile(out/'points.bin')
    write(out/'points.json',points)
if __name__=='__main__':probe_points(sys.argv[1])
