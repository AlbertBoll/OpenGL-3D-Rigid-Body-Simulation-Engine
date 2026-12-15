#version 450 core
#extension GL_ARB_shader_draw_parameters : require
// GENGINE_FRAME_BLOCK

struct ObjectRow {mat4 model;uvec4 range,surface,entityId,meshId,materialId,domains;};
layout(std430,binding=4) readonly buffer DepthObjects { ObjectRow objects[]; };
layout(location=0) in vec3 position;
void main(){
    gl_Position=geProjection*geView*objects[uint(gl_BaseInstanceARB)>>6u].model*vec4(position,1.0);
}
