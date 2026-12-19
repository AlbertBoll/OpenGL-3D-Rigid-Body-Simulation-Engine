#pragma once
#include "integrate.h"
// Non-recursive traversal on GL. Store the first node after each subtree
// so a missed box needs neither a per-thread stack nor a fixed depth.
struct Bounds {
    vec3 lo{1e30f},hi{-1e30f};
    void add(vec3 p){lo=min(lo,p);hi=max(hi,p);}
    void add(const Bounds& b){lo=min(lo,b.lo);hi=max(hi,b.hi);}
    float area() const {vec3 d=max(hi-lo,vec3(0));return d.x*d.y+d.z*(d.x+d.y);}
};
struct Node {Bounds box;uint end,leaf;};
struct Face {vec3 p,e,f;uint side,mask[2];};
static_assert(sizeof(Node)==32 && sizeof(Face)==48);
struct Hierarchy {
    struct Item {Bounds b;vec3 center;uint index;};
    std::vector<Item> items;
    std::vector<Node> nodes;
    std::vector<Face> faces;

    void split(uint first,uint until,uint depth){
        uint id=uint(nodes.size());
        Bounds centers,box;
        for(uint i=first;i<until;i++){
            box.add(items[i].b);
            centers.add(items[i].center);
        }
        const uint count=until-first;
        nodes.push_back({box,id+1,0});
        if(count<=4){
            nodes[id].leaf=first|(count<<28);
            return;
        }
        uint middle=first+count/2;
        float best=1.e30f;
        int axis=-1;
        float boundary=0;
        constexpr int steps=12;
        for(int k=0;k<3 && depth<40;k++){
            float extent=centers.hi[k]-centers.lo[k];
            if(extent<1.e-7f)continue;
            Bounds bins[steps],right;
            uint hits[steps]={};
            for(uint i=first;i<until;i++){
                const int b=std::min(int((items[i].center[k]-centers.lo[k])*(steps/extent)),steps-1);
                bins[b].add(items[i].b);hits[b]++;
            }
            Bounds left;
            float cost[steps]={};
            uint n=0;
            for(int i=0;i<steps-1;i++){
                left.add(bins[i]);n+=hits[i];cost[i]=left.area()*n;
            }
            n=0;
            for(int i=steps-1;i>0;i--){
                right.add(bins[i]);n+=hits[i];
                const float value=cost[i-1]+right.area()*n;
                if(n && n<count && value<best){
                    axis=k;best=value;boundary=centers.lo[k]+extent*(i/float(steps));
                }
            }
        }
        if(axis>=0){
            auto it=std::partition(items.begin()+first,items.begin()+until,[&](const Item& a){return a.center[axis]<boundary;});
            auto m=uint(it-items.begin());
            if(m>first && m<until)middle=m;
        }
        split(first,middle,depth+1);
        split(middle,until,depth+1);
        nodes[id].end=uint(nodes.size());
    }
    void build(const World& w){
        items.resize(w.tris.size());
        for(uint i=0;i<w.tris.size();i++){
            const auto& t=w.tris[i];
            auto& item=items[i];
            for(auto& v:t.v)item.b.add(v.p);
            item.index=i;
            item.center=(item.b.lo+item.b.hi)*.5f;
            item.b.lo-=vec3(1.e-5f);item.b.hi+=vec3(1.e-5f);
        }
        split(0,uint(items.size()),0);
        faces.resize(items.size());
        #pragma omp parallel for schedule(dynamic,512)
        for(int i=0;i<int(items.size());i++){
            uint t=items[i].index;
            const auto& v=w.tris[t].v;
            auto& face=faces[i];
            const auto& mat=w.mat(t);
            const uint emitting=w.emitter[t]!=missing;
            face={v[0].p,v[1].p-v[0].p,v[2].p-v[0].p,w.side[t]|(emitting<<30)|(mat.two<<31),{~0u,~0u}};
            if(mat.two){
                face.mask[0]=face.mask[1]=0;
                for(int y=0;y<8;y++)for(int x=0;x<8;x++){
                    float u=(x+.5f)/8,vv=(y+.5f)/8;
                    vec2 uv=v[0].uv*(1-u-vv)+v[1].uv*u+v[2].uv*vv;
                    if(mat.color->get(uv)[3]>=128)face.mask[y/4]|=1u<<((8*y+x)%32);
                }
            }
        }
        write("nodes.bin",nodes);
        write("faces.bin",faces);
        printf("%.2f BVH nodes %zu faces %zu\n",elapsed(),nodes.size(),faces.size());
    }
};
void outgoing(const World& w,const Grid& g,const fs::path& source) {
    auto q=read<vec3>(source/"total.rgb");
    check(q.size()==g.sites.size() && g.map==read<uint>(source/"addresses.bin"),"grid mismatch");
    std::vector<uint> outgoing(q.size());
    #pragma omp parallel for schedule(dynamic,256)
    for(int i=0;i<int(q.size());i++){
        auto& s=g.sites[i];
        uint f=s.tri&0x7fffffffu;
        const auto& v=w.tris[f].v;
        dvec3 a=dvec3(v[1].p)-dvec3(v[0].p),b=dvec3(v[2].p)-dvec3(v[0].p),p=dvec3(s.p)-dvec3(v[0].p);
        auto normal=cross(a,b);
        auto denom=std::max(dot(normal,normal),1.e-30);
        float u=float(dot(cross(p,b),normal)/denom),v2=float(dot(cross(a,p),normal)/denom);
        vec2 uv=v[0].uv*(1-u-v2)+v[1].uv*u+v[2].uv*v2;
        // Preserve the actual luminous silhouette for mirror paths. The
        // direct lobe and traced emission have complementary shader weights.
        vec3 emission=w.emitter[f]!=missing?w.mat(f).emission(uv):vec3(0);
        outgoing[i]=rgb9(q[i]*w.mat(f).diffuse(uv)+emission);
    }
    write("outgoing.bin",outgoing);
    printf("%.2f reflected field %zu\n",elapsed(),q.size());
}
