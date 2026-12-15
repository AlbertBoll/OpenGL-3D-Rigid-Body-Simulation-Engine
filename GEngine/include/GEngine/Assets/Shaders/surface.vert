#version 450 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec2 aTexCoords;
layout(location=2) in vec3 aNormal;
#ifdef GENGINE_EXTENDED_PBR
layout(location=3) in vec3 aTangent;
layout(location=4) in vec3 aBitangent;
#endif
out VS_OUT { vec3 FragPos; vec3 Normal; vec2 TexCoords;
#ifdef GENGINE_TYPED_MATERIAL
vec3 LocalPosition; vec3 LocalNormal; mat3 NormalMatrix;
#endif
#ifdef GENGINE_EXTENDED_PBR
vec3 WorldTangent; vec3 WorldBitangent;
#endif
} vs_out;
uniform mat4 u_projection, u_view, u_model;
uniform bool reverse_normals;
void main() {
vs_out.FragPos = vec3(u_model * vec4(aPos, 1.0));
vs_out.Normal = transpose(inverse(mat3(u_model))) * aNormal;
if (reverse_normals) vs_out.Normal = -vs_out.Normal;
vs_out.TexCoords = aTexCoords;
#ifdef GENGINE_TYPED_MATERIAL
vs_out.LocalPosition = aPos; vs_out.LocalNormal = aNormal;
vs_out.NormalMatrix = transpose(inverse(mat3(u_model)));
#endif
#ifdef GENGINE_EXTENDED_PBR
vs_out.WorldTangent=mat3(u_model)*aTangent;
vs_out.WorldBitangent=mat3(u_model)*aBitangent;
#endif
gl_Position = u_projection * u_view * u_model * vec4(aPos, 1.0);
}
