#version 450 core
in VS_OUT { vec3 FragPos; vec3 Normal; vec2 TexCoords;
vec3 LocalPosition; vec3 LocalNormal; mat3 NormalMatrix; } fs_in;
layout(location=0) out vec4 FragColor;
uniform sampler2D albedoMap;
uniform vec4 baseColor;
void main() {
vec4 texel = frameHasBaseColor ? geSampleSurface(albedoMap, fs_in.TexCoords,
    fs_in.LocalPosition, fs_in.LocalNormal) : vec4(1.0);
FragColor = vec4(texel.rgb * baseColor.rgb, 1.0);
}
