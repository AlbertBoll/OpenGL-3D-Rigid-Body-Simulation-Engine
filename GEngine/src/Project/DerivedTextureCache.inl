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
        // Deny writes, rename and deletion for the entire lifetime of a
        // verified record, including across processes running cache eviction.
        struct FilePin
        {
            HANDLE handle = INVALID_HANDLE_VALUE;
            size_t length{};
            Header header;
            ~FilePin() { if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle); }

            bool ReadAt(size_t offset, void* data, size_t bytes) const
            {
                if (offset > length || bytes > length - offset || bytes > MAXDWORD) return false;
                OVERLAPPED position{};
                position.Offset = DWORD(offset);
                position.OffsetHigh = DWORD(offset >> 32);
                DWORD read{};
                return ReadFile(handle, data, DWORD(bytes), &read, &position) && read == bytes;
            }
        };

        std::shared_ptr<FilePin> Pin(const fs::path& path)
        {
            auto file = std::make_shared<FilePin>();
            file->handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                       OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
            BY_HANDLE_FILE_INFORMATION info{};
            if (file->handle == INVALID_HANDLE_VALUE ||
                !GetFileInformationByHandle(file->handle, &info) ||
                (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) ||
                info.nFileSizeHigh || info.nFileSizeLow > PayloadLimit + ScratchBytes) return {};
            file->length = info.nFileSizeLow;
            if (!file->ReadAt(0, &file->header, sizeof(Header)) || !CheckHeader(file->header)) return {};
            return file;
        }

        // One bounded decoder for hits, write verification and recovery.
        // Verify new records block by block against their actual upload bytes,
        // without making a second image-sized allocation.
        bool DecodeRecord(const FilePin& file, std::span<std::byte> output,
                          std::span<const std::byte> expected, const Request* request)
        {
            const auto bytes = expected.empty() ? output.size() : expected.size();
            if (!bytes || bytes > PayloadLimit) return false;
            Codec codec;
            if (!CreateDecompressor(COMPRESS_ALGORITHM_XPRESS, nullptr, &codec.reader)) return false;
            std::vector<std::byte> plane(BlockBytes), encoded(BlockBytes), scratch(expected.empty() ? 0 : BlockBytes);
            size_t offset = sizeof(Header);
            for (size_t at = 0; at < bytes;)
            {
                const auto size = std::min<size_t>(BlockBytes, bytes - at);
                uint32_t stored{};
                if ((request && request->Stopped()) ||
                    !file.ReadAt(offset, &stored, sizeof(stored)) || stored >= size) return false;
                offset += sizeof(stored);
                auto dst = expected.empty() ? output.subspan(at, size) : std::span(scratch).first(size);
                if (!stored)
                {
                    if (!file.ReadAt(offset, dst.data(), size)) return false;
                    offset += size;
                }
                else
                {
                    SIZE_T produced{};
                    if (!file.ReadAt(offset, encoded.data(), stored) ||
                        !Decompress(codec.reader, encoded.data(), stored, plane.data(), size, &produced) ||
                        produced != size) return false;
                    Layout<false>(file.header.channels, std::span(plane).first(size), dst);
                    offset += stored;
                }
                if (!expected.empty() && std::memcmp(dst.data(), expected.data() + at, size)) return false;
                at += size;
            }
            return offset == file.length && (!request || !request->Stopped()) &&
                   (!expected.empty() || CapturedDigest(output) == file.header.pixels);
        }
    }

    struct Backing
    {
        MaterialCache::Digest source{};
        std::string driver;
        std::shared_ptr<const FilePin> base;
        // A fence-complete mip capture can finish on a worker after the base
        // has been published. It may only extend its original immutable pin.
        std::atomic<std::shared_ptr<const FilePin>> tail;
    };

    namespace
    {
        bool Read(Request& r, bool tail, bool packedAllowed, std::vector<std::byte>& result, size_t budget)
        {
            const auto& key = tail ? r.mipKey : r.baseKey;
            if (!r.backing || key.size() != 64 || r.Stopped() || !Ordinary(r.directory)) return false;
            const auto path = r.directory / (key + ".gdt");
            if (!Ordinary(path)) return false;
            std::error_code ec;
            const auto time = fs::file_time_type::clock::now();
            if (auto old = fs::last_write_time(path, ec); !ec && time - old > std::chrono::hours(1))
                fs::last_write_time(path, time, ec);
            auto pin = Pin(path);
            if (!pin) return false;
            const auto& h = pin->header;
            if (h.magic != 0x31544447 || h.version != 1 || h.width != unsigned(r.width) ||
                h.height != unsigned(r.height) || h.tail != unsigned(tail) ||
                (h.channels != 4 && !(h.channels == 2 && packedAllowed)) ||
                (tail && h.channels != unsigned(r.channels)) || !std::ranges::equal(h.key, key)) return false;
            const std::string revision(h.revision.begin(), h.revision.end());
            if (revision.find_first_not_of("0123456789abcdef") != std::string::npos ||
                (tail && r.revision != revision)) return false;
            const size_t bytes = tail ? MipBytes(r.width, r.height, h.channels) :
                                        size_t(r.width) * r.height * h.channels;
            if (!bytes || bytes > PayloadLimit || bytes + ScratchBytes > budget) return false;
            std::vector<std::byte> output(bytes);
            if (!DecodeRecord(*pin, output, {}, &r)) return false;
            r.channels = h.channels;
            if (!tail)
            {
                r.revision = revision;
                r.backing->base = std::move(pin);
            }
            else
            {
                r.mipDigest = h.pixels;
                r.backing->tail.store(std::move(pin));
            }
            result = std::move(output);
            return true;
        }
        // All writers and eviction use this mutex. Reads use immutable final names.
        struct WriterLock {
            HANDLE handle=CreateMutexW(nullptr,FALSE,L"Local\\GEngine.DerivedTextures.v1");
            bool owned{};
            bool Acquire(const Request& r)
            {
                // Optional worker I/O gets one bounded opportunity. Contention
                // may lose a cache fill, never an upload or a publication.
                if (!handle || r.Stopped()) return false;
                const auto result = WaitForSingleObject(handle, 250);
                owned = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
                return owned && !r.Stopped();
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
            struct Temporary {
                fs::path path;
                ~Temporary() {
                    if (path.empty()) return;
                    std::error_code ec;
                    fs::remove(path, ec);
                }
            } cleanup{temp};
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
            const auto path = r.directory / (key + ".gdt");
            if (out.fail() || r.Stopped() || !r.backing ||
                !MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return false;
            // Once the mutex is released another writer can reuse this name.
            // Never allow the old cleanup to remove its successor's file.
            cleanup.path.clear();
            auto pin = Pin(path);
            if (!pin || pin->header.headerDigest != h.headerDigest) return false;
            // The final handle already excludes eviction. Other jobs can write
            // while this worker verifies its own record.
            ReleaseMutex(lock.handle);
            lock.owned = false;
            if (!DecodeRecord(*pin, {}, input, &r)) return false;
            if (tail) r.backing->tail.store(std::move(pin));
            else r.backing->base = std::move(pin);
            return true;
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
            if (r.baseKey.size() != 64) return false;
            r.backing = std::make_shared<Backing>();
            r.backing->source = digest;
            r.backing->driver = r.driver;
            return true;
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
    size_t VerifiedBytes(const MaterialCache::Image& image, std::uint64_t revision,
                         const Asset::TextureDesc& desc, std::string_view driver)
    {
        const auto& pin = image.backing;
        if (!pin || !pin->base || !revision || image.residentRevision != revision ||
            image.digest != pin->source || image.record.orientation != desc.orientation ||
            image.record.colorSpace != desc.colorSpace || image.record.mips != desc.mips ||
            desc.kind != Asset::TextureKind::Image2D) return 0;
        const auto& h = pin->base->header;
        const auto channels = desc.format == Asset::TextureFormat::PackedMaterialBG8 ? 2u : 4u;
        if (h.width != unsigned(desc.width) || h.height != unsigned(desc.height) ||
            h.channels != channels || !std::ranges::equal(h.revision, image.revision)) return 0;
        const auto base = size_t(h.width) * h.height * channels;
        if (desc.mips != Asset::TextureMipIntent::Generate || driver.empty() ||
            pin->driver != driver || !pin->tail.load()) return base;
        return base + MipBytes(desc.width, desc.height, channels);
    }

    Result<std::vector<std::byte>> Reconstruct(const Backing& pin, size_t bytes)
    {
        const auto& h = pin.base->header;
        const auto base = size_t(h.width) * h.height * h.channels;
        auto tail = pin.tail.load();
        if (bytes < base || (bytes != base && (!tail ||
            bytes != base + MipBytes(h.width, h.height, h.channels))))
            return Failure({}, "The requested texture version has no complete pinned backing.", ErrorCode::Conflict);
        std::vector<std::byte> result(bytes);
        if (!DecodeRecord(*pin.base, std::span(result).first(base), {}, nullptr) ||
            (bytes > base && !DecodeRecord(*tail, std::span(result).subspan(base), {}, nullptr)))
            return Failure({}, "Could not verify the retained texture payload.", ErrorCode::Io);
        return result;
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
