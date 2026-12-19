"""Use the same box area for each typed UV texture on a covered surface sample."""
from variant import *
def template(probe):
    src=(lab/probe/'Release/assets/Shaders/pbr_cascade_shadow.frag').read_text()
    helpers="""#if defined(GENGINE_MESH_LIGHTS) && defined(GENGINE_TYPED_MATERIAL)
vec4 meTexel(sampler2D image,vec2 st) {
    float width=inversesqrt(float(max(1,gl_NumSamples)));
    return textureGrad(image,st,dFdx(st)*width,dFdy(st)*width);
}
vec4 meSurfaceTexel(sampler2D image,vec2 uv,vec3 localPosition,vec3 localNormal) {
    if(frameMapping!=0)return geSampleSurface(image,uv,localPosition,localNormal);
    return meTexel(image,uv*frameTiling);
}
#else
#define meTexel texture
#define meSurfaceTexel geSampleSurface
#endif

"""
    a=src.index('vec4 geBaseSample()')
    b=src.index('layout (std140)',a)
    c=src.index('    vec2 surfaceUV=GE_ORIENTATION')
    color=src[a:b].replace('geSampleSurface(','meSurfaceTexel(')
    maps=src[c:].replace('geSampleSurface(','meSurfaceTexel(').replace('texture(normalMap,uvs)','meTexel(normalMap,uvs)')
    return [(src[a:b],helpers+color),(src[c:],maps)]
if __name__=='__main__':
    source=sys.argv[1]
    variants(source,{'area':template(source)})
