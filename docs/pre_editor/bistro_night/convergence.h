#pragma once
#include "sampling.h"

// A camera-independent subset of the actual surface addresses, including
// refinement. Compare only integration effort. The diffuse input is kept
// fixed to separate hemispherical error from error in the incident field.
void convergence(const World& w,const fs::path& lab,const fs::path& pilot,const fs::path& spacing,const fs::path& band) {
    Grid all,coarse;
    all.make(w,1.f,true,read<float>(lab/spacing/"spacing.bin"),true);
    all.refine(w,lab/band,true);
    coarse.make(w,.135f,false);
    auto field=read<vec3>(lab/pilot/"total.rgb");
    check(field.size()==coarse.count && read<uint>(lab/pilot/"addresses.bin")==coarse.map,"pilot grid");
    struct Result {vec3 value;uint rays,seen,extended;};
    const size_t stride=8;
    std::vector<Result> output(all.sites.size()/stride);
    std::vector<uint> tri(output.size());
    for(size_t i=0;i<output.size();i++)tri[i]=all.sites[i*stride].tri;
    write("sampled.bin",tri);
    for(float quality:{1.75f,6.f,12.f,24.f,36.f,48.f,72.f,192.f}){
        uint64_t rays=0;
        double t=elapsed();
        #pragma omp parallel for schedule(dynamic,24) reduction(+:rays)
        for(int i=0;i<int(output.size());i++){
            const Site& site=all.sites[i*stride];
            uint side=w.side[site.tri&0x7fffffffu]+(site.tri>>31);
            uint extra=0;
            auto d=direct(w,site,all.normals[side],quality,[&](uint,vec3 total,vec3 dir,vec3 mean){
                float cap=std::min(1.f,high(total)/(2*Pi));
                if(length(mean-dir*(1.f-.5f*cap))>.045f*.045f)++extra;
            });
            output[i]={d.color,d.rays,d.seen,extra};
            rays+=d.rays;
        }
        write("direct"+std::to_string(int(quality))+".bin",output);
        printf("%.2f direct %g %llu rays %.3f Mray/s\n",elapsed(),quality,rays,rays/((elapsed()-t)*1.e6));
    }
    for(int n:{64,128,256,384,512,768,1024,1536,2048,8192}){
        std::vector<vec3> directions;
        float phase=random01(n==8192?8111:437);
        for(int k=0;k<n;k++) {
            float a=2*Pi*phase;phase+=.61803398875f;if(phase>1)phase-=1;
            float s=(k+.5f)/n;
            directions.emplace_back(std::sqrt(s)*std::cos(a),std::sqrt(s)*std::sin(a),std::sqrt(1-s));
        }
        std::vector<vec3> signal(output.size());
        #pragma omp parallel for schedule(dynamic,12)
        for(int i=0;i<int(output.size());i++){
            const Site& site=all.sites[i*stride];
            uint f=site.tri&0x7fffffffu;
            auto g=all.normals[w.side[f]+(site.tri>>31)];
            Basis basis(g);
            for(auto v:directions){
                vec3 d=v.x*basis.t+v.y*basis.b+v.z*g;
                World::Hit h;
                if(w.trace(site.p,d,1.e30f,h,f))
                    signal[i]+=coarse.lookup(field,h.side,h.point)*w.mat(h.tri).diffuse(h.uv);
            }
            signal[i]/=float(n);
        }
        write("incoming"+std::to_string(n)+".bin",signal);
        printf("%.2f hemisphere %d %llu rays\n",elapsed(),n,output.size()*size_t(n));
    }
}
