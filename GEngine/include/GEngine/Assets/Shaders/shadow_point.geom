#version 450 core
layout(triangles) in;
layout(triangle_strip,max_vertices=18) out;
uniform mat4 shadowMatrices[6];
uniform bool geOwnedDepth;
uniform mat4 geDepthMatrices[6];
in vec2 vertexUV[];
in vec3 vertexLocalPosition[], vertexLocalNormal[];
flat in uint geShadowMask[];
out vec2 fragmentUV;
out vec3 fragmentLocalPosition, fragmentLocalNormal;
out vec4 FragPos;
void main() { for(int face=0;face<6;++face) {
  if((geShadowMask[0] & (1u<<uint(face)))==0u) continue;
  for(int i=0;i<3;++i) { gl_Layer=face; FragPos=gl_in[i].gl_Position;
    fragmentUV=vertexUV[i]; fragmentLocalPosition=vertexLocalPosition[i]; fragmentLocalNormal=vertexLocalNormal[i];
    gl_Position=(geOwnedDepth?geDepthMatrices[face]:shadowMatrices[face])*FragPos; EmitVertex(); }
  EndPrimitive(); } }
