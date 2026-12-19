// Integrate a visible GGX distribution of secondary directions. Rotate
// between strata within a pixel. The sequence has no frame or screen seed.
vec3 meGlossyRay(DirectSurface s,uint owner,vec3 p,vec3 g,float mirror) {
    float nv=clamp(dot(s.N,s.V),0.,1.);
    if(nv<=0.)return vec3(0.);
    float a=sqrt(s.alphaSquared);
    float root=sqrt(s.alphaSquared+(1.-s.alphaSquared)*nv*nv);
    vec3 stretched=(a*(s.V-s.N*nv)+s.N*nv)/root;
    vec3 axis=abs(s.N.z)<.8 ? vec3(0,0,1):vec3(1,0,0);
    vec3 x=unitOr(s.V-nv*s.N,normalize(cross(axis,s.N))),y=cross(s.N,x);
    vec3 sum=vec3(0.);
    const int count=3;
    int samples=max(1,gl_NumSamples);
    for(int j=0;j<count;++j){
        float i=float(j*samples+gl_SampleID);
        float u=(i+.5)/float(samples*count);
        float phi=2.39996323*i;
        float z=1.-(1.+nv/root)*u;
        vec3 wi=z*s.N+sqrt(max(0.,1.-z*z))*(cos(phi)*x+sin(phi)*y);
        vec3 h=stretched+wi;
        h=unitOr(a*h+(1.-a)*dot(s.N,h)*s.N,s.N);
        vec3 l=reflect(-s.V,h);
        float nl=dot(l,s.N);
        if(nl<=0. || dot(l,g)<=0.)continue;
        float G=nl*(nv+root)/max(1.e-10,nl*root+nv*sqrt(s.alphaSquared+(1.-s.alphaSquared)*nl*nl));
        bool emitter;
        vec3 q=meReflection(owner,p,l,emitter);
        sum+=q*meFresnel(s,h)*(G*(emitter?mirror:1.));
    }
    return sum/float(count);
}
