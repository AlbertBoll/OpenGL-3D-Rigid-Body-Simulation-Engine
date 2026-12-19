#pragma once
#include "transport.h"

// Project along the longest edge. Columns cover only the interior of the
// triangle. Neighbours never silently cross onto another triangle, even for
// a subpixel, nearly degenerate or heavily overlapping sheet.
struct Column {uint begin,count;};
struct Patch {
    vec3 p,u,v;
    float peak; // height apex in [0,n]
    uint first,n;
    float height(float x) const {
        return std::clamp(x<peak ? x/std::max(peak,1.e-12f) : (n-x)/std::max(n-peak,1.e-12f),0.f,1.f);
    }
};
static_assert(sizeof(Patch)==48);
struct Site {vec3 p;uint tri;};
struct Grid {
    std::vector<uint> map;
    std::vector<Patch> patches;
    std::vector<Column> columns;
    std::vector<Site> sites;
    std::vector<vec3> normals;
    uint count=0;
    #include "contact_grid.h"
    // Narrow fragments on shared edges use a tiny interior offset, much
    // smaller than the density. Only the originating triangle is excluded.
    void make(const World& world,float rate,bool pilot,const std::vector<float>& spacing={},bool survey=false) {
        check(spacing.empty()||spacing.size()==world.sides,"density length");
        map.resize(world.sides);
        normals.resize(world.sides);
        for(uint f=0;f<world.tris.size();f++) {
            const auto& tri=world.tris[f].v;
            vec3 axis=unit(cross(tri[1].p-tri[0].p,tri[2].p-tri[0].p));
            int i=0; float length2=0;
            for(int j=0;j<3;j++){
                const vec3 d=tri[(j+1)%3].p-tri[j].p;
                if(dot(d,d)>length2){length2=dot(d,d);i=j;}
            }
            const vec3 p=tri[i].p,a=tri[(i+1)%3].p-p,b=tri[(i+2)%3].p-p;
            const float len=std::sqrt(length2);
            const vec3 center=p+(a+b)/3.f;
            float dist2=1.e20f;
            if(spacing.empty())for(const auto& lamp:world.lights){
                vec3 d=lamp.center-center;
                dist2=std::min(dist2,dot(d,d));
            }
            // World-space resolution varies with source distance, never
            // with a camera. A wide receiver can approach a source at its edge.
            const float range=std::max(.9f,std::sqrt(dist2)-.33f*len);
            const vec3 u=unit(a),v=unit(cross(axis,u));
            const float h=dot(v,b);
            for(uint side=0;side<=world.mat(f).two;side++){
                const uint addr=world.side[f]+side;
                const float step=rate*(spacing.empty()?range:spacing[addr]);
                check(std::isfinite(step) && step>0.f,"invalid spacing");
                const bool tiny=len<=step*1.45f || h<1.e-7f;
                const uint n=tiny?0u:uint(std::ceil(len/step));
                normals[addr]=side ? -axis:axis;
                const bool store=!pilot || (mix32(addr)%256==0);
                auto add=[&](vec3 q) {
                    if(survey ? (mix32(count)%256==0) : store)sites.push_back({q,f|(side<<31)});
                    ++count;
                };
                if(!n){
                    map[addr]=count;
                    add(center);
                    continue;
                }
                map[addr]=0x80000000u|uint(patches.size());
                const auto x=std::clamp(dot(u,b)/len,.000001f,.999999f);
                Patch g{p,u*(n/len),v/h,n*x,uint(columns.size()),n};
                patches.push_back(g);
                for(uint j=0;j<=n;j++){
                    float height=g.height(float(j))*h;
                    uint rows=height<step*.8f?0u:uint(std::ceil(height/step));
                    columns.push_back({count,1+rows});
                    for(uint r=0;r<=rows;r++){
                        vec3 q=p+a*(float(j)/n)+v*(height*(rows?float(r)/rows:.5f));
                        auto w=center-q;
                        add(q+w*std::min(.1f,.00008f/std::max(length(w),1.e-8f)));
                    }
                }
            }
        }
        printf("%.2f patches %zu columns %zu sites %u sampled %zu\n",elapsed(),patches.size(),columns.size(),count,sites.size());
        check(count<0x80000000u,"site index out of range");
    }
    vec3 lookup(const std::vector<vec3>& values,uint side,vec3 p) const {
        uint address=map[side];
        if(!(address>>31))return values[address];
        const auto& g=patches[address&0x7fffffffu];
        vec3 d=p-g.p;
        float x=std::clamp(dot(g.u,d),0.f,float(g.n));
        float y=dot(g.v,d);
        auto column=[&](uint j){
            auto [idx,num]=columns[g.first+j];
            if(num==1)return values[idx];
            float z=std::clamp(y/std::max(1.e-9f,g.height(float(j))),0.f,1.f)*(num-1);
            uint r=std::min(uint(z),num-2);
            return mix(values[idx+r],values[idx+r+1],z-r);
        };
        uint j=std::min(uint(x),g.n-1);
        auto base=mix(column(j),column(j+1),x-j);
        return refinement.empty()?base:refined(values,address&0x7fffffffu,d,base);
    }
};
struct Direct {
    vec3 color{};
    uint rays{},seen{};
};
// A stratified, equal-solid-angle disk covers the entire emitting component.
// Only its first actual visible emitting face counts. Distant sources get
// fewer samples but retain support. No unshadowed or punctual proxy is added.
template<class Receiver>
Direct direct(const World& w,const Site& site,vec3 normal,float quality,Receiver accept) {
    Direct result{};
    const vec3 p=site.p;
    const uint f=site.tri&0x7fffffffu;
    for(uint i=0;i<w.lights.size();i++){
        const auto& light=w.lights[i];
        vec3 delta=light.center-p;
        float r=light.radius;
        if(dot(delta,normal)<=-r || dot(delta,light.normal)>0.f)continue;
        float d=length(delta);
        vec3 z=d>0?delta/d:normal;
        Basis frame(z);
        const bool inside=d<=r;
        const float ratio=r/std::max(d,r);
        const float extent=inside?2.f:ratio*ratio/(1+std::sqrt(std::max(0.f,1-ratio*ratio)));
        const float omega=2*Pi*extent;
        const uint n=uint(std::ceil(quality*(1+128*ratio)));
        float phase=random01(i+197);
        vec3 total(0),moment(0);
        float projected=0;
        for(uint j=0;j<n;j++){
            float t=extent*((j+.5f)/n);
            float radial=std::sqrt(t*(2-t));
            float a=2*Pi*phase;phase+=.61803398875f;if(phase>1)phase-=1;
            vec3 dir=(1-t)*z+radial*(std::cos(a)*frame.t+std::sin(a)*frame.b);
            float nl=dot(normal,dir);
            if(nl<=0)continue;
            World::Hit hit;
            result.rays++;
            if(w.trace(p,dir,d+r,hit,f) && w.emitter[hit.tri]==i){
                const vec3 emission=w.mats[light.mat].emission(hit.uv);
                total+=emission;
                if constexpr(std::is_invocable_v<Receiver,uint,vec3,vec3,vec3>)
                    moment+=Y(emission)*dir;
                projected+=nl;
                result.color+=emission*(nl*omega/(Pi*n));
            }
        }
        if(projected>0 && high(total)>0) {
            if constexpr(std::is_invocable_v<Receiver,uint,vec3,vec3,vec3>)
                accept(i,total*(omega/n),z,moment/std::max(Y(total),1.e-20f));
            else accept(i,total*(omega/n),z);
            result.seen++;
        }
    }
    return result;
}
