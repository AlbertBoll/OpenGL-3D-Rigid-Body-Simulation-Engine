// Included inside Grid. Extra samples are laid out in contiguous square
// tiles on each face. Both sides of a cutout retain independent directories.
std::vector<uint> refinement;
void refine(const World& w,const fs::path& path,bool survey=false){
    check((survey || sites.size()==count) && refinement.empty(),"initial grid");
    auto data=read<uint>(path/"extra.bin");
    check(data.size()>2 && (data.size()-2)%5==0,"extra rows");
    const auto steps=data[0];
    const float width=std::bit_cast<float>(data[1]);
    check(steps>1 && steps<65536 && width>0 && std::isfinite(width),"tile spacing");
    size_t n=(data.size()-2)/5;
    size_t added=n*(steps+1ull)*(steps+1ull);
    check(added+count<0x80000000ull,"too many sites");
    if(!survey)sites.reserve(count+added);
    refinement={0x314c5443u,count,data[1],steps};
    auto first=5+patches.size();
    refinement.resize(first+2*n);
    size_t row=0;
    for(uint j=0;j<patches.size();j++){
        refinement[4+j]=uint(row);
        const auto& g=patches[j];
        while(row<n && data[2+5*row]==j){
            auto at=&data[2+5*row];
            const uint f=at[1],side=at[2],xy=at[3];
            check(f<w.tris.size() && side>=w.side[f] && side<=w.side[f]+w.mat(f).two &&
                  map[side]==(j|0x80000000u) && at[4]<=255u,"contact ownership");
            check(refinement[4+j]==row || data[2+5*(row-1)+3]<xy,"contact order");
            refinement[first+2*row]=xy;
            refinement[first+2*row+1]=at[4];
            vec3 center(0);
            for(auto& vertex:w.tris[f].v)center+=vertex.p;
            center/=3.f;
            const float len=float(g.n)/length(g.u),h=1.f/length(g.v);
            vec3 u=unit(g.u),v=unit(g.v);
            uint tag=f|((side-w.side[f])<<31);
            for(uint y=0;y<=steps;y++){
                float rise=width*((xy>>16)+float(y)/steps);
                for(uint x=0;x<=steps;x++){
                    float t=std::clamp(width*((xy&65535u)+float(x)/steps),0.f,len);
                    vec3 p=g.p+u*t+v*std::min(rise,h*g.height(g.n*t/len));
                    auto d=center-p;
                    if(!survey || mix32(count+uint(row)*(steps+1)*(steps+1)+y*(steps+1)+x)%256==0)
                        sites.push_back({p+d*std::min(.1f,.00008f/std::max(length(d),1.e-8f)),tag});
                }
            }
            row++;
        }
    }
    refinement[first-1]=uint(row);
    check(row==n && (survey || sites.size()==count+added),"unknown tile");
    count+=uint(added);
    printf("%.2f %zu contact tiles, %zu extra sites, %u total\n",elapsed(),n,added,count);
}
vec3 refined(const std::vector<vec3>& q,uint patch,vec3 d,vec3 base) const {
    const auto first=5+patches.size();
    uint lo=refinement[4+patch],end=refinement[5+patch];
    if(lo==end)return base;
    const Patch& chart=patches[patch];
    auto width=std::bit_cast<float>(refinement[2]);
    vec2 uv=max(vec2(dot(d,unit(chart.u)),dot(d,unit(chart.v)))/width,vec2(0));
    if(uv.x>=65536.f||uv.y>=65536.f)return base;
    const uint key=uint(uv.x)|(uint(uv.y)<<16);
    uint hi=end;
    while(lo<hi){
        uint mid=(lo+hi)>>1;
        if(refinement[first+2*mid]<key)lo=mid+1;
        else hi=mid;
    }
    if(lo==end || refinement[first+2*lo]!=key)return base;
    const uint n=refinement[3],w=n+1,mask=refinement[first+2*lo+1];
    vec2 f=fract(uv)*float(n),alpha=fract(f);
    uint i=refinement[1]+lo*w*w+std::min(uint(f.x),n-1)+std::min(uint(f.y),n-1)*w;
    vec3 a=mix(q[i],q[i+1],alpha.x),b=mix(q[i+w],q[i+w+1],alpha.x);
    // Fade at the exterior edge of a connected region only. Adjacent
    // tiles share the boundary site locations and independently solved values.
    uint x=f.x*2>n,y=f.y*2>n;
    vec2 edge=smoothstep(vec2(0),vec2(2),min(f,float(n)-f));
    float t=(mask&(1u<<x))?1.f:edge.x;
    if(!(mask&(4u<<y)))t*=edge.y;
    if(!(mask&(16u<<(x+2*y))))t*=1.f-(1.f-edge.x)*(1.f-edge.y);
    return mix(base,mix(a,b,alpha.y),t);
}
