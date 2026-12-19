#pragma once
#include "importance.h"
// A receiver-local sampling survey. Do not feed contact counts into the
// lighting equation. All production visibility still comes from light rays.
struct Support {
    uint patch,face,side,cell;
    float contrast,nearby,average,peak;
};
struct ContactChart {
    vec3 u,v;
    float length,height;
    ContactChart(const Patch& g){
        length=float(g.n)/glm::length(g.u);
        height=1.f/glm::length(g.v);
        u=unit(g.u);
        v=unit(g.v);
    }
    vec3 valid(const Patch& g,float x,float y) const {
        float s=std::clamp(x/length,0.f,1.f);
        return g.p+u*(s*length)+v*std::clamp(y,0.f,g.height(s*g.n)*height);
    }
};
void proximity(const World& w,const Grid& grid,const fs::path& guide,float width,float farT){
    auto data=read<Guide>(guide/"guides.bin");
    check(data.size()==w.sides,"guidance");
    std::vector<std::vector<Support>> local(omp_get_max_threads());
    std::uint64_t covered=0,tested=0,probes=0;
    for(int base=0;base<int(w.tris.size());base+=131072){
        const int end=std::min(int(w.tris.size()),base+131072);
        #pragma omp parallel for schedule(dynamic,4) reduction(+:covered,tested,probes)
        for(int k=base;k<end;k++){
            auto& entries=local[omp_get_thread_num()];
            for(uint side=w.side[k];side<=w.side[k]+w.mat(k).two;side++){
                uint address=grid.map[side];
                if(!(address>>31))continue;
                uint j=address&0x7fffffffu;
                const auto& g=grid.patches[j];
                ContactChart c(g);
                // The existing field already covers tiny shapes. Only try
                // extra sites where spatial sampling can miss a contact.
                const auto& info=data[side];
                if(c.length<2.f*width || c.height<width*.8f || info.peak<.00015f)continue;
                vec3 N=grid.normals[side];
                uint nx=uint(std::ceil(c.length/width));
                vec3 center=(w.tris[k].v[0].p+w.tris[k].v[1].p+w.tris[k].v[2].p)/3.f;
                const float scale=g.n*width/c.length;
                vec3 dirs[8];
                for(int i=0;i<8;i++){
                    float x=(i+.5f)*Pi*.25f,z=i&1?.82f:.38f;
                    dirs[i]=N*z+std::sqrt(1-z*z)*(c.u*std::cos(x)+c.v*std::sin(x));
                }
                for(uint x=0;x<nx;x++){
                    float ex=float(x)*scale;
                    float high=std::clamp(g.peak,ex,ex+scale);
                    uint ny=uint(std::ceil(c.height*g.height(high)/width));
                    if(ny)covered+=ny;
                    for(uint y=0;y<ny;y++){
                        vec3 positions[5];
                        for(int m=0;m<5;m++){
                            float dx=m==4?.5f:m&1?.94f:.06f;
                            float dy=m==4?.5f:m&2?.94f:.06f;
                            vec3 p=c.valid(g,(x+dx)*width,(y+dy)*width);
                            auto t=center-p;
                            positions[m]=p+t*std::min(.01f,.00008f/std::max(glm::length(t),1.e-9f));
                        }
                        float low=8.f,peak=0.,mean=0.,nearby=farT;
                        for(auto& p:positions){
                            float signal=0;
                            for(auto& d:dirs){
                                World::Hit h;
                                if(w.trace(p,d,farT,h,k)){
                                    float f=distance(p,h.point);
                                    if(f>.00012f){
                                        nearby=std::min(nearby,f);
                                        signal+=1.f-f/farT;
                                    }
                                }
                            }
                            low=std::min(low,signal);peak=std::max(peak,signal);mean+=signal;
                        }
                        ++tested;probes+=40;
                        if(peak-low<.74f)continue;
                        entries.push_back({j,uint(k),side,x|(y<<16),(peak-low)/8.f,nearby,mean/40,peak/8});
                    }
                }
            }
        }
        if((base%(4*131072))==0 || end==int(w.tris.size())){
            size_t selected=0;for(auto& e:local)selected+=e.size();
            printf("%.2f checked %d, bins %llu, %llu tests, %zu neighborhoods\n",elapsed(),end,tested,probes,selected);
        }
    }
    std::vector<Support> all;
    for(auto& e:local)all.insert(all.end(),e.begin(),e.end());
    std::sort(all.begin(),all.end(),[](const Support& a,const Support& b){return (a.patch!=b.patch)?a.patch<b.patch:a.cell<b.cell;});
    write("support.bin",all);
    write("patches.bin",grid.patches);
    printf("%.2f found %zu possible contact bins out of %llu\n",elapsed(),all.size(),covered);
}
