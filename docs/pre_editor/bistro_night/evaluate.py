from variant import *
def study(probe):
    src=next((lab/probe/'Release/assets').rglob('pbr_cascade_shadow.frag'))
    fragment=src.read_text()
    start=fragment.index('// Use measured visible solid angle')
    stop=fragment.index('vec3 meEvaluate',start)
    old=fragment[start:stop].rstrip()
    new=(here/'aperture.glsl').read_text().rstrip()
    conv='tangentNormal.xy *= vec2(normalStrength, normalConvention == 0 ? -normalStrength : normalStrength);'
    variants(probe,{
        'cap':[(old,new)],
        'positive':[(conv,conv+'\n#ifdef GENGINE_MESH_LIGHTS\n    if(normalConvention==0)tangentNormal.y*=-1.;\n#endif')],
        'flat':[(conv,conv+'\n#ifdef GENGINE_MESH_LIGHTS\n    if(normalConvention>=0)tangentNormal=vec3(0,0,1);\n#endif')],
        'noindirectspec':[('PI*bounce+F*broad;', 'PI*bounce+(meGeometry[1]!=4u?F*broad:vec3(0.));')]
    })
if __name__=='__main__':study(sys.argv[1])
