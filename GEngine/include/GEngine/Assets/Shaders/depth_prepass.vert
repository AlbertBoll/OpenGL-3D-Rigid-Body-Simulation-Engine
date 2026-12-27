#version 450 core
#extension GL_ARB_shader_draw_parameters : require
// GENGINE_FRAME_BLOCK

#ifdef GENGINE_PROJECTED_DEPTH
layout(location=0) in vec3 position;
uniform vec4 geMirrorPlane;
uniform float geMirrorClip;
uniform mat4 u_model;
uniform bool geAperture,geForeground;
void main(){
    if(geAperture){
        gl_Position=geProjection*geView*u_model*vec4(position,1.);
        float error=dot(geMirrorPlane,u_model*vec4(position,1.));
        gl_ClipDistance[0]=geForeground?error-.05:.028-error;
        gl_ClipDistance[1]=.028+error;
    }else{
        vec3 world=vec3(u_model*vec4(position,1.));
        float side=dot(geMirrorPlane,vec4(world,1.));
        gl_ClipDistance[0]=side-geMirrorClip;
        gl_Position=geProjection*geView*vec4(world-2.*side*geMirrorPlane.xyz,1.);
    }
}
#else
struct ObjectRow {mat4 model;uvec4 range,surface,entityId,meshId,materialId,domains;};
layout(std430,binding=4) readonly buffer DepthObjects { ObjectRow objects[]; };
layout(location=0) in vec3 position;
void main(){
    gl_Position=geProjection*geView*objects[uint(gl_BaseInstanceARB)>>6u].model*vec4(position,1.0);
}
#endif
