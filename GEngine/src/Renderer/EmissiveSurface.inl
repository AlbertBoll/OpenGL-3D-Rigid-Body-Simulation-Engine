// Included inside GEngine::SurfaceFile. Version 4 uses a spatial GELM
// with one address per oriented side. Prove all GPU offsets before upload.
bool ValidEmissiveSurface(Words grid, Words detail, const DirectionalLightmap& map,
                          std::stop_token stop)
{
    const bool mixed=map.mixedSurface;
    if(grid.size()<16 || grid[0]!=0x32564c53u || grid[1]!=(mixed?5u:4u) || grid[2]!=grid.size() ||
       !map.spatial || !map.indexedSides || grid[6]!=map.indexedSides)return false;
    const size_t sides=grid[6], sites=grid[7], lamps=grid[8], patches=grid[9];
    const size_t coefficients=grid[10], geometry=grid[12], columns=grid[13], table=grid[14];
    if(!sites || (mixed ? lamps!=0 : !lamps) || geometry!=16+sides || columns!=geometry+12*patches ||
       table<columns || (table-columns)%2 || coefficients<table+8*lamps ||
       grid[11]!=grid.size())return false;
    if(mixed){
        if((grid[15]!=1 && grid[15]!=2) || coefficients+6*sites>grid.size())return false;
    }else if(grid[15]!=3*(sites+1) || coefficients+grid[15]>grid.size())return false;

    size_t patch=0, column=columns, site=0;
    for(size_t i=16;i<geometry;i++){
        if((i&65535u)==0 && stop.stop_requested())return false;
        const auto address=grid[i];
        if(!(address>>31)){
            if(address!=site++)return false;
            continue;
        }
        if((address&0x7fffffffu)!=patch || patch>=patches)return false;
        const size_t base=geometry+12*patch++;
        for(size_t j=0;j<10;j++){
            if(!Finite(grid[base+j]) || std::abs(std::bit_cast<float>(grid[base+j]))>1.e15f)return false;
        }
        const size_t n=grid[base+11];
        const auto peak=std::bit_cast<float>(grid[base+9]);
        if(!n || peak<0 || peak>float(n) || grid[base+10]!=(column-columns)/2 ||
           column+2*(n+1)>table)return false;
        for(size_t j=0;j<=n;j++,column+=2){
            if(grid[column]!=site || !grid[column+1])return false;
            site+=grid[column+1];
            if(site>sites)return false;
        }
    }
    if(column!=table || patch!=patches || site>sites)return false;
    size_t extension=table+8*lamps;
    for(size_t i=table;i<extension;i+=8){
        for(size_t k=0;k<7;k++){
            const auto value=std::bit_cast<float>(grid[i+k]);
            if(!std::isfinite(value) || std::abs(value)>1.e15f || (k>=4 && (value<0 || value>1)))return false;
        }
        if(std::bit_cast<float>(grid[i+3])<=0 || grid[i+7])return false;
    }

    // VDC1 replaces the pair stream by byte-addressed delta codes. A
    // dictionary code or an escaped delta always recovers the exact pair.
    Words dictionary;
    const bool colored=extension<coefficients && grid[extension]==0x33434456u;
    const bool angular=colored || (extension<coefficients && grid[extension]==0x32434456u);
    if(mixed && extension<coefficients && grid[extension]!=0x314c5443u)return false;
    if(angular || (extension<coefficients && grid[extension]==0x31434456u)){
        // VDC2 reserves FF for an extra signed first moment. Large
        // light tables instead keep one unrestricted ID per record.
        if(!angular && lamps>=256)return false;
        const size_t count=angular ? (lamps<255?255-lamps:0) : 256-lamps;
        if(extension+1+count>coefficients)return false;
        dictionary=grid.subspan(extension+1,count);
        for(auto pair:dictionary)
            if(pair<256 || pair>65535 || (pair&255u)>=lamps)return false;
        extension+=1+dictionary.size();
    }
    // CTL1 orders contact tiles by (patch, y, x). Patch prefixes identify
    // disjoint search ranges. All additional site IDs are implicit.
    if(extension<coefficients){
        const size_t first=extension+5+patches;
        if(first>=coefficients || (coefficients-first)%2 ||
           grid[extension]!=0x314c5443u || grid[extension+1]!=site)return false;
        const size_t tiles=(coefficients-first)/2, n=grid[extension+3];
        const auto width=std::bit_cast<float>(grid[extension+2]);
        if(!(width>0) || !std::isfinite(width) || n<2 || n>65535 ||
           site+tiles*(n+1)*(n+1)!=sites || grid[extension+4] || grid[first-1]!=tiles)return false;
        for(size_t p=0;p<patches;p++){
            const size_t begin=grid[extension+4+p], end=grid[extension+5+p];
            if(end<begin || end>tiles)return false;
            for(size_t j=begin;j<end;j++){
                if((j&65535u)==0 && stop.stop_requested())return false;
                const auto k=first+2*j;
                if(grid[k+1]>255 || (j>begin && grid[k-2]>=grid[k]))return false;
            }
        }
    }else if(site!=sites)return false;

    if(mixed)return ValidMixedSurface(grid,detail,map,site,stop);
    const Words samples=grid.subspan(coefficients);
    const Words links=samples.subspan(grid[15]);
    const size_t limit=samples[3*sites];
    if(samples[0] || (dictionary.empty()?limit:(limit+3)/4)!=links.size())return false;
    const auto byte=[&](size_t n){return (links[n/4]>>(8*(n%4)))&255u;};
    if(!dictionary.empty())
        for(size_t i=limit;i<4*links.size();i++)if(byte(i))return false;
    for(size_t i=0;i<sites;i++){
        if((i&65535u)==0 && stop.stop_requested())return false;
        const size_t start=samples[3*i], end=samples[3*i+3];
        if(end<start || end>limit)return false;
        // Each source contributes at most once. Each list is strictly
        // ordered. Small tables encode pairs, large ones retain 32-bit IDs.
        size_t first=0;
        if(!dictionary.empty()){
            for(size_t j=start;j<end;){
                auto code=byte(j++);
                // VDC3 reserves an invalid SNORM8 prefix for the normalized
                // RGB of a visible subregion. Color may precede a moment.
                if(colored && code==255 && j<end && byte(j)==128){
                    if(end-j<5 || (byte(j+1)!=255 && byte(j+2)!=255 && byte(j+3)!=255))return false;
                    j+=4;
                    code=byte(j++);
                }
                if(angular && code==255){
                    if(end-j<4 || byte(j)==128 || byte(j+1)==128 || byte(j+2)==128)return false;
                    j+=3;
                    code=byte(j++);
                    if(code==255)return false;
                }
                if(code<dictionary.size())first+=dictionary[code]&255u;
                else{
                    if(j==end || !byte(j++))return false;
                    first+=code-dictionary.size();
                }
                if(first++>=lamps)return false;
            }
        }else if(!angular && lamps<=256){
            for(size_t j=start;j<end;j++){
                for(unsigned shift:{0u,16u}){
                    const unsigned v=(links[j]>>shift)&65535u;
                    if(!v && shift && j+1==end)continue;
                    const auto id=v&255u;
                    if(!(v>>8) || id<first || id>=lamps)return false;
                    first=id+1;
                }
            }
        }else{
            const size_t stride=colored?4:angular?3:2;
            if((end-start)%stride)return false;
            for(size_t j=start;j<end;j+=stride){
                if(angular && links[j+2]){
                    const auto xyz=links[j+2];
                    if((xyz>>24)!=1 || (xyz&255u)==128 || ((xyz>>8)&255u)==128 ||
                       ((xyz>>16)&255u)==128)return false;
                }
                if(colored && links[j+3]){
                    const auto rgb=links[j+3];
                    if((rgb>>24) || ((rgb&255u)!=255 && ((rgb>>8)&255u)!=255 && (rgb>>16)!=255))return false;
                }
                const auto f=std::bit_cast<float>(links[j+1]);
                if(links[j]<first || links[j]>=lamps || !std::isfinite(f) || f<0 || f>1)return false;
                first=links[j]+1;
            }
        }
    }

    // Stackless reflection traversal advances monotonically. Even Balanced
    // must reject a malformed tree before sharing the authenticated grid.
    if(detail.size()<4 || detail[0]!=0x32485642u || detail[2]!=grid[3] || detail[3]!=sites)return false;
    const size_t nodes=detail[1], faces=detail[2], begin=4+8*nodes;
    if(!nodes || begin+12*faces+sites!=detail.size() || detail[10]!=nodes)return false;
    size_t next=0;
    for(size_t i=0;i<nodes;i++){
        const size_t at=4+8*i;
        if((i&65535u)==0 && stop.stop_requested())return false;
        for(size_t j=0;j<3;j++){
            const auto lo=std::bit_cast<float>(detail[at+j]), hi=std::bit_cast<float>(detail[at+j+3]);
            if(!std::isfinite(lo) || !std::isfinite(hi) || lo>hi)return false;
        }
        const auto end=detail[at+6], leaf=detail[at+7];
        if(end<=i || end>nodes)return false;
        if(leaf){
            if(end!=i+1 || (leaf&0xfffffffu)!=next || !(leaf>>28))return false;
            next+=leaf>>28;
        }else{
            if(end<=i+2 || detail[at+14]>=end || detail[4+8ull*detail[at+14]+6]!=end)return false;
        }
    }
    if(next!=faces)return false;
    for(size_t i=begin;i<begin+12*faces;i+=12){
        if((i&65535u)==4 && stop.stop_requested())return false;
        for(size_t j=0;j<9;j++)if(!Finite(detail[i+j]))return false;
        const auto side=detail[i+9];
        // High bits identify two-sided geometry and directly emitting faces.
        if((side&0x3fffffffu)+(side>>31)>=sides)return false;
    }
    return true;
}
