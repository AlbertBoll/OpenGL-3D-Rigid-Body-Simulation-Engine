#version 450 core
#extension GL_ARB_shader_draw_parameters : require
#extension GL_ARB_shader_viewport_layer_array : require
struct StudyObject {
    mat4 model;
    uvec4 range;
    uvec4 surface;
    uvec4 entityId;
    uvec4 meshId;
    uvec4 materialId;
    uvec4 domains;
};
layout(std430,binding=4) readonly buffer StudyObjects { StudyObject geObjects[]; };

layout(location=0) in vec3 position;
uniform mat4 layerMatrices[6];
#ifdef RADIAL
out vec4 worldPosition;
#endif
void main(){
    uint address=uint(gl_BaseInstanceARB),mask=address&63u;
    for(int i=0;i<gl_InstanceID;++i)mask&=mask-1u;
    int layer=findLSB(mask);
    gl_Layer=layer;
    vec4 p=geObjects[address>>6u].model*vec4(position,1.0);
#ifdef RADIAL
    worldPosition=p;
#endif
    gl_Position=layerMatrices[layer]*p;
}
