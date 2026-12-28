// Included by SceneDocumentResources.cpp. GEHF0001 is a little-endian,
// content-addressed companion. No file pointer reaches a shader before this
// pass has checked the full graph against the active GELM triangle domain.
#include "HighFidelityLighting.h"
#include "../Project/SceneResourceInventory.h"
#include "StaticLightingDevice.h"
#include <bit>
#include <fstream>
#include <cstring>
#include "SurfaceCutIndex.inl"

namespace GEngine
{
    namespace SurfaceFile
    {
        using Words = std::span<const unsigned>;
        using Digest = std::array<unsigned char,32>;
        static_assert(sizeof(unsigned)==4 && std::endian::native==std::endian::little);

        std::string Hex(const Digest& digest) {
            std::string result;
            for(auto b:digest)result+=std::format("{:02x}",b);
            return result;
        }

        bool Finite(unsigned word) {
            return std::isfinite(std::bit_cast<float>(word));
        }
        bool FinitePair(unsigned word) {
            return (word&0x7c00u)!=0x7c00u && (word&0x7c000000u)!=0x7c000000u;
        }
#include "MixedSurface.inl"
#include "EmissiveSurface.inl"
#include "IncidentLists.inl"
        bool ValidCoefficients(Words data,unsigned stride,bool opponent=false) {
            if(opponent){
                if(stride!=6 || data.size()%6)return false;
                // Three nonnegative finite half DC values. The upper half
                // of word 1 is a pair of exponent codes, never a float.
                for(size_t i=0;i<data.size();i+=6){
                    if(!FinitePair(data[i]) || (data[i]&0x80008000u) ||
                       (data[i+1]&0xffffu)>=0x7c00u)return false;
                    for(size_t k=i+2;k<i+6;k++){
                        for(unsigned shift:{0u,16u}){
                            const unsigned q=data[k]>>shift;
                            if((q&255u)==128u || (q&0xf00u)==0x800u || (q&0xf000u)==0x8000u)return false;
                        }
                    }
                }
                return true;
            }
            if(stride==14 || stride==6)return std::ranges::all_of(data,FinitePair);
            if(stride!=10 || data.size()%10)return false;
            // RGB DC and nonnegative scale, then eight signed RGB10 vectors.
            for(size_t i=0;i<data.size();i+=10){
                if(!FinitePair(data[i]) || !FinitePair(data[i+1]) || (data[i+1]>>31))return false;
                for(size_t j=i+2;j<i+10;j++){
                    if(data[j]>>30)return false;
                    for(int shift=0;shift<30;shift+=10)if(((data[j]>>shift)&1023u)==512u)return false;
                }
            }
            return true;
        }

        // One bit per triangle side. Pointers occupy exactly the range
        // between the masks and the first oriented panel.
        bool ValidGrid(Words b) {
            const size_t total=b.size();
            if(total<16 || b[0]!=0x32564c53u || (b[1]!=2 && b[1]!=3) || b[2]!=total || b[15]!=1 ||
               !b[3] || !b[5] || !b[7] || !b[8] || !b[13] || !b[14] ||
               (b[1]==3 ? b[6]!=6 : b[6]!=14 && b[6]!=10))return false;
            const size_t count=b[7], faces=b[8], panels=b[14];
            const size_t blocks=(size_t(b[3])+15)/16;
            size_t ptr=16+2*blocks;
            const size_t begin=ptr+b[13];
            if(begin+16*panels!=b[9] || b[9]+2*count!=b[10] || b[10]+count*b[6]!=b[11] ||
               b[11]>=b[12] || b[12]>=total)return false;
            const bool compact=b[1]==3;
            const size_t patterns=compact?b[b[11]]:0;
            const size_t firstFace=b[11]+(compact?patterns+1:0);
            const size_t after=firstFace+faces*(compact?1:2);
            if(patterns>8192 || after>b[12] || (!compact && after!=b[12]))return false;
            for(size_t i=0;i<blocks;i++){
                if(ptr!=b[17+2*i])return false;
                ptr+=std::popcount(b[16+2*i]);
            }
            if(ptr!=begin || ((b[3]&15u) && b[14+2*blocks]>>(2*(b[3]&15u))))return false;
            for(size_t i=16+2*blocks;i<begin;i++){
                if(compact && (b[i]&0x80000000u))continue; // Validated with the tree below.
                if(b[i]<begin || b[i]>=b[9] || (b[i]-begin)%16)return false;
            }
            for(size_t i=b[9];i<b[10];i++)if(!Finite(b[i]))return false;
            if(!ValidCoefficients(b.subspan(b[10],b[11]-b[10]),b[6],compact))return false;
            size_t at=b[12], face=firstFace, explicitFace=after;
            for(size_t j=begin;j<b[9];j+=16){
                for(size_t k=0;k<9;k++)if(!Finite(b[j+k]))return false;
                size_t nx=b[j+9], ny=b[j+10], v=b[j+13], n=b[j+15];
                const auto rate=std::bit_cast<float>(b[j+11]);
                if(!nx || !ny || !Finite(b[j+11]) || rate<=0 || rate>=128 || b[j+12]!=at ||
                   at>=total || nx>(total-at-1)/ny || n>65535 || b[j+14]!=face ||
                   face+(compact?n:2*n)>after ||
                   (j==begin && v) || v>=count)return false;
                const size_t upper=j+16<b[9]?b[j+29]:count;
                if(upper<=v || upper-v>65535 || upper>count)return false;
                for(size_t k=0;k<n;k++){
                    size_t offset=face;
                    if(compact){
                        const unsigned code=b[face++];
                        if((code>>29)<6){
                            const unsigned pair=(code>>16)&8191u;
                            if(pair>=patterns)return false;
                            const unsigned edges=b[b[11]+1+pair];
                            const int x=code&65535u;
                            const auto inside=[&](int id){return id>=0 && size_t(id)<upper-v;};
                            const auto delta=[](unsigned u){return int((u&65535u)^32768u)-32768;};
                            if(!inside(x) || !inside(x+delta(edges)) || !inside(x+delta(edges>>16)))return false;
                            continue;
                        }
                        if((code>>29)!=6 || explicitFace+2>b[12] ||
                           (code&0x1fffffffu)!=(explicitFace-after)/2)return false;
                        offset=explicitFace;
                        explicitFace+=2;
                    }else face+=2;
                    const unsigned a=b[offset], c=b[offset+1];
                    if((a&65535u)>=upper-v || (a>>16)>=upper-v ||
                       (c&65535u)>=upper-v || (c>>16)>5)return false;
                }
                const size_t entries=at+nx*ny+1;
                if(b[at]!=entries)return false;
                for(size_t k=at+1;k<entries;k++)if(b[k]<b[k-1])return false;
                at=b[entries-1];
                if(at>total)return false;
                for(size_t k=entries;k<at;k++)if(!(b[k]>>16) || (b[k]&65535u)>=n)return false;
            }
            return at==total && face==after && explicitFace==b[12];
        }

        // Transpose a bin's 4x4 coverage bits into 16 contiguous columns.
        // The same n words hold 16*n bits followed by n 16-bit face IDs.
        // A column can straddle words. An odd n shares its last word with
        // ID zero. Ascending set bits preserve the authored tie breaker.
        void PackBins(std::span<unsigned> grid,std::stop_token stop) {
            // ValidGrid proves the bins are disjoint and ordered. Each
            // transpose needs only its own source until it is complete.
            std::vector<unsigned> dst;
            const size_t first=grid[9]-size_t(16)*grid[14];
            for(size_t j=first;j<grid[9];j+=16){
                if(stop.stop_requested())return;
                const size_t at=grid[j+12],end=at+size_t(grid[j+9])*grid[j+10];
                for(size_t bin=at;bin<end;++bin){
                    const size_t begin=grid[bin],n=grid[bin+1]-begin;
                    if(!n)continue;
                    dst.assign(n,0u);
                    for(size_t k=0;k<n;++k){
                        const auto entry=grid[begin+k];
                        dst[(n+k)/2]|=(entry&65535u)<<(16*((n+k)%2));
                        for(unsigned bits=entry>>16;bits;bits&=bits-1){
                            const size_t bit=n*std::countr_zero(bits)+k;
                            dst[bit/32]|=1u<<(bit%32);
                        }
                    }
                    std::copy_n(dst.data(),n,grid.data()+begin);
                }
            }
        }

        // Version 3 folds disjoint roots into the same mask as the
        // panels. Branches use canonical pre-order, an exact table of
        // plane directions, and one shared child payload per split.
        bool ValidPackedRegions(Words b,Words r) {
            if(r.size()<18 || r[0]!=0x31505342u || r[1]!=r.size() ||
               r[6]!=6 || r[7]!=b.size() || r[8]!=16 || (r[11]!=3 && r[11]!=4) ||
               r[r.size()-1]!=r[0] || r[r.size()-2]!=b.size())return false;
            const size_t normals=r[2], roots=r[3], nodes=r[4], count=r[5];
            // Layout 4 adds a second, complete tree on a subset of signed
            // receivers. A panel/region miss may not cross a solid to reach
            // the triangle-wide GELM sample. The original forest is unchanged.
            const bool contact=r[11]==4;
            const size_t blocks=(size_t(b[3])+15)/16;
            const size_t directory=16+3*normals+3*nodes;
            const size_t extra=contact ? 2*blocks+r[12] : 0;
            if(normals>=0x08000000u || !roots || roots>=b[13] || nodes>=0x40000000u ||
               !count || count>=0x40000000u || r[9]!=16+3*normals ||
               r[10]!=directory+extra || r[10]+6*count+2!=r.size())return false;
            if(contact){
                if(b[4]!=3*blocks || !r[12] || r[12]>2*size_t(b[3]) ||
                   r[13]!=directory || r[14]>nodes || r[15]>=count)return false;
            }else for(size_t i=12;i<16;i++)if(r[i])return false;
            for(size_t i=16;i<r[9];i++)if(!Finite(r[i]))return false;
            size_t next=0,site=0,used=0;
            bool covering=false;
            auto walk=[&](auto&& self,unsigned kind,unsigned id,unsigned depth)->bool {
                if(depth>30)return false;
                if(!kind)return true;
                if(kind==1)return id==site++ && site<=count;
                if(kind!=2 || id!=next || next>=nodes)return false;
                const size_t start=r[9]+3*next++;
                const unsigned flags=r[start], value=r[start+2];
                const unsigned left=flags&3u,right=(flags>>2)&3u;
                if(covering && ((flags&16u) || !left || !right))return false;
                if((flags>>5)>=normals || !Finite(r[start+1]) || (!left && !right) ||
                   ((left==0 || right==0) && (left==2 || right==2) && value))return false;
                // The first branch is the next node. Two adjacent leaves
                // have consecutive IDs. An omitted half stays unsupported.
                if(!self(self,left,left==1?value:id+1,depth+1))return false;
                const auto second=right==1?value+(left==1):(left==2?value:id+1);
                return self(self,right,second,depth+1);
            };
            const size_t begin=16+2*((size_t(b[3])+15)/16);
            for(size_t i=begin;i<begin+b[13];i++){
                if(!(b[i]&0x80000000u))continue;
                if(!walk(walk,(b[i]&0x40000000u)?1u:2u,b[i]&0x3fffffffu,0))return false;
                ++used;
            }
            if(contact){
                if(next!=r[14] || site!=r[15])return false;
                covering=true;
                size_t first=directory+2*blocks, ptr=first;
                for(size_t i=0;i<blocks;i++){
                    const unsigned mask=r[directory+2*i];
                    const size_t left=size_t(b[3])-16*i;
                    if((left<16 && (mask>>(2*left))) || r[directory+2*i+1]!=ptr)return false;
                    ptr+=std::popcount(mask);
                }
                if(ptr!=r[10])return false;
                for(size_t i=first;i<ptr;i++){
                    if(!(r[i]&0x80000000u) ||
                       !walk(walk,(r[i]&0x40000000u)?1u:2u,r[i]&0x3fffffffu,0))return false;
                }
            }
            return used==roots && next==nodes && site==count &&
                   ValidCoefficients(r.subspan(r[10],6*count),6,true);
        }

        // A disjoint residual has no panel on the same side. Canonical
        // pre-order traversal rules out cycles, sharing and unreachable data.
        bool ValidRegions(Words b,Words r) {
            if(b[1]==3)return ValidPackedRegions(b,r);
            const size_t length=r.size(), offset=b.size();
            if(length<18)return false;
            const size_t count=r[5], nodes=r[4], blocks=r[2], roots=r[3];
            if(r[0]!=0x31505342u || r[1]!=length || !count || count>=0x40000000u ||
               nodes>=0x40000000u || !roots || roots>2*size_t(b[3]) || blocks!=(size_t(b[3])+15)/16 ||
               r[6]!=(b[6]==10?10u:6u) || r[7]!=offset || r[8]!=16+2*blocks ||
               r[9]!=size_t(r[8])+roots || r[10]!=r[9]+6*nodes || r[10]+count*r[6]+2!=length ||
               r[length-1]!=r[0] || r[length-2]!=offset)return false;
            if(r[11])return false;
            for(size_t j=12;j<16;j++)if(r[j])return false;
            size_t ptr=r[8];
            for(size_t j=16;j<r[8];j+=2){
                if((r[j]&b[j]) || ptr!=r[j+1])return false;
                ptr+=std::popcount(r[j]);
            }
            if(ptr!=r[9] || ((b[3]&15u) && r[r[8]-2]>>(2*(b[3]&15u))))return false;
            size_t next=0,site=0;
            auto walk=[&](auto&& self,unsigned id,unsigned depth)->bool {
                if(depth>=31)return false;
                if(!id)return true;
                if(id&0x80000000u)return (id&0x7fffffffu)==site++ && site<=count;
                if((id&0x3fffffffu)!=next+1 || next>=nodes)return false;
                const unsigned* p=r.data()+r[9]+6*next++;
                for(size_t i=0;i<4;i++)if(!Finite(p[i]))return false;
                return self(self,p[4],depth+1) && self(self,p[5],depth+1);
            };
            for(size_t j=r[8];j<r[9];j++)if(!r[j] || !walk(walk,r[j],0))return false;
            return site==count && next==nodes && ValidCoefficients(r.subspan(r[10],count*r[6]),r[6]);
        }

        // Each side owns its finite list of segment cuts and directional
        // samples. A sample can contribute only on its own side of every cut.
        bool ValidMasks(Words m,size_t triangles) {
            if(m.size()<8 || m[1]!=2*triangles || !triangles)return false;
            // SLM2 also permits a 64-direction distance certificate per
            // site. The descriptor and all legacy SLM1 addresses are stable.
            constexpr unsigned radial=0x80000000u;
            const bool extended=m[0]==0x324d4c53u;
            if(!extended && m[0]!=0x314d4c53u)return false;
            bool hasRadial=false;
            const size_t faces=8, segments=m[2], count=m[3];
            const size_t edges=faces+19ull*m[1], taps=edges+4*segments;
            if(!count || !Finite(m[4]) || std::bit_cast<float>(m[4])<=0 ||
               m[5]!=faces || m[6]!=edges || m[7]!=taps || taps+16*count!=m.size())return false;
            std::vector<std::pair<unsigned,unsigned>> cuts,sites;
            for(size_t p=faces;p<edges;p+=19){
                for(size_t j=0;j<15;j++)if(!Finite(m[p+j]))return false;
                const size_t first=m[p+15], site=m[p+17];
                const auto code=m[p+16],length=code&~radial;
                if(first+length>segments || site+m[p+18]>count)return false;
                if(code&radial){
                    if(!extended || !length || length!=4ull*m[p+18])return false;
                    hasRadial=true;
                }
                if(length)cuts.emplace_back(m[p+15],code);
                if(m[p+18])sites.emplace_back(m[p+17],m[p+18]);
            }
            // File order follows the original draw directory. Ranges
            // must still partition each store without gaps or overlap.
            const auto partitions=[](auto& ranges,size_t end) {
                std::ranges::sort(ranges);
                size_t next=0;
                for(auto [start,n]:ranges){
                    if(start!=next)return false;
                    next+=n&0x7fffffffu;
                }
                return next==end;
            };
            if(hasRadial!=extended || !partitions(cuts,segments) || !partitions(sites,count))return false;
            // Validate float segments only after proving non-overlap. Every
            // byte in a distance record encodes a radius in [0, maximum].
            for(auto [start,code]:cuts)if(!(code&radial)){
                const size_t p=edges+4ull*start;
                for(auto word:m.subspan(p,4ull*code))if(!Finite(word))return false;
            }
            for(size_t p=taps;p<m.size();p+=16){
                if(!Finite(m[p]) || !Finite(m[p+1]))return false;
                for(size_t i=p+2;i<p+16;i++)if(!FinitePair(m[i]))return false;
            }
            return true;
        }
    }

    HighFidelityLighting::Store::~Store() {
        if(buffer)glDeleteBuffers(1,&buffer);
        // Reservation drains the context before releasing the live count.
    }

    namespace SurfaceFile
    {
        // Preserve a private, authenticated address range through preparation.
        // Only whole pages strictly inside unused or verified slices can be
        // returned. Neighbouring stores may share either boundary page.
        struct ReleaseImage {
            void operator()(unsigned* p) const noexcept { VirtualFree(p,0,MEM_RELEASE); }
        };
        using Image = std::unique_ptr<unsigned[],ReleaseImage>;
        size_t DiscardPages(Words slice) noexcept {
            static const size_t page=[] {
                SYSTEM_INFO info{};
                GetSystemInfo(&info);
                return size_t(info.dwPageSize);
            }();
            const auto start=reinterpret_cast<uintptr_t>(slice.data());
            const auto first=(start+page-1)/page*page;
            const auto end=(start+slice.size_bytes())/page*page;
            if(first>=end || !VirtualFree(reinterpret_cast<void*>(first),end-first,MEM_DECOMMIT))return 0;
            return end-first;
        }

        // One transfer page, including across yields. No mapping, pixel-store
        // binding or borrowed GL state survives a return to the event loop.
        struct PageUpload {
            GpuMemoryCharge charge;
            unsigned buffer{};
            size_t offset{};
            GLsync pending{};
            std::vector<unsigned> verify;
            ~PageUpload() {
                if(pending)glDeleteSync(pending);
                if(buffer) {
                    glDeleteBuffers(1,&buffer);
                    glFinish();
                }
            }

            bool Start(HighFidelityLighting::Store& store,size_t n) {
                const auto page=StaticLighting::SurfacePage(n);
                const auto room=GpuMemoryCharge::Forecast(n);
                if(!n || !room.sampled || n+2*page>room.available ||
                   !store.reservation.Acquire(n,StaticLighting::Device(),StaticLighting::Drain,true) ||
                   !store.charge.Resize(GpuMemoryKind::Environment,n) ||
                   !charge.Resize(GpuMemoryKind::Transfer,page))return false;
                const auto c=StaticLighting::Device();
                if(!c.pressureKnown || !c.dedicated || c.managed>c.dedicated || c.growth<page ||
                   c.dedicated-c.managed<c.Headroom()+page || c.available<c.Headroom()+n+2*page ||
                   glGetError()!=GL_NO_ERROR)return false;
                verify.resize(page/sizeof(unsigned));
                auto create=[](unsigned& handle,size_t size,GLbitfield flags){
                    glCreateBuffers(1,&handle);
                    if(!handle)return false;
                    glNamedBufferStorage(handle,GLsizeiptr(size),nullptr,flags);
                    GLint64 actual=0;
                    glGetNamedBufferParameteri64v(handle,GL_BUFFER_SIZE,&actual);
                    return actual==GLint64(size) && glGetError()==GL_NO_ERROR;
                };
                return create(store.buffer,n,0) && create(buffer,page,GL_DYNAMIC_STORAGE_BIT);
            }

            bool Copy(unsigned destination,Words data,Words tail,size_t dedicated,bool incremental,
                      size_t* discard) {
                // Geometry can straddle the coefficients in the private CPU image.
                // Never let a page cross from the first slice into the second.
                const auto first=offset/sizeof(unsigned);
                const auto source=first<data.size() ? data.subspan(first) : tail.subspan(first-data.size());
                const auto bytes=sizeof(unsigned)*std::min(verify.size(),source.size());
                const auto now=StaticLighting::Device();
                if(!bytes || !now.pressureKnown || now.dedicated!=dedicated || now.managed>now.dedicated ||
                   now.growth<charge.Bytes() ||
                   std::min(now.available,now.dedicated-now.managed)<now.Headroom()+charge.Bytes())return false;
                if(!pending){
                    OpeningTrace::Scope timer{"surface-copy",unsigned(first)};
                    glNamedBufferSubData(buffer,0,GLsizeiptr(bytes),source.data());
                    glCopyNamedBufferSubData(buffer,destination,0,GLintptr(offset),GLsizeiptr(bytes));
                    // Verify from the actual destination, even for synchronous
                    // callers. Never request a client read of a full-sized SSBO.
                    glClearNamedBufferSubData(buffer,GL_R32UI,0,GLsizeiptr(bytes),GL_RED_INTEGER,GL_UNSIGNED_INT,nullptr);
                    glCopyNamedBufferSubData(destination,buffer,GLintptr(offset),0,GLsizeiptr(bytes));
                    if(incremental){
                        pending=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
                        glFlush();
                        if(!pending || glGetError()!=GL_NO_ERROR)return false;
                    }
                }
                if(pending){
                    const auto status=glClientWaitSync(pending,0,0);
                    if(status==GL_TIMEOUT_EXPIRED)return true;
                    if(status!=GL_ALREADY_SIGNALED && status!=GL_CONDITION_SATISFIED)return false;
                    glDeleteSync(pending);
                    pending=nullptr;
                }
                // Only advance after checking every byte, including a short
                // final page. A failed or pending page retains its source.
                OpeningTrace::Scope timer{"surface-verify",unsigned(first)};
                glGetNamedBufferSubData(buffer,0,GLsizeiptr(bytes),verify.data());
                if(glGetError()!=GL_NO_ERROR || std::memcmp(verify.data(),source.data(),bytes))return false;
                if(discard)*discard+=DiscardPages(source.first(bytes/sizeof(unsigned)));
                offset+=bytes;
                return true;
            }
        };
    }

    Project::Result<std::string> HighFidelityLighting::Pin(const std::filesystem::path& path) {
        // Discover the claimed digest on explicit selection only. Load()
        // verifies it over the header, base identity and all data together.
        std::ifstream file(path,std::ios::binary|std::ios::ate);
        SurfaceFile::Digest digest{};
        if(!file || file.tellg()<88 || !file.seekg(-32,std::ios::end) ||
           !file.read(reinterpret_cast<char*>(digest.data()),digest.size()))
            return std::unexpected(Project::Error{Project::ErrorCode::Io,path,
                "High Fidelity needs the matching .gehf file beside the baked lightmap."});
        return SurfaceFile::Hex(digest);
    }

    namespace SurfaceFile
    {
        LightmapLayout Layout(bool sparse,bool regions,bool opponent,bool panelsOnly,bool emissive) {
            if(emissive)return panelsOnly ? LightmapLayout::EmissiveSurface : LightmapLayout::EmissiveSurfaceReflections;
            if(sparse)return panelsOnly ? LightmapLayout::SurfaceSparsePanels : LightmapLayout::SurfaceSparse;
            if(opponent)return panelsOnly ? LightmapLayout::SurfaceOpponentPanels : LightmapLayout::SurfaceOpponent;
            return regions && !panelsOnly ? LightmapLayout::SurfaceRegions : LightmapLayout::SurfaceSpatial;
        }
    }

    Project::Result<LightmapLayout> HighFidelityLighting::Preview(const std::filesystem::path& path,bool panelsOnly)
    {
        const auto surface=Project::PreviewSurface(path,panelsOnly);
        if(!surface)return std::unexpected(surface.error());
        return SurfaceFile::Layout(surface->sparse,surface->regions,surface->opponent,panelsOnly,surface->emissive);
    }

    struct HighFidelityLighting::Prepared {
        DirectionalLightmap::Input companion;
        SurfaceFile::Digest baseDigest{}, pin{};
        LightmapLayout layout{};
        bool panelsOnly{}, reuse{}, diagnostic{};
        unsigned measured{}, sites{};
        size_t fileBytes{}, selected{}, gridOffset{}, gridWords{}, coefficientOffset{}, uploadGridWords{};
        size_t DeviceBytes() const {return selected-4*gridWords+4*uploadGridWords;}
        std::vector<Side> sides;
        std::vector<DirectionalLightmap::Draw> overlays;
        std::vector<std::uint64_t> proxyOwners;
        std::vector<EntityRenderId> proxies;
        SurfaceFile::Image words;
        size_t discarded{};
    };

    Project::Result<std::shared_ptr<HighFidelityLighting::Prepared>> HighFidelityLighting::Prepare(
        const std::filesystem::path& path,std::string_view pin,std::string_view basePin,
        const DirectionalLightmap& map,bool panelsOnly,const HighFidelityLighting* shared,std::stop_token stop,
        bool preferCompact,std::atomic_bool* stagingReserved)
    try {
        using namespace SurfaceFile;
        using Project::ErrorCode;
        const auto fail=[&](ErrorCode code,const char* reason) {
            return std::unexpected(Project::Error{code,path,reason});
        };
        const auto invalid=fail(ErrorCode::InvalidDocument,"The surface bake is incomplete or incompatible. Restore the matching .gehf file.");
        const auto cancelled=fail(ErrorCode::Conflict,"Lighting change cancelled.");
        std::ifstream file(path,std::ios::binary|std::ios::ate);
        const std::streamoff length=file.tellg();
        if(!file || length<88 || length>UINT32_MAX || length%4)return invalid;
        // Check size before staging. The fixed descriptor and draw records
        // are never counted as graphics memory.
        std::array<unsigned,14> header{};
        file.seekg(0);
        if(!file.read(reinterpret_cast<char*>(header.data()),sizeof(header)) ||
           std::memcmp(header.data(),map.mixedSurface?"GEHF0002":"GEHF0001",8) ||
           (map.mixedSurface && panelsOnly))return invalid;
        Digest base{};
        std::memcpy(base.data(),header.data()+2,base.size());
        const size_t gridWords=header[10], regionWords=header[11], maskWords=header[12], rows=header[13];
        const size_t payload=4*(gridWords+regionWords+maskWords);
        if(Hex(base)!=basePin || gridWords<16 || rows>65535 || bool(rows)!=bool(maskWords) ||
           (map.spatial?maskWords!=0:!maskWords || regionWords!=0) ||
           88+60*rows+payload!=size_t(length))return invalid;
        const size_t selected=panelsOnly ? 4*gridWords : payload;
        MEMORYSTATUSEX memory{sizeof(MEMORYSTATUSEX)};
        if(!GlobalMemoryStatusEx(&memory) || 2*size_t(length)>std::min(memory.ullAvailPhys,memory.ullAvailPageFile))
            return fail(ErrorCode::Limit,"Insufficient free memory to verify the High Fidelity bake.");
        if(stop.stop_requested())return cancelled;
        // Authenticate the entire private image, including any payload the
        // selected tier will omit. A chunk boundary is also a cancellation
        // point. Nothing in this buffer is used unless all reads succeed.
        Image storage(static_cast<unsigned*>(VirtualAlloc(nullptr,size_t(length),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE)));
        if(!storage)return fail(ErrorCode::Limit,"Cannot allocate the private High Fidelity image.");
        // The opening owner may now start independent asset jobs. This signal
        // gives no access to the image or any of the worker's outputs.
        if(stagingReserved)stagingReserved->store(true,std::memory_order_release);
        std::span<unsigned> bytes(storage.get(),size_t(length)/4);
        struct Hash {
            BCRYPT_HASH_HANDLE handle{};
            ~Hash(){if(handle)BCryptDestroyHash(handle);}
        } fileHash,bodyHash;
        if(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE,&fileHash.handle,nullptr,0,nullptr,0,0)<0)return invalid;
        auto* data=reinterpret_cast<unsigned char*>(storage.get());
        const auto body=size_t(length)-32;
        file.seekg(0);
        for(size_t at=0;at<body;){
            if(stop.stop_requested())return cancelled;
            const auto n=std::min<size_t>(8u<<20,body-at);
            if(!file.read(reinterpret_cast<char*>(data+at),n) ||
               BCryptHashData(fileHash.handle,data+at,ULONG(n),0)<0)return invalid;
            at+=n;
        }
        if(!file.read(reinterpret_cast<char*>(data+body),32) || file.peek()!=EOF ||
           !std::equal(header.begin(),header.end(),bytes.begin()) ||
           BCryptDuplicateHash(fileHash.handle,&bodyHash.handle,nullptr,0,0)<0)return invalid;
        // The embedded pin covers the body. The companion identity covers
        // that same body followed by the verified 32-byte trailer.
        Digest digest{};
        if(BCryptFinishHash(bodyHash.handle,digest.data(),32,0)<0 ||
           std::memcmp(digest.data(),data+body,32) || Hex(digest)!=pin)
            return fail(ErrorCode::Conflict,"The High Fidelity bake changed or is damaged. Restore the matching file.");
        auto candidate=std::make_shared<Prepared>();
        candidate->fileBytes=size_t(length);
        candidate->baseDigest=base;
        candidate->companion.path=path;
        if(BCryptHashData(fileHash.handle,data+body,32,0)<0 ||
           BCryptFinishHash(fileHash.handle,candidate->companion.digest.data(),32,0)<0)return invalid;
        if(stop.stop_requested())return cancelled;
        auto& sides=candidate->sides;
        size_t triangles=0;
        for(size_t i=0;i<rows;i++){
            const auto* row=bytes.data()+14+15*i;
            auto& entry=sides.emplace_back();
            std::memcpy(&entry.owner,row,8);
            entry.node=row[2];entry.mesh=row[3];entry.primitive=row[4];
            entry.opaque=(row[5]&0x80000000u)!=0;
            entry.first=row[5]&0x7fffffffu;entry.triangles=row[6];
            std::memcpy(entry.geometry.data(),row+7,32);
            if(!entry.owner || !entry.triangles || entry.first!=triangles ||
               entry.triangles>=MaskAddress-triangles)return invalid;
            triangles+=entry.triangles;
        }
        const Words grid(bytes.data()+14+15*rows,gridWords);
        std::span<unsigned> detail(bytes.data()+14+15*rows+gridWords,regionWords+maskWords);
        if(map.draws.empty())return invalid;
        const auto& last=map.draws.back();
        if(grid[3]!=size_t(last.first)+last.triangles || grid[4]!=map.chartOffset ||
           grid[5]!=map.draws.size())return invalid;
        const bool emissive=grid[1]==4 || map.mixedSurface;
        if(emissive){
            if(rows || !regionWords || !ValidEmissiveSurface(grid,detail,map,stop))
                return stop.stop_requested()?cancelled:invalid;
        }else if(!ValidGrid(grid) || (!regionWords && grid[6]!=14) ||
                 (regionWords && !ValidRegions(grid,detail)) ||
                 (maskWords && !ValidMasks(detail,triangles)))return invalid;
        // Both tiers verify the complete graph before omitting any payload.
        if(stop.stop_requested())return cancelled;
        candidate->panelsOnly=panelsOnly;
        candidate->layout=Layout(rows!=0,regionWords!=0,grid[1]==3,panelsOnly,emissive);
        if(map.mixedSurface){
            candidate->layout=LightmapLayout::MixedSurface;
            candidate->diagnostic=grid[15]==2;
            candidate->measured=detail[11];candidate->sites=grid[7];
            for(size_t i=0;i<detail[8];++i){
                const auto* r=detail.data()+detail[12]+12*i;
                // One slot per skin. Keep the zero (visible-only) slot so a
                // mirror hit can identify its exact analytic counterpart.
                candidate->proxyOwners.push_back(r[4] | (std::uint64_t(r[5])<<32));
            }
            for(size_t i=0;i<detail[9];++i){
                const auto* r=detail.data()+detail[12]+12*detail[8]+16*i;
                auto& row=candidate->overlays.emplace_back();
                std::memcpy(&row.owner,r,8);
                row.node=r[2];row.mesh=r[3];row.primitive=r[4];row.first=r[5];row.triangles=r[6];
                std::memcpy(row.geometry.data(),r+8,32);
            }
        }
        candidate->pin=digest;
        candidate->selected=selected;
        candidate->gridOffset=14+15*rows;
        candidate->gridWords=gridWords;
        candidate->coefficientOffset=grid[10];
        candidate->reuse=shared && shared->companion.digest==candidate->companion.digest;
        if(!panelsOnly && maskWords)CutIndex{}.Prepare(detail);
        if(stop.stop_requested())return cancelled;
        candidate->uploadGridWords=gridWords;
        if(candidate->reuse){
            const auto& source=*shared->grid;
            candidate->uploadGridWords=(source.geometry.charge.Bytes()+source.coefficients.charge.Bytes())/4;
            candidate->discarded+=DiscardPages(grid);
        }else if(emissive){
            // ValidEmissiveSurface proves that the coefficients end at the
            // end of the grid. Geometry already occupies a contiguous prefix.
            if(preferCompact && !map.mixedSurface){
                candidate->uploadGridWords=PackIncidentLists(bytes.subspan(candidate->gridOffset,gridWords),stop);
                if(stop.stop_requested())return cancelled;
                if(!candidate->uploadGridWords || candidate->uploadGridWords>gridWords)return invalid;
                // The packed geometry prefix and coefficient suffix shrink
                // independently. Keep their original CPU starts for rollback.
                const size_t geometry=grid[10], offset=candidate->coefficientOffset;
                if(geometry>offset || geometry>candidate->uploadGridWords ||
                   candidate->uploadGridWords-geometry>gridWords-offset)return invalid;
                candidate->discarded+=DiscardPages(grid.subspan(geometry,offset-geometry));
                candidate->discarded+=DiscardPages(grid.subspan(offset+candidate->uploadGridWords-geometry));
            }
        }else{
            // Geometry addresses span the original grid. The shader removes
            // the coefficient gap from post-coefficient addresses only.
            PackBins(bytes.subspan(candidate->gridOffset,gridWords),stop);
            if(stop.stop_requested())return cancelled;
        }
        if(panelsOnly)candidate->discarded+=DiscardPages(detail);
        candidate->words=std::move(storage);
        return candidate;
    } catch(const std::exception& e) {
        return std::unexpected(Project::Error{Project::ErrorCode::InvalidDocument,path,e.what()});
    }

    struct HighFidelityLighting::Upload {
        struct Job {
            Store* store{};
            SurfaceFile::Words data{},tail{};
            size_t Bytes() const {return data.size_bytes()+tail.size_bytes();}
        };
        std::shared_ptr<Prepared> package;
        std::shared_ptr<HighFidelityLighting> candidate;
        std::array<Job,3> jobs{};
        std::optional<SurfaceFile::PageUpload> page;
        StaticLighting::Capacity initial;
        size_t live{},total{},peak{},current{},acquired{};
        unsigned pageSteps{};

        static Project::Result<std::unique_ptr<Upload>> Begin(
            const std::filesystem::path& path,std::string_view pin,std::string_view basePin,
            std::shared_ptr<const DirectionalLightmap> map,bool panelsOnly,
            const std::shared_ptr<const HighFidelityLighting>& previous,
            std::shared_ptr<Prepared> prepared,bool preferCompact);
        Project::Result<bool> Advance(bool incremental);
    };

    Project::Result<std::unique_ptr<HighFidelityLighting::Upload>> HighFidelityLighting::Upload::Begin(
        const std::filesystem::path& path,std::string_view pin,std::string_view basePin,
        std::shared_ptr<const DirectionalLightmap> map,bool panelsOnly,
        const std::shared_ptr<const HighFidelityLighting>& previous,
        std::shared_ptr<Prepared> prepared,bool preferCompact)
    try {
        using namespace SurfaceFile;
        using Project::ErrorCode;
        const auto fail=[&](ErrorCode code,const char* reason) {
            return std::unexpected(Project::Error{code,path,reason});
        };
        const auto pressure=fail(ErrorCode::Limit,"Insufficient GPU space for High Fidelity and the current scene. Close unused views or GPU applications.");
        const auto invalid=fail(ErrorCode::InvalidDocument,"The High Fidelity bake is incomplete or incompatible. Restore the matching .gehf file.");
        if(!map || (!map->texture && !map->mixedSurface) || !map->buffer || !map->sparseIndex || map->hasCells ||
           map->draws.empty() || (!prepared && !map->inputsCurrent && !map->InputsMatch()))
            return fail(ErrorCode::Conflict,"High Fidelity requires a current compatible directional lightmap.");
        const auto* shared=previous && previous->base==map && previous->grid ? previous.get() : nullptr;
        if(!prepared){
            OpeningTrace::Scope preparationTimer{"surface-prepare"};
            auto result=Prepare(path,pin,basePin,*map,panelsOnly,shared,{},preferCompact);
            if(!result)return std::unexpected(result.error());
            prepared=std::move(*result);
        }
        const size_t length=prepared->fileBytes;
        if(prepared->companion.path!=path || prepared->panelsOnly!=panelsOnly ||
           Hex(prepared->pin)!=pin || Hex(prepared->baseDigest)!=basePin ||
           (prepared->reuse && (!shared || prepared->companion.digest!=shared->companion.digest)))return invalid;
        const auto device=StaticLighting::Device();
        const auto live=StaticLighting::liveBytes.load();
        const auto forecast=GpuMemoryCharge::Forecast(size_t(length));
        if(!device.pressureKnown || !device.dedicated || device.managed<live ||
           device.managed>device.dedicated || !forecast.sampled)return pressure;
        // Even a shared transition must keep the currently published resources.
        if(!device.automatic && live>device.requested)
            return pressure;
        const auto selected=prepared->selected,gridWords=prepared->gridWords;
        const size_t total=prepared->DeviceBytes()-(prepared->reuse ? 4*prepared->uploadGridWords : 0);
        if(total>forecast.available || (!device.automatic && total>device.requested-live))return pressure;
        auto candidate=std::make_shared<HighFidelityLighting>();
        candidate->layout=prepared->layout;
        candidate->panelsOnly=panelsOnly;
        candidate->baseDigest=prepared->baseDigest;
        // A shared CPU package retains every upload slice for rollback.
        candidate->companion=prepared->companion;
        candidate->sides=prepared->sides;
        if(prepared->proxyOwners.size()!=prepared->proxies.size())return invalid;
        candidate->proxies=prepared->proxies;
        candidate->overlays=prepared->overlays;
        auto payload=Words(prepared->words.get(),length/4).subspan(prepared->gridOffset,selected/4);
        const auto grid=payload.first(gridWords);
        const auto detail=payload.subspan(gridWords);
        auto transfer=std::make_unique<Upload>();
        auto& jobs=transfer->jobs;
        jobs[0]={&candidate->detail,detail};
        if(prepared->reuse){
            const auto& sharedGrid=*previous->grid;
            if(sharedGrid.geometry.charge.Bytes()+sharedGrid.coefficients.charge.Bytes()!=
               4*prepared->uploadGridWords)return invalid;
            candidate->grid=previous->grid;
        }
        else {
            auto dataSet=std::make_shared<Grid>();
            jobs[1]={&dataSet->geometry,grid.first(grid[10]),grid[1]>=4?Words{}:grid.subspan(grid[11])};
            jobs[2]={&dataSet->coefficients,grid.subspan(prepared->coefficientOffset,
                                                        prepared->uploadGridWords-jobs[1].Bytes()/4)};
            candidate->grid=std::move(dataSet);
        }
        std::ranges::sort(jobs,[](const auto& a,const auto& b){return a.Bytes()>b.Bytes();});
        size_t peak=0,paid=0;
        for(const auto& job:jobs){
            const auto n=job.Bytes();
            if(!n)continue;
            peak=std::max(peak,paid+n+StaticLighting::SurfaceTransfer(n));
            paid+=n;
        }
        GLint64 block=0;
        GLint bindings=0,fragments=0;
        glGetInteger64v(GL_MAX_SHADER_STORAGE_BLOCK_SIZE,&block);
        glGetIntegerv(GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS,&bindings);
        glGetIntegerv(GL_MAX_FRAGMENT_SHADER_STORAGE_BLOCKS,&fragments);
        if(block<=0 || jobs.front().Bytes()>size_t(block) ||
           bindings<=int(Detail) || fragments<8 || glGetError()!=GL_NO_ERROR)
            return fail(ErrorCode::Limit,"This GPU cannot bind the High Fidelity lighting buffers.");
        const auto now=StaticLighting::Device();
        if(paid!=total || peak>forecast.available || peak>now.growth ||
           now.dedicated!=device.dedicated || now.managed>now.dedicated ||
           !now.pressureKnown || StaticLighting::liveBytes.load()!=live ||
           std::min(now.available,now.dedicated-now.managed)<now.Headroom()+peak)return pressure;
        candidate->base=std::move(map);
        transfer->candidate=std::move(candidate);
        transfer->package=std::move(prepared);
        transfer->initial=now;
        transfer->live=live;
        transfer->total=total;
        transfer->peak=peak;
        OpeningTrace::Mark("surface-host-discarded",unsigned(transfer->package->discarded));
        return transfer;
    } catch(const std::exception& e) {
        return std::unexpected(Project::Error{Project::ErrorCode::InvalidDocument,path,e.what()});
    }

    Project::Result<bool> HighFidelityLighting::Upload::Advance(bool incremental)
    try {
        using Clock=std::chrono::steady_clock;
        const auto deadline=Clock::now()+std::chrono::milliseconds(2);
        pageSteps=0;
        const auto pressure=[&] {
            return std::unexpected(Project::Error{Project::ErrorCode::Limit,package->companion.path,
                "Insufficient GPU space for High Fidelity and the current scene. Close unused views or GPU applications."});
        };
        if(StaticLighting::liveBytes.load()!=live+acquired)return pressure();
        while(current<jobs.size() && jobs[current].Bytes()){
            const auto& job=jobs[current];
            if(!page){
                OpeningTrace::Scope timer{"surface-allocate",unsigned(job.Bytes())};
                if(!page.emplace().Start(*job.store,job.Bytes()))return pressure();
                OpeningTrace::Mark("surface-store",unsigned(job.Bytes()));
                acquired+=job.Bytes();
                if(incremental && Clock::now()>=deadline)return false;
            }
            // Parked and shared packages must be replayable after a refusal.
            // Only a uniquely consumed image can relinquish verified pages.
            auto* discard=package.use_count()==1 ? &package->discarded : nullptr;
            ++pageSteps; // A pending fence also consumes a step in the shared opening slice.
            if(!page->Copy(job.store->buffer,job.data,job.tail,initial.dedicated,incremental,discard))return pressure();
            if(page->pending)return false;
            if(page->offset==job.Bytes()){
                page.reset();
                OpeningTrace::Mark("surface-host-discarded",unsigned(package->discarded));
                ++current;
            }
            // Bound both time and submitted pages. A driver allocation or a
            // single verification read is indivisible and can exceed the slice.
            if(incremental && (pageSteps>=4 || Clock::now()>=deadline))return false;
        }
        const auto final=StaticLighting::Device();
        if(acquired!=total || candidate->DeviceBytes()!=package->DeviceBytes() ||
           !final.pressureKnown || final.available<final.Headroom() || final.managed>final.dedicated ||
           final.dedicated-final.managed<final.Headroom() || final.dedicated!=initial.dedicated ||
           StaticLighting::liveBytes.load()!=live+total || glGetError()!=GL_NO_ERROR)return pressure();
        if(auto& logger=Log::GetCoreLogger())
            logger->info("{} verified {} GPU bytes in {} stores. Transfer peak {}. "
                         "Available {} before and {} after. Reserve {}. Total live lighting {}. Shared grid {}.",
                         package->diagnostic?"Mixed diagnostic":package->panelsOnly?"Balanced":"High Fidelity",
                         package->DeviceBytes(),package->selected==4*package->gridWords?2:3,peak,
                         initial.available,final.available,final.Headroom(),live+total,package->reuse);
        return true;
    } catch(const std::exception& e) {
        return std::unexpected(Project::Error{Project::ErrorCode::InvalidDocument,package->companion.path,e.what()});
    }

    Project::Result<std::shared_ptr<const HighFidelityLighting>> HighFidelityLighting::Load(
        const std::filesystem::path& path,std::string_view pin,std::string_view basePin,
        std::shared_ptr<const DirectionalLightmap> map,bool panelsOnly,
        const std::shared_ptr<const HighFidelityLighting>& previous,
        std::shared_ptr<Prepared> prepared,bool preferCompact)
    {
        auto upload=Upload::Begin(path,pin,basePin,std::move(map),panelsOnly,previous,std::move(prepared),preferCompact);
        if(!upload)return std::unexpected(upload.error());
        auto complete=(*upload)->Advance(false);
        if(!complete)return std::unexpected(complete.error());
        if(!*complete)return std::unexpected(Project::Error{Project::ErrorCode::Limit,path,"Incomplete surface transfer."});
        return std::move((*upload)->candidate);
    }
}
