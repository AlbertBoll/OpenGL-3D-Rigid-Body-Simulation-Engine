#version 450 core
// Capture static surface samples independently of the lights. Every block
// contains 4^3 cells, two coverage masks and a temporary list of fragments.
in vec3 worldPosition;
in vec3 worldNormal;
in vec2 uv;
flat in int axis;
uniform vec4 volume;
uniform ivec3 size;
uniform sampler2D albedoMap, metallicMap;
uniform vec4 tint;
uniform vec4 dielectricMetal;
uniform vec4 sampling; // tiling.xy, alpha multiplier, cutoff
uniform uint flags;
// A reflectance-only replay may borrow the unused range between
// old visibility and first-hit indices. x = list heads, y = fragment capacity.
uniform uvec2 materialReplay;
layout(std430,binding=3) buffer Surfaces {
    uint sampleCount, occupiedCount, activeCount, overflow;
    uint cells[];
};

void main()
{
    vec3 p = (worldPosition-volume.xyz)*volume.w;
    vec3 g = cross(dFdx(p),dFdy(p));
    vec3 a = abs(g);
    int major = a.x >= max(a.y,a.z) ? 0 : a.y >= a.z ? 1 : 2;
    vec2 st = uv*sampling.xy;
    vec2 dx = dFdx(st), dy = dFdy(st);
    if (major != axis || any(lessThan(p,vec3(0))) || any(greaterThanEqual(p,vec3(size)))) discard;
    vec4 base = tint;
    if ((flags & 1u) != 0u) base *= textureGrad(albedoMap,st,dx,dy);
    if (base.a*sampling.z < sampling.w || dot(worldNormal,worldNormal) < 1e-12) discard;
    float metal = dielectricMetal.w;
    if ((flags & 4u) != 0u) metal *= textureGrad(metallicMap,st,dx,dy)[(flags >> 8u) & 3u];
    vec3 diffuse = max(base.rgb*(1.-metal)*(1.-mix(dielectricMetal.rgb,base.rgb,metal)),vec3(0));

    ivec3 cell = ivec3(p);
    ivec3 b = cell>>2, n = size>>2;
    uint block = uint(b.x+n.x*(b.y+n.y*b.z));
    uint count = uint(n.x*n.y*n.z);
    uint bit = uint((cell.x&3)+4*(cell.y&3)+16*(cell.z&3));
    uint index = 2u*block+(bit>>5u);
    bool replay=materialReplay.x!=0u;
    if(!replay){
        atomicOr(cells[index],1u<<(bit&31u));
        if ((flags & 32u) != 0u) atomicOr(cells[2u*count+index],1u<<(bit&31u));
    }

    // Reserve disjoint storage growing down from the end. The resolve
    // consumes the entire list before the same memory can hold ray hits.
    uint ticket = atomicAdd(sampleCount,1u)+1u;
    uint room=replay?materialReplay.y:min(0xffffffu,(uint(cells.length())-5u*count)/5u);
    if(ticket>room){
        atomicOr(overflow,1u);
        return;
    }
    uint head=atomicExchange(cells[(replay?materialReplay.x:4u*count)+block],ticket);
    uint outAt=replay?materialReplay.x+count+5u*(ticket-1u):uint(cells.length())-5u*ticket;
    vec3 nrm = normalize(worldNormal);
    vec2 oct = nrm.xy / dot(abs(nrm),vec3(1));
    if (nrm.z < 0.) oct = (1.-abs(oct.yx))*mix(vec2(-1.),vec2(1.),greaterThanEqual(oct,vec2(0)));
    uint offset = uint(round(fract(p[axis])*8191.));
    uint position = offset | (uint(axis)<<13u) | ((flags & 16u)<<11u);
    // Store a bounded plane slope on each transverse axis separately
    // from the interpolated shading normal. Record the actual winding.
    uint shape=(gl_FrontFacing?0u:1u<<26u)|((flags&8u)<<24u);
    uint u=uint(axis+1)%3u,v=uint(axis+2)%3u;
    if((flags&2u)!=0u && all(lessThanEqual(size,ivec3(1024)))){
        uint x=uint(fract(p[u])>.5),y=uint(fract(p[v])>.5);
        uint sx=uint(int(roundEven(1023.*g[u]/g[axis])))&2047u;
        uint sy=uint(int(roundEven(511.*g[v]/g[axis])))&1023u;
        position=(position&~3u)|(x+2u*y);
        uint bit=uint(fract(p.x)>=.5)+2u*uint(fract(p.y)>=.5)+4u*uint(fract(p.z)>=.5);
        uint fragment=1u<<bit;
        shape|=sx|(sy<<11u)|((fragment&31u)<<21u)|((fragment>>5u)<<28u)|(1u<<31u);
    }else{
        float s=4095./g[axis];
        uint sx=uint(int(roundEven(s*g[u])))&8191u;
        uint sy=uint(int(roundEven(s*g[v])))&8191u;
        shape|=sx|(sy<<13u);
    }
    cells[outAt+4u]=shape;
    cells[outAt] = head | (bit<<24u);
    cells[outAt+1u] = packSnorm2x16(oct);
    cells[outAt+2u] = packHalf2x16(diffuse.rg);
    cells[outAt+3u] = (packHalf2x16(vec2(diffuse.b,0.))&65535u) | (position<<16u);
}
