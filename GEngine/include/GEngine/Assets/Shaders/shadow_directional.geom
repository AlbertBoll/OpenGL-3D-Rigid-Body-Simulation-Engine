#version 450 core
layout(triangles,invocations=5) in;
layout(triangle_strip,max_vertices=3) out;
layout(std140,binding=0) uniform LightSpaceMatrices { mat4 lightSpaceMatrices[16]; };
uniform bool geOwnedDepth;
uniform mat4 geDepthMatrices[6];
in vec2 vertexUV[];
in vec3 vertexLocalPosition[], vertexLocalNormal[];
flat in uint geShadowMask[];
out vec2 fragmentUV;
out vec3 fragmentLocalPosition, fragmentLocalNormal;
void main() { if((geShadowMask[0] & (1u<<uint(gl_InvocationID)))==0u) return;
for(int i=0;i<3;++i) { gl_Layer=gl_InvocationID;
  fragmentUV=vertexUV[i]; fragmentLocalPosition=vertexLocalPosition[i]; fragmentLocalNormal=vertexLocalNormal[i];
  gl_Position=(geOwnedDepth?geDepthMatrices[gl_InvocationID]:lightSpaceMatrices[gl_InvocationID])*gl_in[i].gl_Position;
  EmitVertex(); } EndPrimitive(); }
