#version 460 core
#define GE_PLANAR_FRAGMENT 1
#include "compact_planes.glsl"
layout(std430,binding=11) readonly buffer SurfaceRegions {uint scene[];};
flat in uvec2 hit;
in vec2 uv;
layout(location=0) out uint visible;
void main(){
    vec4 window=selected[hit.y].window;
    vec2 p=gl_FragCoord.xy;
    if(any(lessThan(p,window.xy)) || any(greaterThanEqual(p,window.zw)))discard;
    for(uint i=0u;i<viewCount;i++){
        if(i==hit.y)continue;
        vec4 other=selected[i].window;
        if(all(greaterThanEqual(p,other.xy)) && all(lessThan(p,other.zw))){
            if(reflectorAt(ivec2(p))!=uint(selected[hit.y].weight.y))discard;
            break;
        }
    }
    uint tag=scene[hit.x+9u];
    // The reflected projection reverses winding.
    bool back=gl_FrontFacing;
    if((tag>>31u)==0u){
        if(back)discard;
    }else{
        uvec2 cell=min(uvec2(8.*uv),uvec2(7u));
        uint bit=8u*cell.y+cell.x;
        if((scene[hit.x+10u+(bit>>5u)]&(1u<<(bit&31u)))==0u)discard;
    }
    visible=hit.x|uint(back)|(hit.y<<viewShift);
}
