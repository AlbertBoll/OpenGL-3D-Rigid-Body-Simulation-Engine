"""Hold the light estimator and texture LOD policy fixed. Align UV, roughness and normals to each sample."""
from variant import *
def test(probe):
    frag=(lab/probe/'Release/assets/Shaders/pbr_cascade_shadow.frag').read_text()
    mask='#ifdef GENGINE_SURFACE_MASK\n    vec2 uv=interpolateAtSample(fs_in.TexCoords,gl_SampleID);'
    pos=frag.index('    vec2 uvs = vec2(fs_in.TexCoords')
    samples=frag[pos:]
    a=samples.index('    vec4 baseTexel')
    tail=samples[a:].replace('fs_in.TexCoords','surfaceUV')
    coords="""    vec2 surfaceUV=GE_ORIENTATION(fs_in.TexCoords);
    vec2 uvs=surfaceUV*u_tiling;
"""
    variants(probe,{'uv':[(mask,mask.replace('#ifdef GENGINE_SURFACE_MASK','#if defined(GENGINE_SURFACE_MASK) || defined(GENGINE_MESH_LIGHTS)')),
                           (samples,coords+tail)]})
if __name__=='__main__':test(sys.argv[1])
