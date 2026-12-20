#version 460 core
#include "compact_planes.glsl"
layout(std430,binding=11) readonly buffer SurfaceRegions {uint scene[];};
flat out uvec2 hit;
out vec2 uv;
vec3 point(uint k){
    return uintBitsToFloat(uvec3(scene[k],scene[k+1u],scene[k+2u]));
}
void main(){
    uint job=words[uint(gl_InstanceID)];
    uint view=job>>viewShift;
    uint triangle=64u*(job&faceMask)+uint(gl_VertexID)/3u;
    if(triangle>=scene[2]){
        gl_Position=vec4(2.,2.,2.,1.);
        gl_ClipDistance[0]=-1.;
        return;
    }
    uint face=4u+8u*scene[1]+12u*triangle;
    uint corner=uint(gl_VertexID)%3u;
    vec3 p=point(face);
    if(corner!=0u)p+=point(face+3u*corner);
    uv=vec2(corner==1u,corner==2u);
    hit=uvec2(face,view);
    Reflector plane=selected[view];
    gl_Position=plane.projection*vec4(p,1.);
    gl_ClipDistance[0]=dot(plane.plane,vec4(p,1.));
}
