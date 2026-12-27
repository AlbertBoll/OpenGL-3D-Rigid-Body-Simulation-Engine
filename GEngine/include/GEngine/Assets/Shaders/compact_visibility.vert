#version 450 core
#extension GL_ARB_shader_draw_parameters : require
// FRAME_BLOCK
layout(location=0) in vec3 aPos;
layout(location=1) in vec2 aTexCoords;
struct Object {
    mat4 model;
    uvec4 range, surface, entityId, meshId, materialId, domains;
};
layout(std430,binding=4) readonly buffer Objects { Object objects[]; };
uniform mat4 u_model;
uniform bool geSceneDraw;
uniform uint geLightmapFirst,geMaterialOffset;
flat out uvec2 address;
out vec2 uv;
#ifdef PROJECTED_OWNERS
uniform vec4 geMirrorPlane;
#endif

void main() {
    uint index=uint(gl_BaseInstanceARB)>>6u;
    mat4 model=geSceneDraw ? objects[index].model : u_model;
    address=geSceneDraw ? objects[index].surface.zx : uvec2(geLightmapFirst<<1u,geMaterialOffset);
    uv=aTexCoords;
#ifdef PROJECTED_OWNERS
    vec3 world=vec3(model*vec4(aPos,1.));
    float side=dot(geMirrorPlane,vec4(world,1.));
    gl_ClipDistance[0]=side;
    gl_Position=geProjection*geView*vec4(world-2.*side*geMirrorPlane.xyz,1.);
#else
    gl_Position=geProjection*geView*model*vec4(aPos,1.);
#endif
}
