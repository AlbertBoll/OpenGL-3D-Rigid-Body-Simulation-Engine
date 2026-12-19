"""Single-variable cost controls for the selected visual shader. Never install these fragments."""
from variant import *
def probes(editorName):
    # The reader admits this scene only as GEHF v4. A runtime predicate
    # keeps interface validation, textures, coverage and the other terms live.
    guard='meGeometry[1]!=4u'
    direct=[('        if(n>0u){\n            uint next=0u;',
             f'        if(!({guard}))continue;\n        if(n>0u){{\n            uint next=0u;')]
    reflections=[('    if(roughness<.48 && mirror<1.)',f'    if({guard} && roughness<.48 && mirror<1.)'),
                 ('    if(mirror>0.){',f'    if({guard} && mirror>0.){{')]
    area=[('            float mass=meBoundary(s,L,nl,rad);',
           f'            float mass={guard}?meBoundary(s,L,nl,rad):0.;')]
    variants(editorName,{'NoDirect':direct,'NoTrace':reflections,'NoBoth':direct+reflections,'NoBoundary':area})
if __name__=='__main__':probes(sys.argv[1])
