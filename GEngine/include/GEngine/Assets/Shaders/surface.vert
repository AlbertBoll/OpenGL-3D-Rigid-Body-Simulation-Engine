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
#ifdef GENGINE_PLANAR_CAPTURE
uniform vec4 geReflector;
#elif defined(GENGINE_PROJECTED_VIEW)
uniform vec4 geMirrorPlane;
uniform float geMirrorClip;
uniform float geMirrorPass;
#endif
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
#ifdef GENGINE_PLANAR_CAPTURE
// Keep the real surface, UVs and shadow lookup position. Only its
// projection is mirrored. Clip away geometry behind the receiver.
float side=dot(geReflector,vec4(vs_out.FragPos,1.));
gl_ClipDistance[0]=side;
gl_Position=u_projection*u_view*vec4(vs_out.FragPos-2.*side*geReflector.xyz,1.);
#elif defined(GENGINE_PROJECTED_VIEW)
if(geMirrorPass<0.){
    float side=dot(geMirrorPlane,vec4(vs_out.FragPos,1.));
    gl_ClipDistance[0]=side-geMirrorClip;
    gl_Position=u_projection*u_view*vec4(vs_out.FragPos-2.*side*geMirrorPlane.xyz,1.);
}else gl_Position = u_projection * u_view * u_model * vec4(aPos, 1.0);
#else
gl_Position = u_projection * u_view * u_model * vec4(aPos, 1.0);
#endif
}
