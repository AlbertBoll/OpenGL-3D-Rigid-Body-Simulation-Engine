vec3 tent(sampler2D src, vec2 center, float radius) {
    vec2 texel=1.0/vec2(textureSize(src,0));
    if(radius==1.0) {
        vec2 base=floor(center-0.5);
        vec2 f=center-0.5-base;
        vec2 a=(3.0-2.0*f)*0.25, b=1.0-a;
        vec2 left=(base-0.5+(2.0-f)/(4.0*a))*texel;
        vec2 right=(base+1.5+f/(4.0*b))*texel;
        return textureLod(src,left,0).rgb*(a.x*a.y) + textureLod(src,vec2(right.x,left.y),0).rgb*(b.x*a.y)
             + textureLod(src,vec2(left.x,right.y),0).rgb*(a.x*b.y) + textureLod(src,right,0).rgb*(b.x*b.y);
    }
    vec3 sum=vec3(0);
    for(int y=-1;y<=1;++y) for(int x=-1;x<=1;++x)
        sum+=textureLod(src,(center+vec2(x,y)*radius)*texel,0).rgb*
             (float((2-abs(x))*(2-abs(y)))*(1.0/16.0));
    return sum;
}
