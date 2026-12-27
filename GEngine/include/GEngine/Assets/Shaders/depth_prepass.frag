#version 450 core
#ifdef GENGINE_PROJECTED_DEPTH
uniform bool geForeground;
#endif
void main(){
#ifdef GENGINE_PROJECTED_DEPTH
    if(geForeground && (gl_SampleMaskIn[0]&15)!=15)discard;
#endif
}
