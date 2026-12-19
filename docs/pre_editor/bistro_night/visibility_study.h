#pragma once
#include "sampling.h"
// Compare the direct estimator's angular first moment with the measured
// first moment of area sources in the actual layout. No camera is used.
void directions(const World& w,const Grid& g,float quality){
    struct Test {
        float Yref,Ybase,Yshifted,Yquantized;
        float weighted,refSine,mean,maxError;
        float sines[6];
        uint lamps,face;
    };
    std::vector<Test> tests(g.sites.size());
    #pragma omp parallel for schedule(dynamic,64)
    for(int i=0;i<int(g.sites.size());i++){
        Test& q=tests[i];auto& site=g.sites[i];
        uint f=site.tri&0x7fffffffu;
        q.face=f;
        if(w.emitter[f]!=missing)continue;
        vec3 normal=g.normals[w.side[f]+(site.tri>>31)];
        auto result=direct(w,site,normal,quality,[&](uint id,vec3 total,vec3 dir,vec3 mean){
            const auto& source=w.lights[id];
            auto d=distance(site.p,source.center);
            float r=source.radius/std::max(d,source.radius);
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
            Basis frame(dir);
            vec2 uv(dot(mean,frame.t)/r,dot(mean,frame.b)/r);
            vec2 cell=round(uv*7.f)*(1.f/7);
            float u=Y(total)/Pi;
            vec3 delta=(cell.x*frame.t+cell.y*frame.b)*r;
            vec3 moved=unit(delta+dir*std::sqrt(std::max(0.f,1-dot(delta,delta))));
            float exact=dot(mean,normal);
            float cap=cosine(dir);
            q.Yref+=exact*u;
            q.Ybase+=cap*u;
            q.Yshifted+=cosine(unit(mean))*u;
            q.Yquantized+=cosine(r>.02f?moved:dir)*u;
            q.weighted+=std::abs(cap-exact)*u;
            q.refSine+=u*r;
            q.mean+=u*length(uv);
            q.maxError=std::max(q.maxError,std::abs(cap-exact)*u);
            int slot=0;
            for(float angle:{.01f,.02f,.04f,.08f,.16f})slot+=r>angle;
            q.sines[slot]++;
            q.lamps++;
        });
        check(std::abs(Y(result.color)-q.Yref)<2.e-5f*std::max(q.Yref,.1f),"moment mismatch");
    }
    printf("%.2f measured %zu samples\n",elapsed(),tests.size());
    write("comparison.bin",tests);
}
