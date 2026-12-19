#pragma once
#include "transport.h"
#include <glm/gtc/quaternion.hpp>

// Project the cutout-aware source geometry once to recover rigid calibration
// landmarks. The registration process never moves a receiver, emitter or prop.
void locate(const World& w,const fs::path& path) {
    struct Pixel {float depth;uint tri;};
    std::ifstream in(path);
    std::string name;
    while(in>>name){
        check(name.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyz_")==std::string::npos,"filename");
        vec3 p;quat q;float angle;
        check(bool(in>>p.x>>p.y>>p.z>>q.x>>q.y>>q.z>>q.w>>angle),"missing camera");
        const int width=1200,height=675;
        const float focal=.5f*height/std::tan(glm::radians(.5f*angle));
        std::vector<Pixel> pbo(width*height);
        #pragma omp parallel for schedule(dynamic,32)
        for(int i=0;i<width*height;i++) {
            float u=i%width+.5f-width*.5f, v=height*.5f-(i/width+.5f);
            vec3 d=q*vec3(u/focal,v/focal,-1.f);
            World::Hit h;
            if(w.trace(p,d,1000,h)){
                float z=dot(d,h.point-p)/dot(d,d);
                pbo[i]={z,h.tri};
            }else pbo[i]={0,missing};
        }
        write(name+".depth",pbo);
        printf("%.2f %s\n",elapsed(),name.c_str());
    }
}
