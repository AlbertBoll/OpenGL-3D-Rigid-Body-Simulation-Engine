#version 450 core
#ifdef RADIAL
in vec4 worldPosition;
uniform vec4 originRange;
#endif
void main() {
#ifdef RADIAL
    gl_FragDepth=length(worldPosition.xyz-originRange.xyz)/originRange.w;
#endif
}
