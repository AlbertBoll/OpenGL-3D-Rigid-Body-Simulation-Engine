#pragma once
#include "sampling.h"
void apertureStudy(const World& w,const Grid& grid,float quality){
    struct SampleStats {
        float lights[8],energy[8],ref,cap,continuous;
        float coded[8],compact[8],fluxError,peak;
        uint face;
    };
    static_assert(sizeof(SampleStats)==38*4);
    std::vector<SampleStats> stats(grid.sites.size());
    #pragma omp parallel for schedule(dynamic,32)
    for(int i=0;i<int(stats.size());i++){
        auto& s=stats[i];
        const auto p=grid.sites[i];
        s.face=p.tri&0x7fffffffu;
        vec3 normal=grid.normals[w.side[s.face]+(p.tri>>31)];
        auto test=direct(w,p,normal,quality,[&](uint id,vec3 total,vec3 direction,vec3 mean){
            auto& source=w.lights[id];
            float d=distance(p.p,source.center);
            float r=source.radius/std::max(d,source.radius);
            float extent=d<=source.radius ? 2.f:r*r/(1+std::sqrt(std::max(0.f,1-r*r)));
            float t=std::min(1.f,high(total)/(2*Pi)),sine=std::sqrt(t*(2-t));
            auto cosine=[&](vec3 v) {
                float x=dot(v,normal);
                if(x<=-sine)return 0.f;
                float a=x;
                if(x<sine){
                    float z=x/sine,h=std::sqrt(std::max(0.f,1-z*z));
                    a=std::max(0.f,(x*(std::acos(-z)+z*h)+(2.f/3)*sine*h*h*h)/Pi);
                }
                return a*(1.f-.5f*t);
            };
            float u=Y(total)/Pi;
            s.ref+=dot(normal,mean)*u;
            s.cap+=cosine(direction)*u;
            s.continuous+=cosine(unit(mean))*u;
            const float chord=std::sqrt(2*extent);
            vec3 vec=(mean-direction)/chord;
            const auto estimated=[&](float levels) {
                vec3 moment=direction+chord/levels*round(clamp(vec,vec3(-1),vec3(1))*levels);
                return std::max(0.f,dot(normal,moment))*u;
            };
            float error=length(mean-direction*(1-.5f*t));
            float base=cosine(direction)*u;
            float a=estimated(127),b=estimated(15);
            float limit=0.f;
            for(int k=0;k<8;k++){
                bool extended=error>limit;
                s.lights[k]+=extended;
                s.energy[k]+=extended*u;
                s.coded[k]+=extended?a:base;
                s.compact[k]+=extended?b:base;
                limit=k==0?.0005f:limit*2;
            }
            const float fraction=std::min(1.f,high(total)/(2*Pi*extent));
            const float z=std::max(1.f,round(255.f*std::sqrt(fraction)))/255.f;
            s.fluxError+=std::abs(z*z/fraction-1)*dot(normal,mean)*u;
            s.peak=std::max(s.peak,length(vec));
        });
        check(std::abs(Y(test.color)-s.ref)<2.e-5f*std::max(s.ref,.1f),"moment mismatch");
    }
    write("errors.bin",stats);
    printf("%.2f %zu simulated apertures from %u sites\n",elapsed(),stats.size(),grid.count);
}
