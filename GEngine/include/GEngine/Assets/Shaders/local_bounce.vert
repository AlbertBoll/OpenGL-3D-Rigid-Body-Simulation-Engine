#version 450 core
// Rasterize along three fixed axes. No camera or primary visibility input.
layout(location=0) in vec3 position;
layout(location=1) in vec2 texcoord;
layout(location=2) in vec3 normal;
uniform mat4 u_model;
uniform vec4 volume; // world-space minimum and reciprocal voxel width
uniform float pixelScale;
uniform uint flags;
uniform ivec3 size;
out vec3 worldPosition;
out vec3 worldNormal;
out vec2 uv;
flat out int axis;
void main()
{
    worldPosition = (u_model * vec4(position,1)).xyz;
    worldNormal = transpose(inverse(mat3(u_model))) * normal;
    uv = texcoord;
    axis = gl_InstanceID;
    vec3 p = (worldPosition - volume.xyz) * volume.w;
    vec2 face = axis == 0 ? p.yz : axis == 1 ? p.zx : p.xy;
    if((flags&2u)!=0u && all(lessThanEqual(size,ivec3(1024))))face*=2.;
    gl_Position = vec4(face * pixelScale - 1., 0., 1.);
}
