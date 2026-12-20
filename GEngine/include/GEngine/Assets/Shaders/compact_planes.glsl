// One indirect draw contains up to four lists of 64-face batches.
// The reflected visibility target is shared in screen space. No reflected
// color, light integral or secondary material buffer is needed.
struct Region { vec4 low,high,center,normal,mapped; };
layout(std430,binding=4) buffer Regions { Region data[]; };
struct Reflector {
    mat4 projection;
    vec4 plane;
    vec4 window;
    vec4 weight;
};
const uint viewCount=4u;
const uint viewShift=30u;
const uint faceMask=(1u<<viewShift)-1u;
layout(std430,binding=5) buffer Projected {
    uvec4 command;
    uvec4 rectangle[16];
    uint coverage[16];
    Reflector selected[viewCount];
    uint words[]; // viewCount indices and 8 bounds words per batch, then one bit per view per batch
};

#if defined(GE_REGIONS) || defined(GE_CLASSIFY) || defined(GE_PLANAR_FRAGMENT)
struct Draw {
    mat4 model;
    uvec4 range;
    uvec2 vertices,indices,base,normal,metallic,roughness,emission,reserved;
    vec4 albedo,dielectric,radiance,factors;
    uvec4 flags;
};
layout(std430,binding=2) readonly buffer Draws { Draw draws[]; };
#endif
#if defined(GE_CLASSIFY) || defined(GE_PLANAR_FRAGMENT)
layout(binding=0,r32ui) readonly uniform uimage2DMS screen;
layout(std430,binding=3) readonly buffer Buckets { uint firstDraw[]; };
uint reflectorAt(ivec2 pixel){
    uint id=imageLoad(screen,pixel,0).r;
    if(id==0u)return 0u;
    uint tri=(id&0x7fffffffu)-1u;
    uint i=firstDraw[tri>>6u];
    while(tri>=draws[i].range.y)++i;
    return uint(data[48u+i].high.w);
}
#endif
