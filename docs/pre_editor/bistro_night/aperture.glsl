// In half-vector slopes u the GGX projected density is
// a^2 / (pi (a^2+|u|^2)^2). Green's theorem gives the edge integral
// cross(u,du) / (2 pi (a^2+|u|^2)). Evaluate each straight segment
// analytically. Homogeneous coordinates avoid an unstable divide by N.H.
float meEdge(vec3 A,vec3 B,vec3 N,float a2){
    float x=dot(N,cross(A,B)),a=dot(N,A),b=dot(N,B);
    vec3 d=B*a-A*b;
    float ordinate=sqrt(max(1.e-30,x*x+a2*dot(d,d)));
    return x/ordinate*atan(ordinate,dot(A,B)+(a2-1.)*a*b);
}

// Project onto the visible part of the cap. Keep the arc on the horizon
// rather than replacing the entire arc by one chord in slope space.
float meBoundary(DirectSurface s,vec3 L,float nl,float radius){
    const vec2 circle[16]=vec2[16](
        vec2(1,0),vec2(.92387953,.38268343),vec2(.70710678,.70710678),vec2(.38268343,.92387953),
        vec2(0,1),vec2(-.38268343,.92387953),vec2(-.70710678,.70710678),vec2(-.92387953,.38268343),
        vec2(-1,0),vec2(-.92387953,-.38268343),vec2(-.70710678,-.70710678),vec2(-.38268343,-.92387953),
        vec2(0,-1),vec2(.38268343,-.92387953),vec2(.70710678,-.70710678),vec2(.92387953,-.38268343));
    vec3 fallback=abs(L.z)<.8?vec3(0,0,1):vec3(0,1,0);
    vec3 T=unitOr(s.N-nl*L,normalize(cross(fallback,L))),B=cross(L,T);
    float k=sqrt(max(0.,1.-radius*radius));
    vec3 prev=L*k+radius*T;
    vec3 last=s.V+prev;
    float sum=0.;
    for(int i=1;i<=16;++i){
        vec2 axis=circle[i&15];
        vec3 l=L*k+radius*(axis.x*T+axis.y*B);
        float n=dot(l,s.N);
        float old=dot(prev,s.N);
        if((n<0.)!=(old<0.)){
            vec3 edge=s.V+unitOr(mix(prev,l,old/(old-n)),T);
            sum+=meEdge(last,edge,s.N,s.alphaSquared);
            last=edge;
        }
        vec3 at=s.V+(n>=0.?l:unitOr(l-n*s.N,T));
        sum+=meEdge(last,at,s.N,s.alphaSquared);
        last=at;prev=l;
    }
    return clamp(sum/(2.*PI),0.,1.);
}

float meVisibility(float nl,float nv,float a2){
    return .5/max(1.e-12,nl*sqrt(a2+(1.-a2)*nv*nv)+nv*sqrt(a2+(1.-a2)*nl*nl));
}
vec3 meFresnel(DirectSurface s,vec3 H){
    float f=1.-clamp(dot(s.V,H),0.,1.);
    return s.F0+(1.-s.F0)*(f*f*f*f*f);
}

// The measured visible aperture controls both the energy and the lobe.
// In the far-field limit use the differential GGX density, with a smooth
// transition to integration as the aperture resolves the specular peak.
vec3 meSource(DirectSurface s,vec3 p,uint id,float fraction,float specularWeight){
    uint k=meGeometry[14]+8u*id;
    vec3 delta=meVector(k)-p;
    float r=uintBitsToFloat(meGeometry[k+3u]);
    float d2=dot(delta,delta);
    if(d2<1.e-20 || fraction<=0.)return vec3(0.);
    vec3 L=delta*inversesqrt(d2);
    float nl=clamp(dot(s.N,L),-1.,1.);
    float ratio=r*r/max(r*r,d2);
    float extent=d2<=r*r ? 2. : ratio/(1.+sqrt(max(0.,1.-ratio)));
    float cap=min(1.,extent*fraction);
    float omega=2.*PI*cap;
    float sine=sqrt(cap*(2.-cap));
    if(nl<=-sine)return vec3(0.);
    // Average of the projected cosine. Away from the horizon this is
    // exactly the area of the ellipse. At the horizon integrate the
    // positive part of a disk, continuous through tangency.
    float mean=max(0.,nl);
    float shift=0.;
    if(nl<sine){
        float z=clamp(nl/sine,-1.,1.),h=sqrt(max(0.,1.-z*z));
        float arc=acos(-z)+z*h;
        shift=(2./3.)*sine*h*h*h;
        mean=max(0.,(nl*arc+shift)/PI);
        shift/=max(1.e-6,arc);
    }
    mean*=1.-.5*cap;
    vec3 H=unitOr(s.V+L,s.N);
    vec3 F=meFresnel(s,H);
    vec3 flux=(1.-F)*s.diffuse*(mean*omega);
    float nv=clamp(dot(s.N,s.V),0.,1.);
    if(specularWeight>0. && nv>0.){
        float a2=s.alphaSquared;
        vec3 R=reflect(-s.V,s.N);
        float gap=max(0.,2.-2.*dot(L,R));
        float scale=max(1.e-10,4.*a2*nv*nv+gap);
        float weight=nl<sine?1.:smoothstep(.01,.08,2.*cap/scale);
        vec3 spec=vec3(0.);
        if(weight<1.){
            vec3 ortho=cross(s.N,H);
            float nh=clamp(dot(s.N,H),0.,1.);
            float w=dot(ortho,ortho)+a2*nh*nh;
            float D=a2/(PI*w*w);
            spec=F*min(1.,mean*omega*D*meVisibility(nl,nv,a2));
        }
        if(weight>0.){
            // Equal projected area for the 16-gon, with no change in flux.
            float rad=min(1.,sine*1.01300156);
            float mass=meBoundary(s,L,nl,rad);
            // Evaluate the slowly varying Fresnel and masking terms toward
            // the reflection direction, confined to the source aperture.
            float f=min(sqrt(2.*cap/max(1.e-12,gap)),2.*cap/(2.*cap+4.*a2+max(0.,gap-2.*cap)));
            vec3 l=unitOr(mix(L,R,f),L);
            if(nl<sine)l=unitOr(l+max(0.,nl+shift-dot(s.N,l))*s.N,L);
            vec3 h=unitOr(l+s.V,s.N);
            float z=clamp(dot(s.N,l),0.,1.);
            float fac=4.*z*meVisibility(z,nv,a2)*max(0.,dot(s.V,h))/max(1.e-8,dot(s.N,h));
            spec=mix(spec,meFresnel(s,h)*min(1.,mass*fac),weight);
        }
        flux+=spec*specularWeight;
    }
    return meVector(k+4u)*flux;
}
