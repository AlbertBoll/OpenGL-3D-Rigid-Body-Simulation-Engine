#version 450 core
layout(location=0) in vec3 position;
layout(location=1) in vec2 uv;
layout(location=2) in vec3 normal;
uniform mat4 u_model, u_view, u_projection;
out vec2 vertexUV;
out vec3 vertexLocalPosition, vertexLocalNormal;
flat out int gePickingPixel;
flat out uint geShadowMask;
uniform uint geShadowLayers, geShadowKind;
uniform int u_EntityID;
#ifdef SPOT
uniform bool geOwnedDepth;
uniform mat4 geSpotDepthMatrix;
#endif
#ifdef VERTEX_LAYERS
uniform mat4 geDepthMatrices[6];
#ifdef GE_LAYER_PACKETS
struct ShadowRow {
    mat4 model;
    uvec4 range, surface, entityId, meshId, materialId, domains;
};
layout(std430,binding=4) readonly buffer ShadowRows { ShadowRow geShadowObjects[]; };
#endif
#ifdef POINT
out vec4 FragPos;
#endif
#endif
void main() {
    geShadowMask=geInstanced ? geInstances[geInstanceBase+uint(gl_InstanceID)].identity1[geShadowKind] : geShadowLayers;
#ifdef OWNER_IDS
    gePickingPixel=geInstanced ? int(geInstances[geInstanceBase+uint(gl_InstanceID)].identity1.w) : u_EntityID;
#else
    gePickingPixel=geInstanced ? int(geInstances[geInstanceBase+uint(gl_InstanceID)].identity1.y) : u_EntityID;
#endif
    vertexUV=uv;
    vertexLocalPosition=position;
    vertexLocalNormal=normal;
#ifdef VERTEX_LAYERS
    uint mask=geShadowLayers;
    mat4 model=u_model;
#ifdef GE_LAYER_PACKETS
    // All regular indexed draws have base instance zero. Indirect
    // commands carry a nonzero resident slot and their own layer mask.
    uint address=uint(gl_BaseInstanceARB);
    if(address!=0u){
        mask=address&63u;
        model=geShadowObjects[address>>6u].model;
    }
#endif
    for(int n=0;n<gl_InstanceID;++n) mask &= mask-1u;
    int layer=findLSB(mask);
    gl_Layer=layer;
    vec4 world=model*vec4(position,1.0);
#ifdef POINT
    FragPos=world;
#endif
    gl_Position=geDepthMatrices[layer]*world;
#elif defined(PICKING)
    gl_Position=u_projection*u_view*u_model*vec4(position,1.0);
#elif defined(SPOT)
    gl_Position=(geOwnedDepth?geSpotDepthMatrix:geSpotMatrix)*u_model*vec4(position,1.0);
#else
    gl_Position=u_model*vec4(position,1.0);
#endif
}
