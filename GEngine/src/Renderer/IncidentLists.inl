// Included in SurfaceFile, after validation of the complete VDC3 graph.
// Only the private upload image changes. The file, identity, site numbering,
// contribution order and every visibility/moment/tint byte remain intact.
size_t PackIncidentLists(std::span<unsigned> grid,std::stop_token stop)
{
    const unsigned lamps=grid[8],sites=grid[7],columns=grid[13],table=grid[14];
    const size_t tag=table+8ull*lamps;
    if(lamps>=255 || tag>=grid[10] || grid[tag]!=0x33434456u || table<=columns)
        return grid.size();
    auto sitesAndLinks=grid.subspan(grid[10]);
    const auto limit=sitesAndLinks[3ull*sites];
    // The first-moment word has three signed bytes. Use its free byte
    // only when it can hold the exact list length for every site.
    if(limit>=0x80000000u)return grid.size();
    for(unsigned i=0;i<sites;i++){
        if((i&65535u)==0 && stop.stop_requested())return 0;
        const auto* row=sitesAndLinks.data()+3ull*i;
        if((row[2]>>24) || row[3]-row[0]>255)return grid.size();
    }
    auto* links=reinterpret_cast<unsigned char*>(sitesAndLinks.data()+grid[15]);
    constexpr unsigned packed=0x80000000u;
    // A hash selects a candidate only. Retain its original bytes so an
    // exact duplicate never requires chasing (or trusting) a reference.
    struct List { unsigned site{}; unsigned char size{},bytes[255]; };
    struct Span { unsigned start{},size{}; };
    // Equal four-byte prefixes need not have the same continuation. Keep
    // three recent literal positions per bucket, independent of scene size.
    struct Bucket { Span recent[3]; };
    std::vector<List> lists(1u<<14);
    std::vector<Bucket> literals(1u<<13);
    const auto bucket=[&](const unsigned char* p)->Bucket&{
        unsigned word;
        std::memcpy(&word,p,4);
        return literals[(word*2654435769u)>>19];
    };
    unsigned used=0;
    for(unsigned i=0;i<sites;i++){
        if((i&65535u)==0 && stop.stop_requested())return 0;
        auto* row=sitesAndLinks.data()+3ull*i;
        const unsigned size=row[3]-row[0];
        const auto* input=links+row[0];
        const std::string_view key(reinterpret_cast<const char*>(input),size);
        auto& last=lists[std::hash<std::string_view>{}(key)&(lists.size()-1)];
        if(last.site && size==last.size && !std::memcmp(input,last.bytes,size)){
            const auto* same=sitesAndLinks.data()+3ull*(last.site-1);
            row[0]=same[0];
            row[2]|=same[2]&0xff000000u;
            continue;
        }
        last.site=i+1;
        last.size=static_cast<unsigned char>(size);
        auto* raw=last.bytes;
        std::memcpy(raw,input,size);

        // Tokens 223..254 at a record boundary denote a two-byte span
        // only in flagged lists. A list using such an original token is
        // kept literal. Never cut the tint, moment or pair of a record.
        unsigned char next[255];
        bool plain=false;
        for(unsigned j=0;j<size;){
            unsigned k=j;
            if(raw[k]>=223 && raw[k]<255){plain=true;break;}
            if(raw[k]==255 && raw[k+1]==128)k+=5;
            if(raw[k]==255)k+=4;
            k+=raw[k]<(255-lamps)?1:2;
            next[j]=static_cast<unsigned char>(k);
            j=k;
        }
        const unsigned start=used;
        const auto literal=[&](unsigned first,unsigned end){
            // Only index a completed literal run. Reads can never nest.
            for(unsigned k=first;k+4<=end;k=next[k]){
                auto& recent=bucket(raw+k).recent;
                recent[2]=recent[1];
                recent[1]=recent[0];
                recent[0]={used+k-first,end-k};
            }
            std::memcpy(links+used,raw+first,end-first);
            used+=end-first;
        };
        if(plain){
            std::memcpy(links+used,raw,size);
            used+=size;
        }else{
            unsigned head=0;
            for(unsigned j=0;j+4<=size;){
                const auto longest=std::min(11u,size-j);
                unsigned length=0,back=0;
                for(const auto match:bucket(raw+j).recent){
                    const auto delta=used+(j-head)-match.start;
                    if(!match.size || delta>1023)break; // Older literals are even farther away.
                    if(match.size<=length)continue;
                    const auto stopAt=std::min(longest,match.size);
                    unsigned bytes=0;
                    while(bytes<stopAt && raw[j+bytes]==links[match.start+bytes])++bytes;
                    if(bytes<=length)continue;
                    for(unsigned k=next[j];k<=j+bytes;k=next[k]){
                        if(k-j>length){length=k-j;back=delta;}
                        if(k-j==bytes)break;
                    }
                    if(length==longest)break;
                }
                if(length<4){j=next[j];continue;}
                literal(head,j);
                links[used++]=static_cast<unsigned char>(223+4*(length-4)+(back>>8));
                links[used++]=static_cast<unsigned char>(back);
                head=j+=length;
            }
            literal(head,size);
        }
        row[0]=start|((used-start<size)?packed:0);
        row[2]|=(used-start)<<24;
    }
    sitesAndLinks[3ull*sites]=used;
    const auto words=(used+3u)/4u;
    std::memset(links+used,0,4ull*words-used);

    // Store a terminal prefix per patch. Consecutive columns inside a
    // patch are contiguous, but isolated sites can occur between patches.
    // Validation proves ordered, contiguous pairs and at least two
    // columns per patch. Each patch consumes 2N words and emits N+1.
    // The write cursor cannot overtake the next unread pair.
    unsigned out=columns;
    for(unsigned i=0;i<grid[9];i++){
        const unsigned k=grid[12]+12*i;
        unsigned j=columns+2*grid[k+10];
        grid[k+10]=out-columns;
        for(unsigned col=0;col<=grid[k+11];col++,j+=2)grid[out++]=grid[j];
        grid[out++]=grid[j-2]+grid[j-1];
    }
    // Only move the geometry tail. The CPU retains the original coefficient
    // offset for both upload and retries, even though the GPU gap has shrunk.
    const auto tail=grid[10]-table;
    std::memmove(grid.data()+out,grid.data()+table,sizeof(unsigned)*tail);
    grid[14]=out;
    grid[10]=out+tail;
    const auto stored=size_t(grid[10])+grid[15]+words;
    grid[2]=unsigned(stored);
    grid[11]=grid[2]|packed; // impossible in an unmodified GEHF0001 grid
    return stored;
}
