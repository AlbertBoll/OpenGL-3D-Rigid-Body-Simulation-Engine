namespace
{
    void SkyFields(Wire::Fields& f,EnvironmentRecord& e)
    {
        f.id("id",e.id);f.str("name",e.name,true);f.num("faceSize",e.edge,true);
        if(!ValidateName(e.name) || !e.edge || uint64_t(e.edge)*e.edge>CubeBytesLimit/24)f.fail("Invalid environment name or cubemap extent.");
        auto fixed=[&](const char* key,const char* supported){
            std::string value=supported;f.str(key,value,true);if(value!=supported)f.fail(std::string("Unsupported ")+key);
        };
        fixed("type","LdrCubemap");fixed("colorSpace","sRGB");fixed("orientation","OpenGLTopLeft");
        f.object("faces",[&](Wire::Fields& rows){
            for(size_t i=0;i<6;++i)rows.object(CubeAxes[i],[&](Wire::Fields& row){
                auto& face=e.faces[i];row.str("source",face.uri,true);row.str("originalName",face.original,true);
                row.str("revision",face.revision,true);
                if(!ValidateName(face.original) || face.revision.size()!=16 || face.revision.find_first_not_of("0123456789abcdef")!=std::string::npos)
                    row.fail("Invalid face provenance.");
            });
        });
    }
    std::string ExifEncodingError(std::span<const unsigned char> tiff)
    {
        if(tiff.size()<8 || !((tiff[0]=='I' && tiff[1]=='I') || (tiff[0]=='M' && tiff[1]=='M')))
            return "Invalid EXIF header.";
        const bool little=tiff[0]=='I';
        const auto u16=[&](size_t i)->uint32_t{return little?tiff[i]|uint32_t(tiff[i+1])<<8:uint32_t(tiff[i])<<8|tiff[i+1];};
        const auto u32=[&](size_t i)->uint32_t{return little?u16(i)|(u16(i+2)<<16):(u16(i)<<16)|u16(i+2);};
        if(u16(2)!=42)return "Unsupported EXIF header.";
        size_t directory=u32(4);
        // Inspect the primary image and its EXIF subdirectory. Thumbnail metadata does not orient the full image.
        for(int level=0;level<2 && directory;++level){
            if(directory<8 || directory>tiff.size()-2)return "Invalid EXIF directory.";
            const size_t count=u16(directory),start=directory+2;
            if(count>(tiff.size()-start)/12)return "Truncated EXIF directory.";
            size_t subdirectory=0;
            for(size_t i=0;i<count;++i){
                const size_t entry=start+12*i;const auto tag=u16(entry);
                if(tag==0x0112 || tag==0xa001){
                    if(u16(entry+2)!=3 || u32(entry+4)!=1)return "Invalid EXIF orientation or color space.";
                    if(u16(entry+8)!=1)return tag==0x0112?"Bake the EXIF rotation or reflection into upright pixels before import.":"Convert the declared EXIF color space to sRGB.";
                }else if(!level && tag==0x8769){
                    if(u16(entry+2)!=4 || u32(entry+4)!=1)return "Invalid EXIF subdirectory.";
                    subdirectory=u32(entry+8);
                }
            }
            directory=subdirectory;
        }
        return {};
    }
    std::string LdrEncodingError(std::span<const std::byte> data,int channels)
    {
        const auto* b=reinterpret_cast<const unsigned char*>(data.data());const size_t n=data.size();
        if(n>=33 && !memcmp(b,"\x89PNG\r\n\x1a\n",8)){
            if(b[24]!=8)return "Use an 8-bit PNG image.";
            auto be=[](const unsigned char* p){return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|p[3];};
            for(size_t at=8;at+12<=n;){
                const size_t size=be(b+at);if(size>n-at-12)return "Truncated PNG chunk.";
                const std::string_view tag(reinterpret_cast<const char*>(b+at+4),4);const auto* value=b+at+8;
                if(tag=="iCCP")return "Convert the embedded ICC profile to plain sRGB.";
                if(tag=="cICP" && (size!=4 || value[0]!=1 || value[1]!=13 || value[2]!=0 || value[3]!=1))return "Convert the declared PNG color encoding to sRGB.";
                if(tag=="eXIf"){auto why=ExifEncodingError({value,size});if(!why.empty())return why;}
                if(tag=="gAMA" && (size!=4 || std::abs(double(be(value))-45455)>100))return "The PNG transfer curve is incompatible with sRGB.";
                if(tag=="cHRM"){
                    constexpr std::array<uint32_t,8> rgb{31270,32900,64000,33000,30000,60000,15000,6000};
                    if(size!=32)return "Invalid PNG color primaries.";
                    for(size_t i=0;i<8;++i)if(std::abs(double(be(value+4*i))-rgb[i])>100)return "Convert the PNG primaries to sRGB.";
                }
                at+=size+12;
            }
            return {};
        }
        if(n<4 || b[0]!=255 || b[1]!=216)return "Expected actual PNG or JPEG bytes.";
        if(channels!=3 && channels!=1)return "Use an RGB or grayscale JPEG.";
        for(size_t at=2;at+4<=n && b[at]==255;){
            while(at+1<n && b[at+1]==255)++at;
            if(at+4>n)break;const auto tag=b[at+1];if(tag==0xda || tag==0xd9)break;
            const size_t len=size_t(b[at+2])*256+b[at+3];if(len<2||len>n-at-2)return "Truncated JPEG segment.";
            if(tag==0xe2 && len>=14 && !memcmp(b+at+4,"ICC_PROFILE",11))return "Convert the embedded ICC profile to plain sRGB.";
            if(tag==0xe1 && len>=8 && !memcmp(b+at+4,"Exif\0\0",6)){
                auto why=ExifEncodingError({b+at+10,len-8});if(!why.empty())return why;
            }
            if((tag==0xc0 || tag==0xc1 || tag==0xc2) && (len<8 || b[at+4]!=8 || (b[at+9]!=1 && b[at+9]!=3)))
                return "Use an 8-bit grayscale or RGB JPEG.";
            at+=len+2;
        }
        return {};
    }
}
Result<EnvironmentRecord> ReadEnvironment(const Descriptor& p,std::string_view uri)
{
    if(!uri.starts_with("project://Assets/") || !uri.ends_with(".geenvironment"))return Fail(ErrorCode::InvalidPath,p.file,"Expected a project environment descriptor.");
    auto path=ResolveProjectUri(p.Root(),uri);if(!path)return std::unexpected(path.error());
    auto doc=Wire::Read(*path);if(!doc)return std::unexpected(doc.error());
    auto root=Wire::Header(**doc,"GEngineEnvironment",*path);if(!root)return std::unexpected(root.error());
    try{
        EnvironmentRecord e;Wire::Fields f{*root,nullptr,nullptr,"environment"};f.get("format");f.get("version");SkyFields(f,e);f.finish();
        for(const auto& face:e.faces){
            if(!face.uri.starts_with("project://Assets/"))return Fail(ErrorCode::InvalidPath,*path,"Faces must belong to this project.");
            auto resolved=ResolveProjectUri(p.Root(),face.uri);if(!resolved)return std::unexpected(resolved.error());
        }
        return e;
    }catch(const std::exception& ex){return Fail(ErrorCode::InvalidDocument,*path,ex.what());}
}
Result<void> WriteEnvironment(const Descriptor& p,std::string_view uri,const EnvironmentRecord& record)
{
    if(p.installedView || !uri.starts_with("project://Assets/") || !uri.ends_with(".geenvironment"))return Fail(ErrorCode::InvalidPath,p.file,"Choose a writable project environment.");
    auto path=ResolveProjectUri(p.Root(),uri);if(!path)return std::unexpected(path.error());
    try{
        Wire::MutableDocument doc(yyjson_mut_doc_new(nullptr),yyjson_mut_doc_free);if(!doc)throw std::bad_alloc();
        auto* root=yyjson_mut_obj(doc.get());if(!root)throw std::bad_alloc();yyjson_mut_doc_set_root(doc.get(),root);
        Wire::Fields f{nullptr,doc.get(),root,"environment"};std::string type="GEngineEnvironment";unsigned version=1;
        f.str("format",type);f.num("version",version);auto copy=record;SkyFields(f,copy);
        return Wire::Write(*path,*doc);
    }catch(const std::exception& ex){return Fail(ErrorCode::Io,*path,ex.what());}
}
Result<PreparedEnvironment> PrepareEnvironmentFaces(const Descriptor& project,EnvironmentRecord e,const std::atomic_bool* cancel)
{
    PreparedEnvironment result;auto& cube=result.cube;
    auto& d=cube.description;d.kind=Asset::TextureKind::Cube;d.colorSpace=Asset::TextureColorSpace::SRGB;
    d.orientation=Asset::ImageOrientation::TopLeft;d.mips=Asset::TextureMipIntent::None;
    constexpr size_t side=FacePreviewSize;
    result.strip.resize(6*side*side*4);
    for(size_t face=0;face<6;++face){
        if(cancel && cancel->load())return Fail(ErrorCode::Conflict,project.file,"Environment preparation cancelled.");
        auto& info=e.faces[face];auto path=ResolveProjectUri(project.Root(),info.uri);if(!path)return std::unexpected(path.error());
        auto bad=[&](std::string reason){return Fail(ErrorCode::InvalidDocument,*path,std::string(CubeAxes[face])+" ("+info.original+"): "+reason);};
        PreparedModel source;MeshImportControl ctl{DefaultModelRequestBytes};
        ImportDetail::Context reader{path->parent_path(),source,ctl,DefaultModelRequestBytes};
        const size_t resident=result.strip.size()+cube.pixels.size();
        if(!reader.Reserve(resident))return bad("Cubemap exceeds the preparation budget.");
        auto captured=reader.Capture(Portable(path->filename()));if(!captured)return bad(captured.error().detail);
        const auto& input=source.sources[*captured];int w{},h{},channels{};
        const auto* bytes=reinterpret_cast<const stbi_uc*>(input.bytes.data());
        ImportDetail::ImageBudgetScope imageBudget(reader);
        if(input.bytes.empty() || input.bytes.size()>INT_MAX || !stbi_info_from_memory(bytes,int(input.bytes.size()),&w,&h,&channels))return bad("The PNG/JPEG header could not be read.");
        if(auto why=LdrEncodingError(input.bytes,channels);!why.empty())return bad(why);
        if(w!=h || w<=0 || (e.edge && unsigned(w)!=e.edge))return bad("All six faces must be square and have the same dimensions.");
        if(uint64_t(w)*h>CubeBytesLimit/24)return bad("The six RGBA faces exceed the 32 MiB cubemap budget. Original resolution is required.");
        const auto revision=Revision(input);if(!info.revision.empty() && info.revision!=revision)return bad("Source bytes differ from the published face revision.");
        info.revision=revision;
        if(!face && !reader.Reserve(size_t(w)*h*24))return bad("Image and cubemap exceed the 64 MiB preparation budget.");
        if(!face){e.edge=w;d.width=d.height=w;cube.pixels.resize(size_t(w)*h*24);}
        auto read=reader.Image("face",{},bytes,input.bytes.size());if(!read)return bad(read.error().detail);
        const auto& pixels=source.images[*read].rgba;
        std::memcpy(cube.pixels.data()+face*pixels.size(),pixels.data(),pixels.size());
        for(size_t y=0;y<side;++y)for(size_t x=0;x<side;++x){
            const size_t px=(2*x+1)*w/(2*side),py=(2*y+1)*w/(2*side);
            std::memcpy(result.strip.data()+4*(y*6*side+face*side+x),pixels.data()+4*(py*w+px),4);
        }
    }
    result.record=std::move(e);return result;
}
Result<PreparedEnvironment> PrepareEnvironment(const Descriptor& p,const SceneAssetRef& ref,const std::atomic_bool* stop)
{
    auto record=ReadEnvironment(p,ref.uri);if(!record)return std::unexpected(record.error());
    if(!ref.id || record->id!=ref.id)return Fail(ErrorCode::Conflict,p.file,"The environment asset identity has changed.");
    return PrepareEnvironmentFaces(p,std::move(*record),stop);
}

