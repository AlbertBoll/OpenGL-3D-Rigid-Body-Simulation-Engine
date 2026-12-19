"""Compare pixel-, sample- and stratum-sized filter support for high-frequency radiance."""
from variant import *
def filter_test(probe):
    call='geSampleSurface(emissiveMap, surfaceUV, fs_in.LocalPosition, fs_in.LocalNormal)'
    original='vec4 geBaseSample()'
    function="""#if defined(GENGINE_MESH_LIGHTS) && defined(GENGINE_EXTENDED_PBR)
vec4 meEmission(vec2 uv) {
    if(frameMapping!=0)
        return geSampleSurface(emissiveMap,uv,fs_in.LocalPosition,fs_in.LocalNormal);
    // Resolve averages the independently shaded MSAA samples. A full-pixel
    // filter at every stratum integrates over the footprint twice.
    vec2 st=uv*frameTiling;
    float stepSize=inversesqrt(float(max(1,gl_NumSamples)));
    return textureGrad(emissiveMap,st,dFdx(st)*stepSize,dFdy(st)*stepSize);
}
#endif

"""
    emission='''    color += ((frameTextureMask & 32u) != 0u)
        ? emissive * '''+call+'''.rgb
        : emissive;'''
    selector='''#ifdef GENGINE_MESH_LIGHTS
    color += ((frameTextureMask & 32u) != 0u) ? emissive*meEmission(surfaceUV).rgb : emissive;
#else
'''+emission+'''
#endif'''
    variants(probe,{'grad':[(original,function+original),(emission,selector)],
                    'center':[(call,call.replace('surfaceUV','fs_in.TexCoords'))]})
if __name__=='__main__':filter_test(sys.argv[1])
