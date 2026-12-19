#pragma once
#include "sampling.h"

uint rgb9(vec3 a) {
    // RGB9E5 exponent shared by three positive mantissas. Scale the
    // low radiances to retain sub-microunit differences in penumbrae.
    return packF3x9_E1x5(clamp(a*256.f,vec3(0),vec3(65408)));
}
struct Sample {
    uint first,irradiance,moment;
};
static_assert(sizeof(Sample)==12);
struct Measures {
    uint rays{},seen{};
    float Ymean{};
};
struct InputLight {
    vec3 center;float radius;
    vec3 radiance;float area;
};

void buildLighting(const World& w,const Grid& grid,float quality,int passes,int samples) {
    const uint count=uint(grid.sites.size());
    check(count==grid.count,"incomplete grid");
    std::vector<vec3> primary(count);
    std::vector<Sample> indices(count+1);
    std::vector<InputLight> table;
    const auto N=w.lights.size();
    const bool pairs=N<255;
    // One angular offset per resolved aperture. Half a quantization
    // interval of the 8-bit visibility amplitude is approximately one
    // minimum GGX slope. Sub-slope offsets stay in the analytic cap.
    constexpr float angularResolution=.045f*.045f;
    struct Offset {uint index, xyz;};
    std::ofstream moments("directions.u32",std::ios::binary);
    std::ofstream filters("colors.u32",std::ios::binary);
    std::vector<uint> variable(w.mats.size(),missing);
    for(auto& s:w.lights){
        const auto& m=w.mats[s.mat];
        // A constant emitter has a single exact color. A patterned emitter
        // also stores the chromaticity of its visible part at each receiver.
        if(variable[s.mat]==missing){
            variable[s.mat]=0;
            if(auto* image=m.em){
                auto* base=image->data.get();
                for(size_t i=1;i<size_t(image->w)*image->h;++i){
                    const auto* p=base+4*i;
                    if(base[0]!=p[0] || base[1]!=p[1] || base[2]!=p[2]){
                        variable[s.mat]=1;break;
                    }
                }
            }
        }
        // The geometric support, not the texture dimensions, controls the
        // proposal. The scalar visibility represents projected visible flux.
        dvec3 average(0);
        for(int a=0;a<64;a++)for(int b=0;b<64;b++)
            average+=dvec3(m.emission(vec2((a+.5f)/64,(b+.5f)/64)));
        vec3 c=vec3(average/4096.);
        table.push_back({s.center,s.radius,c/std::max(1.e-15f,high(c)),0});
    }
    std::ofstream stream("visibility.u32",std::ios::binary);
    uint64_t rays=0,visible=0,words=0;
    double sum=0;
    double t=elapsed();
    const uint block=65536;
    std::vector<std::vector<uint>> lists(block);
    std::vector<std::vector<Offset>> shifts(block),colors(block);
    std::vector<Offset> expanded;
    size_t offsetCount=0,colorCount=0;
    for(uint offset=0;offset<count;offset+=block){
        const int length=int(std::min(count-offset,block));
        #pragma omp parallel for schedule(dynamic,64) reduction(+:rays,visible,sum)
        for(int j=0;j<length;j++){
            uint i=offset+j;
            const auto& site=grid.sites[i];
            uint side=w.side[site.tri&0x7fffffffu]+(site.tri>>31);
            auto& records=lists[j];
            records.clear();
            bool half=false;
            auto& offsets=shifts[j];
            offsets.clear();
            auto& chroma=colors[j];
            chroma.clear();
            auto d=direct(w,site,grid.normals[side],quality,[&](uint id,vec3 total,vec3 direction,vec3 mean){
                auto& light=w.lights[id];
                vec3 delta=site.p-light.center;
                float r2=light.radius*light.radius;
                float d2=dot(delta,delta);
                const float ratio=r2/std::max(d2,r2);
                const float omega=d2<=r2?4*Pi:2*Pi*ratio/(1+std::sqrt(std::max(0.f,1-ratio)));
                float fraction=std::clamp(high(total)/omega,0.f,1.f);
                const float cap=std::min(1.f,high(total)/(2*Pi));
                const float angularError=glm::length(mean-direction*(1.f-.5f*cap));
                uint packed=0;
                if(angularError>angularResolution){
                    const float chord=std::sqrt(omega/Pi);
                    vec3 offset=(mean-direction)/std::max(1.e-15f,chord);
                    packed=packSnorm4x8(vec4(offset,0))|0x1000000u;
                }
                const uint tint=variable[light.mat]?packUnorm4x8(vec4(total/high(total),0)):0;
                if(pairs) {
                    const uint index=uint(records.size()*2-unsigned(half));
                    if(packed)offsets.push_back({index,packed});
                    if(tint)chroma.push_back({index,tint});
                    uint weight=std::max(1u,uint(.5f+255*std::sqrt(fraction)));
                    uint code=id|(weight<<8);
                    if(half)records.back()|=code<<16;
                    else records.push_back(code);
                    half=!half;
                } else {
                    records.push_back(id);
                    records.push_back(std::bit_cast<uint>(fraction));
                    records.push_back(packed);
                    records.push_back(tint);
                }
            });
            primary[i]=d.color;
            rays+=d.rays;visible+=d.seen;sum+=Y(d.color);
        }
        expanded.clear();
        std::vector<Offset> tints;
        for(int j=0;j<length;j++){
            indices[offset+j].first=uint(words);
            for(auto entry:shifts[j]){
                check(2*words+entry.index<UINT32_MAX,"moment index overflow");
                expanded.push_back({uint(2*words)+entry.index,entry.xyz});
            }
            for(auto entry:colors[j]){
                check(2*words+entry.index<UINT32_MAX,"chromaticity index overflow");
                tints.push_back({uint(2*words)+entry.index,entry.xyz});
            }
            words+=lists[j].size();
            save(stream,lists[j].data(),lists[j].size());
        }
        if(!expanded.empty())save(moments,expanded.data(),expanded.size());
        if(!tints.empty())save(filters,tints.data(),tints.size());
        colorCount+=tints.size();
        offsetCount+=expanded.size();
        if(offset%(4*block)==0 || offset+block>=count){
            room(3);
            printf("%.2f direct %u/%u %.3f Mray/s %.3f lights/site %.7f meanQ %llu words\n",elapsed(),
                offset+length,count,rays/(elapsed()-t)/1.e6,double(visible)/(offset+length),sum/(offset+length),words);
        }
    }
    stream.close();check(stream.good() && words<UINT32_MAX,"invalid visibility stream");
    moments.close();check(moments.good(),"angular offsets");
    filters.close();check(filters.good(),"visible chromaticities");
    printf("%.2f measured %zu visible emitter colors\n",elapsed(),colorCount);
    printf("%.2f measured %zu sparse moment offsets\n",elapsed(),offsetCount);
    indices.back().first=uint(words);
    write("lights.bin",table);
    write("primary.rgb",primary);
    write("links.bin",indices);
    std::vector<vec3> previous(primary),next(count);
    // Jacobi transport on the same set of surface addresses. A cosine-
    // sampled hit contributes diffuse reflected radiance. Source emission
    // is excluded here because it was integrated explicitly above.
    for(int bounce=1;bounce<=passes;bounce++) {
        const int n=bounce==passes ? samples : std::max(16,samples/4);
        std::vector<vec3> directions;
        float phase=random01(431+bounce);
        for(int k=0;k<n;k++) {
            float a=2*Pi*phase;phase+=.61803398875f;if(phase>1)phase-=1;
            float s=(k+.5f)/n;
            directions.emplace_back(std::sqrt(s)*std::cos(a),std::sqrt(s)*std::sin(a),std::sqrt(1-s));
        }
        double average=0,peak=0; t=elapsed();
        for(uint offset=0;offset<count;offset+=block*4){
            const int last=int(std::min(count,offset+block*4));
            #pragma omp parallel for schedule(dynamic,64) reduction(+:average)
            for(int i=int(offset);i<last;i++){
                auto& site=grid.sites[i];
                auto f=site.tri&0x7fffffffu;
                vec3 g=grid.normals[w.side[f]+(site.tri>>31)];
                Basis basis(g);
                vec3 signal(0),moment(0);
                for(const auto& v:directions){
                    vec3 dir=v.x*basis.t+v.y*basis.b+v.z*g;
                    World::Hit h;
                    if(!w.trace(site.p,dir,1.e30f,h,f))continue;
                    vec3 reflectance=w.mat(h.tri).diffuse(h.uv);
                    vec3 q=grid.lookup(previous,h.side,h.point)*reflectance;
                    signal+=q;
                    moment+=dir*Y(q);
                }
                auto q=signal/float(n);
                next[i]=primary[i]+q;
                if(bounce==passes){
                    indices[i].irradiance=rgb9(q);
                    indices[i].moment=packSnorm4x8(vec4(moment/std::max(1.e-15f,Y(signal)),0));
                }
                average+=Y(q);
            }
            if(offset%(16*block)==0 || last==int(count)){
                room(2);
                printf("%.2f pass %d %d/%u %.3f Mray/s %.8f indirectQ\n",elapsed(),bounce,last,count,last*double(n)/(elapsed()-t)/1.e6,average/last);
            }
        }
        previous.swap(next);
    }
    write("samples.bin",indices);
    write("total.rgb",previous);
    write("patches.bin",grid.patches);
    write("columns.bin",grid.columns);
    write("addresses.bin",grid.map);
    printf("%.2f finished %u sites, %llu visibility words\n",elapsed(),count,words);
}
