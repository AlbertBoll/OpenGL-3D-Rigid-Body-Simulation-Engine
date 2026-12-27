// Included in SurfaceFile after whole-file authentication. The linked side
// table, both trees and every site have to agree before the first GL upload.
bool ValidMixedSurface(Words grid,Words d,const DirectionalLightmap& map,size_t base,std::stop_token stop)
{
    constexpr size_t header=56;
    if(d.size()<header || d[0]!=0x3153584du || !d[1] || d[2]!=grid[3] || d[3]!=grid[7] ||
       grid[6]>=1u<<30 || d[15]!=2 || !d[11] || d[11]>d[3] || (grid[15]==1)!=(d[11]==d[3]))return false;
    const size_t n=d[1],faces=d[2],sites=d[3],layers=d[4],over=d[5],w=d[6],h=d[7],owners=d[8],draws=d[9];
    if(base>sites)return false;
    // The validated CTL1 suffix keeps twice the stride to retain small
    // differences across neighboring contact samples.
    const size_t physical=base+2*(sites-base);
    if(grid[10]+6*physical!=grid.size())return false;
    const size_t triangles=header+8*n,hits=triangles+12*faces,lights=hits+2*physical;
    const size_t tree=lights+12*owners+16*draws,decals=tree+8*layers,image=decals+16*over;
    const auto opacity=std::bit_cast<float>(d[10]);
    if(faces>=1u<<28 || over>=1u<<28 || w>16384 || h>16384 || owners>64 || draws>65535 ||
       bool(over)!=bool(layers) || bool(over)!=bool(draws) || bool(over)!=bool(w) || bool(over)!=bool(h) ||
       !Finite(d[10]) || opacity<0 || opacity>1 || lights!=d[12] || tree!=d[13] || image!=d[14] ||
       image+w*h!=d.size())return false;
    // Source, layout, ownership policy and the two field roots (or the
    // diagnostic measurement and fill identities). All are covered by the pin.
    for(size_t k=16;k<header;k+=8)
        if(std::ranges::all_of(d.subspan(k,8),[](unsigned word){return !word;}))return false;

    auto hierarchy=[&](size_t start,size_t nodes,size_t count){
        if(!nodes || d[start+6]!=nodes)return false;
        size_t next=0;
        for(size_t j=0;j<nodes;++j){
            const auto k=start+8*j;
            for(size_t a=0;a<3;++a)
                if(!Finite(d[k+a]) || !Finite(d[k+3+a]) ||
                   std::bit_cast<float>(d[k+a])>std::bit_cast<float>(d[k+3+a]))return false;
            const size_t end=d[k+6],leaf=d[k+7];
            if(end<=j || end>nodes)return false;
            if(leaf){
                if(end!=j+1 || (leaf&0xfffffffu)!=next || !(leaf>>28) || (leaf>>28)>4)return false;
                next+=leaf>>28;
            }else{
                if(end<=j+2)return false;
                const size_t right=d[k+14];
                if(right<=j+1 || right>=end || d[start+8*right+6]!=end)return false;
            }
        }
        return next==count;
    };
    if(!hierarchy(header,n,faces) || (layers && !hierarchy(tree,layers,over)))return false;
    std::vector<unsigned> tag(faces),owner(faces);
    size_t side=0;
    for(const auto& row:map.draws)for(size_t i=0;i<row.triangles;++i){
        tag[row.first+i]=unsigned(side) | (unsigned(row.mixedBack)<<31);
        side+=1+row.mixedBack;
    }
    if(side!=grid[6])return false;
    for(size_t i=0;i<owners;++i){
        const size_t k=lights+12*i, first=d[k],end=first+d[k+1];
        if(d[k+2]>=map.draws.size() || d[k+3]<1 || d[k+3]>2 ||
           (d[k+3]==1)!=bool(d[k+4]|d[k+5]))return false;
        const auto& row=map.draws[d[k+2]];
        if(first<row.first || first>=end || end>row.first+row.triangles)return false;
        for(size_t j=6;j<12;++j)if(!Finite(d[k+j]) || (j>=9 && (d[k+j]>>31)))return false;
        for(auto j=first;j<end;++j){
            if(owner[j])return false;
            owner[j]=unsigned(i+1);
        }
    }
    std::vector<bool> visited(faces);
    for(size_t i=triangles;i<hits;i+=12){
        const size_t face=d[i+11];
        if(face>=faces || visited[face] || tag[face]!=d[i+9] || owner[face]!=d[i+10])return false;
        visited[face]=true;
        for(size_t j=0;j<9;++j)if(!Finite(d[i+j]))return false;
    }
    size_t covered=0;
    for(size_t i=0;i<sites;++i){
        if((i&65535u)==0 && stop.stop_requested())return false;
        if(i>=base){
            const size_t k=grid[10]+6*base+12*(i-base),o=hits+2*base+4*(i-base);
            for(size_t j=0;j<12;++j){
                const auto x=std::bit_cast<float>(grid[k+j]);
                if(!std::isfinite(x) || (j%6<3 ? x<0 : std::abs(x)>1.0001f))return false;
            }
            for(size_t j=0;j<3;++j)
                if(!Finite(d[o+j]) || std::bit_cast<float>(d[o+j])<0)return false;
            if(d[o+3]>1)return false;
            covered+=d[o+3];
            continue;
        }
        const auto rgb=[](unsigned v){return !v || v>=1024;};
        const auto moment=[](unsigned v){
            const auto mag=v&32767u;
            return !v || (mag>=512 && mag<=(61u<<9));
        };
        for(size_t j=0;j<2;++j){
            const auto k=grid[10]+6*i+3*j;
            if(!rgb(grid[k]&65535u) || !rgb(grid[k]>>16) || !rgb(grid[k+1]&65535u) ||
               !moment(grid[k+1]>>16) || !moment(grid[k+2]&65535u) || !moment(grid[k+2]>>16))return false;
        }
        const auto a=d[hits+2*i],b=d[hits+2*i+1];
        if(!rgb(a&65535u) || !rgb(a>>16) || !rgb(b&65535u) || (b>>16)>1)return false;
        covered+=b>>16;
    }
    if(covered!=d[11])return false;
    size_t next=0;
    std::vector<bool> seen(over);
    for(size_t i=0;i<draws;++i){
        const size_t k=lights+12*owners+16*i;
        if(!(d[k]|d[k+1]) || d[k+5]!=next || !d[k+6] || d[k+7]>=draws+map.draws.size())return false;
        next+=d[k+6];
    }
    if(next!=over)return false;
    for(size_t i=decals;i<image;i+=16){
        for(size_t j=0;j<15;++j)if(!Finite(d[i+j]))return false;
        const size_t id=d[i+15];
        if(id>=over || seen[id])return false;
        seen[id]=true;
    }
    return true;
}
