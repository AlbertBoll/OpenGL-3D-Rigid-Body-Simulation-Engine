#pragma once
#include "sampling.h"
// A low-discrepancy area survey catches contacts missed by the coarse pilot.
// Count partial rather than total enclosure. Fully buried sides have little
// high-frequency visible transport. Never use the counts to attenuate light.
void contacts(const World& w,float step,float radius) {
    std::vector<vec4> detail(w.sides);
    #pragma omp parallel for schedule(dynamic,64)
    for(int i=0;i<int(w.tris.size());i++) {
        auto& t=w.tris[i].v;
        vec3 e=t[1].p-t[0].p, f=t[2].p-t[0].p;
        vec3 g=cross(e,f);
        float area=length(g)*.5f;
        if(area<step*step*.02f)continue;
        int count=std::max(3,int(std::ceil(area/(step*step))));
        for(uint side=0;side<=w.mat(i).two;side++) {
            vec3 normal=unit(side?-g:g);
            Basis basis(normal);
            int nearby=0,hits=0,covered=0,open=0;
            float phase=random01(i);
            for(int j=0;j<count;j++){
                float s=std::sqrt((j+.5f)/count);
                vec3 p=t[0].p+s*(phase*e+(1-phase)*f);
                float angle=phase*2*Pi;
                int local=0;
                for(int r=0;r<6;r++){
                    float z=.25f+.67f*((r+.5f)/6.f);
                    vec3 dir=z*normal+std::sqrt(1-z*z)*(std::cos(angle)*basis.t+std::sin(angle)*basis.b);
                    World::Hit h;
                    if(w.trace(p,dir,radius,h,i)){
                        float d=distance(p,h.point);
                        if(d>.00025f){
                            ++local;
                            if(d<radius*.25f)++nearby;
                        }
                    }
                    angle+=2.39996323f;
                }
                hits+=local;covered+=local>0;open+=local==0;
                phase+=.61803398875f;if(phase>=1)phase-=1;
            }
            detail[w.side[i]+side]=vec4(nearby/(6.f*count),hits/(6.f*count),covered/float(count),open/float(count));
        }
    }
    write("contact.bin",detail);
    printf("%.2f contacts %zu\n",elapsed(),detail.size());
}

// For each actual receiver, measure incident energy, variation and the
// proximity of other *visible* surfaces. Off-camera geometry participates
// on exactly the same terms. Use only to allocate samples, never for shading.
struct Guide {
    float length,height,peak,mean,low,contact,nearSurface,nearest;
    uint mat,faces;
};
void guidance(const World& w,const Grid& pilot,const fs::path& path) {
    auto q=read<vec3>(path/"total.rgb");
    check(pilot.sites.size()==q.size() && read<uint>(path/"addresses.bin")==pilot.map,"pilot grid");
    std::vector<Guide> guides(pilot.map.size());
    auto address=[&](uint side){
        if(side==pilot.map.size())return pilot.count;
        uint idx=pilot.map[side];
        return idx>>31?pilot.columns[pilot.patches[idx&0x7fffffffu].first].begin:idx;
    };
    std::vector<vec3> dirs;
    for(int i=0;i<14;i++){
        float phi=(i+.25f)*2.39996323f;
        float z=(i+.5f)/14;
        float r=std::sqrt(1-z*z);
        dirs.emplace_back(r*std::cos(phi),r*std::sin(phi),z);
    }
    #pragma omp parallel for schedule(dynamic,64)
    for(int i=0;i<int(guides.size());i++){
        const auto start=address(i),end=address(i+1);
        const uint f=pilot.sites[start].tri&0x7fffffffu;
        const auto& t=w.tris[f].v;
        Guide a{};
        a.mat=w.material[f];a.faces=end-start;
        for(int j=0;j<3;j++)a.length=std::max(a.length,distance(t[j].p,t[(j+1)%3].p));
        a.height=length(cross(t[1].p-t[0].p,t[2].p-t[0].p))/std::max(a.length,1.e-15f);
        vec3 g=pilot.normals[i];
        Basis basis(g);
        a.low=1.e20f;a.nearest=4.f;
        for(uint j=start;j<end;j++){
            const auto& s=pilot.sites[j];
            float value=Y(q[j]);
            a.mean+=value;
            a.low=std::min(a.low,value);
            a.peak=std::max(a.peak,value);
            float contact=0;
            if(a.length>.018f && value>1.e-8f)for(auto& v:dirs){
                vec3 dir=basis.t*v.x+basis.b*v.y+g*v.z;
                World::Hit h;
                if(w.trace(s.p,dir,1.f,h,f)){
                    float d=distance(h.point,s.p);
                    a.nearest=std::min(a.nearest,d);
                    contact+=.12f/(.12f+d);
                }
            }
            a.contact+=contact;
            a.nearSurface=std::max(a.nearSurface,contact);
        }
        a.mean/=a.faces;
        a.contact/=(a.faces*dirs.size());
        a.nearSurface/=dirs.size();
        guides[i]=a;
    }
    write("guides.bin",guides);
    printf("%.2f estimated %zu receivers\n",elapsed(),guides.size());
}
