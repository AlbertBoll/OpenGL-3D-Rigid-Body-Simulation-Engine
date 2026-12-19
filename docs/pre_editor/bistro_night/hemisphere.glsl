// Linear reconstruction in the cosine-weighted hemisphere of the original
// geometric face. Its directional variances are 1/4, 1/4 and 1/18.
vec4 meFit(vec3 g,vec3 mean){
    float axial=dot(g,mean);
    float tilt=18.*(axial-2./3.);
    return vec4(1.-(2./3.)*tilt,4.*(mean-axial*g)+tilt*g);
}
vec4 meLambert(vec3 g,vec3 n){
    // Closed-form zeroth and first moments over the intersection of both
    // positive hemispheres, weighted by max(dot(n,wi),0)/pi.
    float c=clamp(dot(g,n),-1.,1.);
    return vec4(.5+.5*c,(2./(3.*PI))*((PI-acos(c))*n+sqrt(max(0.,1.-c*c))*g));
}

struct MeshGloss {
    vec4 base, grazing;
    vec2 albedo;
};
MeshGloss meGloss(DirectSurface s,vec3 g){
    MeshGloss lobe=MeshGloss(vec4(0.),vec4(0.),vec2(0.));
    float nv=clamp(dot(s.N,s.V),0.,1.);
    if(nv<=0.)return lobe;
    float alpha=sqrt(s.alphaSquared);
    float root=sqrt(s.alphaSquared+(1.-s.alphaSquared)*nv*nv);
    // Integrate GGX with respect to the visible normal distribution.
    // Sampling a spherical cap in stretched space gives a mirror normal
    // for the stretched view. Unstretch the normal before reflecting V.
    vec3 vh=(alpha*(s.V-s.N*nv)+s.N*nv)/root;
    vec3 axis=abs(s.N.z)<.8?vec3(0,0,1):vec3(1,0,0);
    vec3 X=unitOr(s.V-nv*s.N,normalize(cross(axis,s.N)));
    vec3 Y=cross(s.N,X);
    const int count=48;
    vec2 direction=vec2(1.,0.);
    for(int i=0;i<count;i++){
        float z=1.-(1.+nv/root)*((float(i)+.5)/float(count));
        vec3 wi=z*s.N+sqrt(max(0.,1.-z*z))*(direction.x*X+direction.y*Y);
        direction=mat2(-.73736888,.67549029,-.67549029,-.73736888)*direction;
        vec3 stretched=vh+wi;
        vec3 h=unitOr(alpha*stretched+(1.-alpha)*dot(s.N,stretched)*s.N,s.N);
        float vhCos=clamp(dot(s.V,h),0.,1.);
        vec3 l=2.*vhCos*h-s.V;
        float nl=dot(l,s.N);
        if(nl<=0.)continue;
        float v=1.-vhCos;
        float fl=v*v*v*v*v;
        float lit=nl*root+nv*sqrt(s.alphaSquared+(1.-s.alphaSquared)*nl*nl);
        float weight=nl*(nv+root)/(lit*float(count));
        vec2 split=weight*vec2(1.-fl,fl);
        lobe.albedo+=split;
        if(dot(g,l)>0.){
            lobe.base+=split.x*vec4(1.,l);
            lobe.grazing+=split.y*vec4(1.,l);
        }
    }
    return lobe;
}
