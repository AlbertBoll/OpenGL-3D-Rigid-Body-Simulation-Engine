"""Check per-sample geometric orientation and footprint on the same MSAA images."""
from variant import *
def scene(probe):
    src=(lab/probe/'Release/assets/Shaders/pbr_cascade_shadow.frag').read_text()
    pos=src.index('vec3 getNormalFromMap(')
    stop=src.index('// Material terms are shared',pos)
    header="""// A sample-frequency invocation does not require ordinary interpolants
// to be at the sample. Match the orientation to the surface address.
#ifdef GENGINE_MESH_LIGHTS
#define GE_ORIENTATION(attribute) interpolateAtSample(attribute,gl_SampleID)
#else
#define GE_ORIENTATION(attribute) (attribute)
#endif
"""
    chunk=src[pos:stop]
    normal=chunk
    for key in ['Normal','WorldTangent','WorldBitangent']:
        term='fs_in.'+key
        normal=normal.replace(term,'GE_ORIENTATION('+term+')')
    begin=src.index('    vec3 N = unitOr(fs_in.Normal, vec3(0, 1, 0));',src.index('void main()'))
    end=src.index('    DirectSurface surface = directSurface(N, V,',begin)
    chunk2=src[begin:end]
    corrected=chunk2.replace('unitOr(fs_in.Normal, vec3(0, 1, 0))','unitOr(GE_ORIENTATION(fs_in.Normal), vec3(0, 1, 0))')
    corrected=corrected.replace('eye.xyz - fs_in.FragPos * eye.w','eye.xyz - GE_ORIENTATION(fs_in.FragPos) * eye.w')
    edits=[(chunk,header+normal),(chunk2,corrected)]
    box=corrected.replace('width/(2.*PI*float(max(1,gl_NumSamples)))','width/(12.*float(max(1,gl_NumSamples)))')
    assert box!=corrected
    variants(probe,{'at':edits,'box':[(chunk,header+normal),(chunk2,box)]})
if __name__=='__main__':scene(sys.argv[1])
