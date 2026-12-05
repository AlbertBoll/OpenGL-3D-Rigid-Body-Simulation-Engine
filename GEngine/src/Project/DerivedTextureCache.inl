// Included by the project texture importer, sharing its SHA-256 implementation.
namespace DerivedTexture
{
    namespace
    {
        using Digest=MaterialCache::Digest;
        constexpr uint32_t BlockBytes=512*1024;
        constexpr size_t ScratchBytes=4*1024*1024;
        constexpr uint64_t DiskLimit=6ull<<30, FreeReserve=2ull<<30;
        constexpr size_t EntryLimit=1024, PayloadLimit=128ull<<20;
        struct Header
        {
            uint32_t magic=0x31544447, version=1, width{}, height{}, channels{}, tail{};
            std::array<char,64> key{};
            std::array<char,16> revision{};
            Digest pixels{}, headerDigest{};
        };
        static_assert(sizeof(Header)==168);

        bool CheckHeader(const Header& h)
        {
            return CapturedDigest(std::as_bytes(std::span(&h,1)).first(offsetof(Header,headerDigest)))==h.headerDigest;
        }
        std::string Hex(const Digest& bytes)
        {
            static constexpr char alphabet[]="0123456789abcdef";
            std::string s;s.reserve(64);
            for(auto b:bytes){s+=alphabet[b>>4];s+=alphabet[b&15];}
            return s;
        }
        std::string HashKey(const std::string& text)
        {
            const auto h=CapturedDigest(std::as_bytes(std::span(text)));
            return h?Hex(*h):std::string{};
        }
        bool Ordinary(const fs::path& p)
        {
            const auto a=GetFileAttributesW(p.c_str());
            return a!=INVALID_FILE_ATTRIBUTES && !(a&FILE_ATTRIBUTE_REPARSE_POINT);
        }
        struct Codec {
            COMPRESSOR_HANDLE writer{};
            DECOMPRESSOR_HANDLE reader{};
            ~Codec(){if(writer)CloseCompressor(writer);if(reader)CloseDecompressor(reader);}
        };
        template<int Channels,bool Planar>
        void Shuffle(std::span<const std::byte> input,std::span<std::byte> output)
        {
            const size_t n=input.size()/Channels;
            for(int c=0;c<Channels;++c){
                for(size_t i=0;i<n;++i){
                    if constexpr(Planar)output[n*c+i]=input[i*Channels+c];
                    else output[i*Channels+c]=input[n*c+i];
                }
            }
        }
        template<bool Planar>
        void Layout(int channels,std::span<const std::byte> input,std::span<std::byte> output)
        {
            if(channels==2)Shuffle<2,Planar>(input,output);
            else Shuffle<4,Planar>(input,output);
        }
        bool Read(Request& r,bool tail,bool packedAllowed,std::vector<std::byte>& result,size_t budget)
        {
            const std::string& key=tail?r.mipKey:r.baseKey;
            if(key.size()!=64 || r.Stopped() || !Ordinary(r.directory))return false;
            const auto file=r.directory/(key+".gdt");
            if(!Ordinary(file))return false;
            std::ifstream in(file,std::ios::binary);
            Header h;
            if(!in.read(reinterpret_cast<char*>(&h),sizeof(h)) || h.magic!=0x31544447 || h.version!=1 ||
               h.width!=unsigned(r.width) || h.height!=unsigned(r.height) || h.tail!=unsigned(tail) ||
               (h.channels!=4 && !(h.channels==2 && packedAllowed)) || (tail && h.channels!=unsigned(r.channels)) ||
               !std::ranges::equal(h.key,key) || !CheckHeader(h))return false;
            const std::string revision(h.revision.begin(),h.revision.end());
            if(revision.find_first_not_of("0123456789abcdef")!=std::string::npos || (tail && r.revision!=revision))return false;
            const size_t bytes=tail?MipBytes(r.width,r.height,h.channels):size_t(r.width)*r.height*h.channels;
            if(!bytes || bytes>PayloadLimit || bytes+ScratchBytes>budget)return false;
            Codec codec;
            if(!CreateDecompressor(COMPRESS_ALGORITHM_XPRESS,nullptr,&codec.reader))return false;
            std::vector<std::byte> plane(BlockBytes),encoded(BlockBytes),output(bytes);
            for(size_t at=0;at<bytes;){
                const auto size=std::min<size_t>(BlockBytes,bytes-at);
                uint32_t stored{};
                if(r.Stopped() || !in.read(reinterpret_cast<char*>(&stored),sizeof(stored)) || stored>=size)return false;
                auto dst=std::span(output).subspan(at,size);
                if(!stored){
                    if(!in.read(reinterpret_cast<char*>(dst.data()),size))return false;
                }else{
                    SIZE_T produced{};
                    if(!in.read(reinterpret_cast<char*>(encoded.data()),stored) ||
                       !Decompress(codec.reader,encoded.data(),stored,plane.data(),size,&produced) || produced!=size)return false;
                    Layout<false>(h.channels,std::span(plane).first(size),dst);
                }
                at+=size;
            }
            if(in.peek()!=EOF || in.bad() || CapturedDigest(output)!=h.pixels || r.Stopped())return false;
            in.close();
            std::error_code ec;
            const auto time=fs::file_time_type::clock::now();
            if(auto old=fs::last_write_time(file,ec);!ec && time-old>std::chrono::hours(1))
                fs::last_write_time(file,time,ec);
            r.channels=h.channels;
            if(!tail)r.revision=revision;
            if(tail)r.mipDigest=h.pixels;
            result=std::move(output);
            return true;
        }
        // All writers and eviction use this mutex. Reads use immutable final names.
        struct WriterLock {
            HANDLE handle=CreateMutexW(nullptr,FALSE,L"Local\\GEngine.DerivedTextures.v1");
            bool owned{};
            bool Acquire(const Request& r){
                for(int i=0;handle && i<100 && !r.Stopped();++i){
                    const auto wait=WaitForSingleObject(handle,40);
                    if(wait==WAIT_OBJECT_0 || wait==WAIT_ABANDONED){owned=true;return true;}
                    if(wait!=WAIT_TIMEOUT)break;
                }
                return false;
            }
            ~WriterLock(){if(owned)ReleaseMutex(handle);if(handle)CloseHandle(handle);}
        };
        bool ReserveDisk(const fs::path& root,uint64_t worst)
        {
            struct Entry {fs::path path;fs::file_time_type time;uint64_t bytes;};
            std::vector<Entry> entries;
            uint64_t used{};
            for(const auto& item:fs::directory_iterator(root)){
                const auto name=item.path().filename().wstring();
                if(name.size()!=68 || !name.ends_with(L".gdt") ||
                   name.find_first_not_of(L"0123456789abcdef")!=64 || !Ordinary(item.path()) || !item.is_regular_file())continue;
                const auto bytes=item.file_size();
                entries.push_back({item.path(),item.last_write_time(),bytes});
                used+=bytes;
            }
            const uint64_t available=fs::space(root).available;
            std::ranges::sort(entries,{},&Entry::time);
            size_t count=entries.size();
            uint64_t freed{};
            const auto fits=[&]{return used+worst<=DiskLimit && count<EntryLimit && available+freed>=FreeReserve+worst;};
            for(const auto& e:entries){
                if(fits())break;
                std::error_code ec;
                if(fs::remove(e.path,ec)){used-=e.bytes;freed+=e.bytes;--count;}
            }
            return fits();
        }
        bool Store(const Request& r,bool tail,std::span<const std::byte> input)
        {
            if(input.empty() || input.size()>PayloadLimit || r.Stopped())return false;
            const auto& key=tail?r.mipKey:r.baseKey;
            if(key.size()!=64 || r.revision.size()!=16)return false;
            Header h;h.width=r.width;h.height=r.height;h.channels=r.channels;h.tail=tail;
            std::ranges::copy(key,h.key.begin());
            std::ranges::copy(r.revision,h.revision.begin());
            const auto hash=CapturedDigest(input);
            if(!hash)return false;
            h.pixels=*hash;
            const auto check=CapturedDigest(std::as_bytes(std::span(&h,1)).first(offsetof(Header,headerDigest)));
            if(!check)return false;
            h.headerDigest=*check;
            Codec codec;
            if(!CreateCompressor(COMPRESS_ALGORITHM_XPRESS,nullptr,&codec.writer))return false;
            WriterLock lock;
            if(!lock.Acquire(r))return false;
            fs::create_directories(r.directory);
            if(!Ordinary(r.directory))return false;
            const auto temp=r.directory/"write-v1.tmp";
            if(fs::exists(temp) && (!Ordinary(temp) || !fs::remove(temp)))return false;
            if(!ReserveDisk(r.directory,sizeof(h)+input.size()+4*((input.size()+BlockBytes-1)/BlockBytes)))return false;
            struct Temporary {fs::path path;~Temporary(){std::error_code ec;fs::remove(path,ec);}} cleanup{temp};
            std::ofstream out(temp,std::ios::binary|std::ios::trunc);
            if(!out.write(reinterpret_cast<const char*>(&h),sizeof(h)))return false;
            std::vector<std::byte> plane(BlockBytes),packed(BlockBytes);
            for(size_t at=0;at<input.size();){
                if(r.Stopped())return false;
                auto block=input.subspan(at,std::min<size_t>(BlockBytes,input.size()-at));
                Layout<true>(r.channels,block,plane);
                SIZE_T n{};
                uint32_t stored=0;
                if(Compress(codec.writer,plane.data(),block.size(),packed.data(),packed.size(),&n) &&
                   n>0 && n<block.size()-block.size()/16)stored=static_cast<uint32_t>(n);
                out.write(reinterpret_cast<const char*>(&stored),sizeof(stored));
                if(!out.write(reinterpret_cast<const char*>(stored?packed.data():block.data()),stored?stored:block.size()))return false;
                at+=block.size();
            }
            out.close();
            return !out.fail() && !r.Stopped() && MoveFileExW(temp.c_str(),(r.directory/(key+".gdt")).c_str(),MOVEFILE_REPLACE_EXISTING);
        }
        bool Identify(Request& r,const Descriptor& project,const TextureRecord& t,const Digest& digest,
                      std::span<const std::byte> source,size_t budget)
        {
            static constexpr unsigned char png[]{137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82};
            if(r.directory.empty() || source.size()<33 || std::memcmp(source.data(),png,sizeof(png)))return false;
            const auto dimension=[&](unsigned off){
                uint32_t v{};for(unsigned i=0;i<4;++i)v=(v<<8)|std::to_integer<unsigned>(source[off+i]);return v;
            };
            const auto w=dimension(16),h=dimension(20);
            if(!w || !h || w>16384 || h>16384)return false;
            const uint64_t bytes=uint64_t(w)*h*4;
            if(bytes<BlockBytes || bytes>PayloadLimit || bytes+source.size()+ScratchBytes>budget)return false;
            r.width=w;r.height=h;
            r.baseKey=HashKey(std::format("gengine-png-stb-v1|{}|{}|{}|{}|{}|{}|{}|{}",project.id,
                Utf8(project.file),Hex(digest),int(t.role),int(t.colorSpace),int(t.orientation),int(t.mips),t.Sampling().UsesBorder2D()));
            return r.baseKey.size()==64;
        }
        void SetMipKey(Request& r,const TextureRecord& t)
        {
            if(t.mips==Asset::TextureMipIntent::Generate && !r.driver.empty())
                r.mipKey=HashKey(std::format("gl-generated-mips-v1|{}|{}|{}",r.baseKey,r.channels,r.driver));
        }

        // Offline products are optional. Bind the complete DDS and its interpretation
        // to the verified source before any native blocks reach the graphics owner.
        bool ReadNativeBlocks(Request& r,const Descriptor& project,const TextureRecord& t,
                              const Digest& source,size_t budget)
        {
            const char* directory=SDL_getenv("GENGINE_MATERIAL_COOK_CACHE");
            if(!directory || !*directory || r.Stopped() || t.orientation!=Asset::ImageOrientation::TopLeft ||
               t.mips!=Asset::TextureMipIntent::Generate ||
               (t.role!=TextureRole::BaseColor && t.role!=TextureRole::Emissive && t.role!=TextureRole::PackedORM))return false;
            const auto root=PathFromUtf8(directory);
            if(!root.is_absolute() || !Ordinary(root))return false;
            const bool packed=t.role==TextureRole::PackedORM && t.colorSpace==Asset::TextureColorSpace::Linear && !t.Sampling().UsesBorder2D();
            const unsigned color=t.colorSpace==Asset::TextureColorSpace::SRGB?99:98;
            const auto levels=static_cast<unsigned>(std::bit_width(unsigned(std::max(r.width,r.height))));
            size_t bytes=0;
            for(unsigned i=0;i<levels;++i)
                bytes+=size_t((std::max(1,r.width>>i)+3)/4)*((std::max(1,r.height>>i)+3)/4)*16;
            if(bytes+148>budget || bytes>PayloadLimit)return false;
            // Color and emission with identical transfer semantics sample the same
            // RGBA bytes. Resolve their two role keys in the same order for both.
            const auto recipes=t.role==TextureRole::PackedORM
                ?std::array{std::pair{t.role,packed?83u:0u},std::pair{t.role,color}}
                :std::array{std::pair{TextureRole::BaseColor,color},std::pair{TextureRole::Emissive,color}};
            for(const auto& [role,format]:recipes){
                if(!format)continue;
                const auto key=HashKey(std::format("material-bc-v1|{}|{}|{}|{}|{}|top-left|all-mips|box|directxtex-may2026-x-aw1024",
                    project.id,Hex(source),int(role),format,format==83?"BG-to-RG":"RGBA"));
                if(key.empty())return false;
                const auto path=root/(key+".gebc");
                if(!Ordinary(path))continue;
                std::ifstream input(path,std::ios::binary|std::ios::ate);
                if(!input || input.tellg()!=std::streamoff(32+148+bytes))continue;
                input.seekg(0);
                Digest signature{};std::array<uint32_t,37> header{};
                if(!input.read(reinterpret_cast<char*>(signature.data()),sizeof(signature)) ||
                   !input.read(reinterpret_cast<char*>(header.data()),sizeof(header)) ||
                   header[0]!=0x20534444u || header[1]!=124 || header[3]!=unsigned(r.height) ||
                   header[4]!=unsigned(r.width) || header[6]>1 || header[7]!=levels || header[19]!=32 ||
                   header[21]!=0x30315844u || header[32]!=format || header[33]!=3 || header[34]!=0 || header[35]!=1)continue;
                std::vector<std::byte> blocks(bytes);
                for(size_t offset=0;offset<bytes && input;){
                    if(r.Stopped())return false;
                    const size_t count=std::min<size_t>(bytes-offset,1024*1024);
                    input.read(reinterpret_cast<char*>(blocks.data()+offset),count);offset+=count;
                }
                if(!input || input.peek()!=EOF || r.Stopped())return false;
                auto sum=CapturedDigest(blocks);
                if(!sum || HashKey(key+Hex(*sum))!=Hex(signature))continue;
                r.nativeBlocks=true;r.channels=format==83?2:4;r.baseKey=key;
                r.mips=std::move(blocks);
                return true;
            }
            return false;
        }
    }
    bool StoreMips(const Request& r,std::span<const std::byte> bytes)
    {
        try{return bytes.size()==MipBytes(r.width,r.height,r.channels) && Store(r,true,bytes);}
        catch(const std::exception&){return false;}
    }
    bool MatchesStoredMips(const Request& r,std::span<const std::byte> bytes){return CapturedDigest(bytes)==r.mipDigest;}
    void Trace(const char* action,const Request& r,size_t bytes)
    {
        static const fs::path path=[]{
            std::array<wchar_t,32768> value{};
            const auto n=GetEnvironmentVariableW(L"GENGINE_REVIEW_DERIVED_TRACE",value.data(),DWORD(value.size()));
            return n && n<value.size()?fs::path(value.data()):fs::path{};
        }();
        if(path.empty())return;
        static std::mutex mutex;
        std::lock_guard guard(mutex);
        std::ofstream file(path,std::ios::app);
        file<<action<<','<<r.baseKey<<','<<r.width<<','<<r.height<<','<<r.channels<<','<<bytes<<'\n';
    }
}
