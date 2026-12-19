#pragma once
#include "sampling.h"
// World-space footprints of actual contacts. Resolve direct, projected
// radiance independently at every query and on the two triangle grids.
struct Probe {vec3 p;uint side;uint face;};
void truth(const World& w, const fs::path& input, float scale, float quality) {
    constexpr int n=128;
    auto locations=read<vec2>(input/"points.bin");
    std::vector<Probe> pts(n*n*locations.size());
    std::vector<float> perSource(w.lights.size()*pts.size(),0.f);
    std::vector<vec3> reference(pts.size());
    for(int row=0;row<int(locations.size());row++) {
        auto base=locations[row];
        unsigned valid=0;
        #pragma omp parallel for schedule(dynamic,16) reduction(+:valid)
        for(int j=0;j<n*n;j++){
            const uint i=row*n*n+j;
            auto xz=base+vec2(float(j%n)+.5f-n*.5f,float(j/n)+.5f-n*.5f)*scale;
            vec3 s(xz.x,.371f,xz.y);
            World::Hit hit;
            pts[i].face=missing;
            if(!w.trace(s,{0,-1,0},.002f,hit))continue;
            auto& t=w.tris[hit.tri].v;
            vec3 normal=unit(cross(t[1].p-t[0].p,t[2].p-t[0].p));
            if(normal.y<.99f)continue;
            pts[i]={hit.point,hit.side,hit.tri};
            valid++;
            reference[i]=direct(w,{hit.point,hit.tri},normal,quality,[&](uint k,vec3 value,vec3 direction){
                perSource[w.lights.size()*i+k]=Y(value)*(std::max(0.f,dot(normal,direction))/Pi);
            }).color;
        }
        printf("%.2f plane %d (%u valid)\n",elapsed(),row,valid);
        room(2);
    }
    write("truth.rgb",reference);
    write("points.u32",pts);
    write("sources.f",perSource);
}
void resample(const World& w, const fs::path& folder,const fs::path& reference,float rate,float quality,const fs::path& extra) {
    auto pts=read<Probe>(reference/"points.u32");
    std::vector<bool> marked(w.sides,false);
    for(auto& p:pts)if(p.face!=missing)marked[p.side]=true;
    Grid g;
    g.make(w,rate,false,folder.empty()?std::vector<float>{}:read<float>(folder/"spacing.bin"));
    if(!extra.empty())g.refine(w,extra);
    std::vector<vec3> lights(g.count,vec3(0));
    unsigned needed=0;
    #pragma omp parallel for schedule(dynamic,256) reduction(+:needed)
    for(int i=0;i<int(g.sites.size());i++){
        auto& s=g.sites[i];
        auto f=s.tri&0x7fffffffu;
        const auto side=w.side[f]+(s.tri>>31);
        if(marked[side]){
            ++needed;
            lights[i]=direct(w,s,g.normals[side],quality,[](uint,vec3,vec3){}).color;
        }
    }
    std::vector<vec3> results(pts.size(),vec3(0));
    for(size_t i=0;i<pts.size();i++){
        const auto& p=pts[i];
        if(p.face!=missing)results[i]=g.lookup(lights,p.side,p.p);
    }
    write("test.rgb",results);
    printf("%.2f reconstructed %zu points from %u surface sites\n",elapsed(),pts.size(),needed);
}
