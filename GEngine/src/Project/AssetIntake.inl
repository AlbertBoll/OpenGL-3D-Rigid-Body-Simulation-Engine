// CPU-only intake. A prepared group lives outside the browsable Assets tree until its owner publishes it.
#include "IntakeRecovery.inl"
namespace
{
    Result<fs::path> IntakeDestination(const Descriptor& p,std::string_view uri)
    {
        if(p.installedView)return Fail(ErrorCode::InvalidPath,p.file,"Installed content is read-only. Choose a project destination.");
        if(uri!="project://Assets" && !uri.starts_with("project://Assets/"))
            return Fail(ErrorCode::InvalidPath,p.file,"Choose a folder inside Project Assets.");
        auto path=ResolveProjectUri(p.Root(),uri);
        if(!path)return path;
        std::error_code ec;const auto root=fs::canonical(p.Root(),ec);
        if(ec || *path!=(root/PathFromUtf8(uri.substr(10))).lexically_normal())
            return Fail(ErrorCode::InvalidPath,*path,"Linked folders cannot be an import destination.");
        for(auto part:PathFromUtf8(uri.substr(10)))
            if(Portable(part).starts_with("."))return Fail(ErrorCode::InvalidPath,*path,"Choose a visible project folder.");
        return path;
    }

    struct IntakeWriter {
        const AssetIntakeRequest& request;
        StagedAssetIntake& out;
        const std::atomic_bool& cancelled;
        Descriptor stage;
        std::map<std::string,SceneAssetRef> textures,materials;
        std::map<std::string,std::string> sources;
        std::map<std::uint64_t,std::string> identities;
        uintmax_t bytes{};
        MeshImportControl Control() const {
            return {DefaultModelRequestBytes,&cancelled,[](const void* p) noexcept {
                return static_cast<const std::atomic_bool*>(p)->load();
            }, &out.meshWork};
        }
        Result<void> Count(uintmax_t size){
            if(cancelled.load())return Fail(ErrorCode::Conflict,{},"Import cancelled.");
            constexpr uintmax_t limit=256ull*1024*1024;
            if(size>limit-bytes)return Fail(ErrorCode::Limit,{},"The dependency group exceeds the 256 MiB copy budget.");
            bytes+=size;return {};
        }
        Result<fs::path> File(const std::string& uri){
            auto p=ResolveProjectUri(stage.Root(),uri);
            if(!p)return p;
            std::error_code ec;fs::create_directories(p->parent_path(),ec);
            if(ec)return Fail(ErrorCode::Io,*p,ec.message());out.writtenFiles.push_back(*p);return p;
        }
        Result<void> Identity(const SceneAssetRef& ref){
            auto [i,fresh]=identities.emplace(ref.id,ref.uri);
            if(!ref.id || (!fresh && i->second!=ref.uri))return Fail(ErrorCode::Conflict,{},"Ambiguous source asset identity at "+ref.uri);
            return {};
        }
        Result<void> FileCopy(const fs::path& from,const std::string& target){
            std::error_code ec;auto abs=fs::absolute(from,ec).lexically_normal();
            for(auto p=abs;!ec && p!=p.root_path();p=p.parent_path())
                if(!PlainPath(p))return Fail(ErrorCode::InvalidPath,from,"Required source is missing or uses a linked path.");
            const auto length=fs::file_size(from,ec);
            if(ec)return Fail(ErrorCode::Io,from,"Required source file is missing or unreadable.");
            if(auto ok=Count(length);!ok)return ok;
            auto dest=File(target);if(!dest)return std::unexpected(dest.error());
            if(!fs::copy_file(from,*dest,fs::copy_options::none,ec))return Fail(ErrorCode::Io,*dest,ec.message());
            out.sourceFiles.push_back(from);out.capturedFiles.emplace_back(from,*dest);return {};
        }
        Result<void> WritePixels(TextureRecord t,const SceneAssetRef& target){
            t.id=target.id;if(target==out.asset)out.textureColorSpace=t.colorSpace;
            auto saved=WriteTexture(stage,target.uri,t);if(!saved)return saved;
            out.entries.push_back({target,IntakeType::Texture,t.name,t.role});
            out.dependencies.push_back(t.name+"  ·  "+t.source.substr(10));return {};
        }
        Result<SceneAssetRef> CopyTexture(const SceneAssetRef& old,std::optional<SceneAssetRef> forced={}){
            if(auto ok=Identity(old);!ok)return std::unexpected(ok.error());
            if(auto i=textures.find(old.uri);i!=textures.end())return i->second;
            const auto& origin=*request.sourceProject;
            auto t=ReadTexture(origin,old.uri);if(!t)return std::unexpected(t.error());
            if(t->id!=old.id)return Fail(ErrorCode::Conflict,origin.file,"Source texture identity has changed.");
            auto src=ResolveProjectUri(origin.Root(),t->source);if(!src)return std::unexpected(src.error());
            const auto id=forced?forced->id:NewId();
            SceneAssetRef result=forced.value_or(SceneAssetRef{id,out.folderUri+"/Textures/"+FormatId(id)+".getexture"});
            auto found=sources.find(t->source);
            if(found==sources.end()){
                const auto dest=out.folderUri+"/Images/"+FormatId(id)+"-"+Portable(src->filename());
                if(auto r=FileCopy(*src,dest);!r)return std::unexpected(r.error());
                auto check=*t;check.source=dest;
                auto decoded=PrepareProjectImage(stage,check);if(!decoded)return std::unexpected(decoded.error());
                out.width=std::max(out.width,decoded->image.width);out.height=std::max(out.height,decoded->image.height);
                if(forced){out.width=decoded->image.width;out.height=decoded->image.height;out.previewImage=std::move(decoded->image);}
                found=sources.emplace(t->source,dest).first;
            }
            t->source=found->second;
            if(forced)t->name=request.name;
            if(auto r=WritePixels(*t,result);!r)return std::unexpected(r.error());
            textures.emplace(old.uri,result);return result;
        }
        Result<SceneAssetRef> CopyMaterial(const SceneAssetRef& old,std::optional<SceneAssetRef> forced={}){
            if(!old.id && old.uri=="engine://materials/default")return old;
            if(auto ok=Identity(old);!ok)return std::unexpected(ok.error());
            if(auto i=materials.find(old.uri);i!=materials.end())return i->second;
            auto m=ReadMaterial(*request.sourceProject,old.uri);if(!m)return std::unexpected(m.error());
            if(m->id!=old.id)return Fail(ErrorCode::Conflict,{},"Source material identity has changed.");
            for(auto& b:m->bindings)if(b){
                auto ref=CopyTexture(b->asset);if(!ref)return std::unexpected(ref.error());b->asset=*ref;
            }
            const auto id=forced?forced->id:NewId();
            SceneAssetRef result=forced.value_or(SceneAssetRef{id,out.folderUri+"/Materials/"+FormatId(id)+".gematerial"});
            m->id=id;if(forced){m->name=request.name;out.previewMaterial=*m;}
            if(auto saved=WriteMaterial(stage,result.uri,*m);!saved)return std::unexpected(saved.error());
            out.entries.push_back({result,IntakeType::Material,m->name});out.dependencies.push_back(m->name+"  ·  project material");
            materials.emplace(old.uri,result);return result;
        }
        static std::array<Vec3f,2> Bounds(const PreparedModel& model){
            std::array<Vec3f,2> bounds{Vec3f(FLT_MAX),Vec3f(-FLT_MAX)};
            std::vector<glm::mat4> world(model.nodes.size());
            for(size_t i=0;i<model.nodes.size();++i){
                const auto& n=model.nodes[i];glm::mat4 local;
                std::memcpy(&local[0][0],n.localMatrix.data(),sizeof(float)*16);
                world[i]=n.parent?world[*n.parent]*local:local;
                for(auto index:n.meshes){
                    const auto& box=model.meshes[index].geometry->Bounds();
                    if(box.empty)continue;
                    for(int k=0;k<8;++k){
                        glm::vec4 p{0,0,0,1};
                        for(int a=0;a<3;++a)p[a]=float(k&(1<<a)?box.maximum[a]:box.minimum[a]);
                        Vec3f v=world[i]*p;bounds[0]=glm::min(bounds[0],v);bounds[1]=glm::max(bounds[1],v);
                    }
                }
            }
            return bounds;
        }
        Result<void> Texture(){
            if(request.sourceProject){auto r=CopyTexture(request.sourceAsset,out.asset);if(!r)return std::unexpected(r.error());return {};}
            auto t=request.texture;t.name=request.name;t.source=out.folderUri+"/Source/"+Portable(request.file.filename());
            if(auto copied=FileCopy(request.file,t.source);!copied)return copied;
            auto image=PrepareProjectImage(stage,t);if(!image)return std::unexpected(image.error());
            out.width=image->image.width;out.height=image->image.height;out.previewImage=std::move(image->image);
            return WritePixels(std::move(t),out.asset);
        }
        Result<void> Environment(){
            EnvironmentRecord record;record.id=out.asset.id;record.name=request.name;
            if(!request.file.empty()){
                auto ext=Portable(request.file.extension());
                std::ranges::transform(ext,ext.begin(),[](unsigned char c){return char(std::tolower(c));});
                if(ext!=".hdr")return Fail(ErrorCode::InvalidPath,request.file,"Choose a Radiance HDR panorama.");
                record.panorama.original=Portable(request.file.filename());
                record.panorama.uri=out.folderUri+"/Source/"+record.panorama.original;
                if(auto copied=FileCopy(request.file,record.panorama.uri);!copied)return copied;
            }
            for(size_t i=0;!record.IsHdr() && i<6;++i){
                const auto& src=request.faces[i];if(src.empty())return Fail(ErrorCode::InvalidPath,{},std::string("Choose an image for ")+CubeAxes[i]+".");
                auto ext=Portable(src.extension());std::ranges::transform(ext,ext.begin(),[](unsigned char c){return char(std::tolower(c));});
                if(ext!=".png" && ext!=".jpg" && ext!=".jpeg")return Fail(ErrorCode::InvalidPath,src,"Choose a PNG or JPEG face.");
                auto& face=record.faces[i];face.original=Portable(src.filename());face.uri=out.folderUri+"/Source/"+CubeFaceNames[i]+ext;
                if(auto r=FileCopy(src,face.uri);!r)return r;
            }
            auto sky=PrepareEnvironmentFaces(stage,std::move(record),&cancelled);if(!sky)return std::unexpected(sky.error());
            if(!request.cubeLimit || sky->record.edge>request.cubeLimit)return Fail(ErrorCode::Limit,{},"Face size exceeds the active GPU cubemap limit.");
            if(sky->record.IsHdr()){
                out.dependencies.push_back(sky->record.panorama.original);
                auto card=File(out.folderUri+"/Preview-"+sky->record.panorama.revision+".bmp");
                if(!card)return std::unexpected(card.error());
                if(auto saved=WritePanoramaCard(*card,*sky->radiance);!saved)return saved;
            }
            else for(size_t i=0;i<6;++i)out.dependencies.push_back(std::string(CubeAxes[i])+"  "+sky->record.faces[i].original);
            auto descriptor=File(out.asset.uri);if(!descriptor)return std::unexpected(descriptor.error());
            if(auto written=WriteEnvironment(stage,out.asset.uri,sky->record);!written)return written;
            out.width=out.height=sky->record.edge;out.entries.push_back({out.asset,IntakeType::Environment,request.name});
            out.environment=std::make_shared<PreparedEnvironment>(std::move(*sky));return {};
        }
        static ModelImage Overview(const ModelImage& im){
            ModelImage small;const float factor=std::min(1.f,96.f/std::max(im.width,im.height));
            small.width=std::max(1,int(im.width*factor));small.height=std::max(1,int(im.height*factor));
            small.rgba.resize(size_t(small.width)*small.height*4);
            for(int y=0;y<small.height;++y)for(int x=0;x<small.width;++x){
                const auto pos=size_t(y*im.height/small.height)*im.width+x*im.width/small.width;
                std::memcpy(small.rgba.data()+(size_t(y)*small.width+x)*4,im.rgba.data()+pos*4,4);
            }
            return small;
        }
        Result<void> Material(){
            if(request.sourceProject){
                auto ref=CopyMaterial(request.sourceAsset,out.asset);if(!ref)return std::unexpected(ref.error());return {};
            }
            auto m=request.material;m.id=out.asset.id;m.name=request.name;
            for(auto& b:m.bindings)if(b){
                auto t=ReadTexture(out.owner,b->asset.uri);if(!t)return std::unexpected(t.error());
                if(t->id!=b->asset.id)return Fail(ErrorCode::Conflict,{},"A chosen project texture has changed.");
                out.existingTextures.emplace_back(b->asset,t->role);
                out.dependencies.push_back(t->name+"  ·  existing project texture");
            }
            size_t retained{};
            std::map<std::pair<std::string,TextureRole>,SceneAssetRef> imported;
            std::map<std::string,std::pair<std::string,int>> captured;
            for(size_t slot=0;slot<request.sourceBindings.size();++slot)if(const auto& binding=request.sourceBindings[slot]){
                std::error_code ec;auto file=fs::canonical(binding->file,ec);
                if(ec)return Fail(ErrorCode::Io,binding->file,"Required texture source is missing.");
                auto key=Portable(file);
                TextureRecord t;t.name=Portable(file.stem());
                t.role=slot==0?TextureRole::BaseColor:slot==1?TextureRole::Normal:slot==5?TextureRole::Emissive:TextureRole::Scalar;
                t.colorSpace=(slot==0 || slot==5)?Asset::TextureColorSpace::SRGB:Asset::TextureColorSpace::Linear;
                auto found=captured.find(key);
                if(found==captured.end()){
                    t.source=out.folderUri+"/Source/"+FormatId(NewId())+"-"+Portable(file.filename());
                    if(auto copy=FileCopy(file,t.source);!copy)return copy;
                    auto decoded=PrepareProjectImage(stage,t);if(!decoded)return std::unexpected(decoded.error());
                    const auto& im=decoded->image;out.width=std::max(out.width,im.width);out.height=std::max(out.height,im.height);
                    out.sourceThumbnails.emplace_back(file,Overview(im));
                    found=captured.emplace(key,std::pair{t.source,im.sourceChannels}).first;
                    if(im.rgba.size()<=DefaultModelRequestBytes-retained){
                        retained+=im.rgba.size();out.decodedSources.emplace(t.source,std::move(*decoded));
                    }
                }
                const auto channels=found->second.second;
                if(slot>=2 && slot<=4){
                    auto ch=binding->channel;
                    if(ch<ModelTextureChannel::R || ch>ModelTextureChannel::A ||
                        (ch==ModelTextureChannel::A && channels!=2 && channels!=4) ||
                        ((ch==ModelTextureChannel::G || ch==ModelTextureChannel::B) && channels<3))
                        return Fail(ErrorCode::InvalidDocument,file,"The selected scalar channel is absent from the source image.");
                }
                auto [it,fresh]=imported.try_emplace({key,t.role});
                if(fresh){
                    const auto id=NewId();it->second={id,out.folderUri+"/Textures/"+FormatId(id)+".getexture"};
                    t.source=found->second.first;
                    if(auto w=WritePixels(t,it->second);!w)return w;
                }
                m.bindings[slot]=TextureReference{it->second,binding->channel};
            }
            for(auto& file:request.textureCandidates){
                if(cancelled.load())return Fail(ErrorCode::Conflict,{},"Import cancelled.");
                if(out.sourceThumbnails.size()>=32 || captured.contains(Portable(file)))continue;
                auto source=stage;source.file=file.parent_path()/"preview.geproject";TextureRecord t;
                t.source="project://"+Portable(file.filename());auto image=PrepareProjectImage(source,t);
                if(image)out.sourceThumbnails.emplace_back(file,Overview(image->image));
                else out.dependencies.push_back(Portable(file.filename())+"  /  unused image unavailable");
            }
            out.previewMaterial=m;
            if(auto saved=WriteMaterial(stage,out.asset.uri,m);!saved)return saved;
            out.entries.push_back({out.asset,IntakeType::Material,m.name});return {};
        }
        Result<void> Model(){
            ModelRecord record;const bool copying=request.sourceProject.has_value();
            if(copying){
                auto read=OpenModel(*request.sourceProject,request.sourceAsset.uri,Control());if(!read)return std::unexpected(read.error());
                if(read->id!=request.sourceAsset.id)return Fail(ErrorCode::Conflict,{},"Source model identity has changed.");
                record=std::move(*read);
            }else{
                auto read=PrepareModel(request.file,Control());if(!read)return std::unexpected(read.error());
                record.model=std::move(*read);
            }
            out.sourceBounds=Bounds(record.model);
            if(!copying){
                record.importScale=request.modelScale;record.convertZUp=request.convertZUp;
                if(auto r=NormalizeImport(record);!r)return r;
            }
            out.preparedBounds=Bounds(record.model);
            for(const auto& bounds:{out.sourceBounds,out.preparedBounds})for(int axis=0;axis<3;++axis){
                const auto extent=bounds[1][axis]-bounds[0][axis];
                if(!std::isfinite(extent) || extent<0)return Fail(ErrorCode::InvalidDocument,request.file,"Model bounds exceed the finite preview and authoring range.");
            }
            for(const auto& node:record.model.nodes)out.nodes.push_back({node.name,node.parent,node.meshes.size()});
            const auto priorFolder=record.uri.substr(0,record.uri.rfind('/'));
            for(const auto& src:record.model.sources){
                if(auto ok=Count(src.bytes.size());!ok)return ok;
                const auto uri=out.folderUri+"/Source/"+src.relativePath;
                auto path=File(uri);if(!path)return std::unexpected(path.error());
                std::ofstream stream(*path,std::ios::binary);stream.write(reinterpret_cast<const char*>(src.bytes.data()),src.bytes.size());stream.close();
                if(!stream)return Fail(ErrorCode::Io,*path,"Cannot stage the captured model source.");
                out.dependencies.push_back(src.relativePath+"  ·  "+std::to_string(src.bytes.size())+" bytes");
                if(!copying && !src.relativePath.starts_with(".gengine-embedded/")){
                    auto original=request.file.parent_path()/PathFromUtf8(src.relativePath);
                    std::error_code ec;auto canonical=fs::canonical(original,ec);
                    if(ec || canonical!=fs::absolute(original,ec).lexically_normal())
                        return Fail(ErrorCode::InvalidPath,original,"Linked model dependencies cannot enter a project import group.");
                    out.sourceFiles.push_back(original);out.capturedFiles.emplace_back(original,*path);
                }
                if(copying){
                    const auto old=priorFolder+"/Source/"+src.relativePath;
                    auto original=ResolveProjectUri(request.sourceProject->Root(),old);if(!original)return std::unexpected(original.error());
                    out.sourceFiles.push_back(*original);out.capturedFiles.emplace_back(*original,*path);
                    std::ifstream f(*original,std::ios::binary);
                    bool same=bool(f);std::array<char,16384> block;
                    for(size_t at=0;same && at<src.bytes.size();){
                        const auto n=std::min(block.size(),src.bytes.size()-at);
                        same=bool(f.read(block.data(),n)) && !memcmp(block.data(),src.bytes.data()+at,n);at+=n;
                    }
                    if(same && f.peek()==EOF && !f.bad())sources.emplace(old,uri);
                }
            }
            record.id=out.asset.id;record.uri=out.asset.uri;
            if(copying){
                for(auto& id:record.materialIds){
                    auto mat=CopyMaterial({id,priorFolder+"/Materials/"+FormatId(id)+".gematerial"});
                    if(!mat)return std::unexpected(mat.error());id=mat->id;
                }
                for(auto& ref:record.textureAssets){
                    auto t=CopyTexture(ref);if(!t)return std::unexpected(t.error());ref=*t;
                }
                for(auto& id:record.imageIds){
                    auto t=CopyTexture({id,priorFolder+"/Textures/"+FormatId(id)+".getexture"});
                    if(!t)return std::unexpected(t.error());id=t->id;
                }
                for(auto& [key,ref]:record.defaults){
                    auto mat=CopyMaterial(ref);if(!mat)return std::unexpected(mat.error());ref=*mat;
                    if(!ref.id)out.dependencies.push_back("Default surface  ·  installed engine reference");
                }
            }else{
                for(auto& m:record.model.materials)record.materialIds.push_back(NewId());
                for(auto& im:record.model.images)record.imageIds.push_back(NewId());
                if(auto r=WriteDependencies(stage,record,out.folderUri,out.folderUri);!r)return r;
                if (!std::in_range<std::uint32_t>(record.materialIds.size()))
                    return Fail(ErrorCode::Limit,stage.file,"Too many imported material slots.");
                for(std::uint32_t i=0;i<record.materialIds.size();++i)out.entries.push_back({ImportedMaterial(record,i),IntakeType::Material,record.model.materials[i].name});
                for(const auto& ref:record.textureAssets){
                    auto t=ReadTexture(stage,ref.uri);if(!t)return std::unexpected(t.error());
                    out.entries.push_back({ref,IntakeType::Texture,t->name,t->role});
                }
            }
            auto path=File(out.asset.uri);if(!path)return std::unexpected(path.error());
            if(auto w=WriteModel(record,*path,request.name);!w)return w;
            if(!record.defaults.empty()){
                auto w=WriteModelSettings(stage,out.asset,{},record.defaults);if(!w)return std::unexpected(w.error());
            }
            auto settings=ReadModelSettings(stage,out.asset.uri);if(!settings)return std::unexpected(settings.error());
            record.geometryKey=std::move(settings->geometryKey);
            for(const auto& mesh:record.model.meshes){out.vertices+=mesh.geometry->VertexCount();out.triangles+=mesh.geometry->IndexCount()/3;}
            out.meshes=record.model.meshes.size();out.materials=record.materialIds.size();
            out.entries.push_back({out.asset,IntakeType::Model,request.name});out.model.emplace(std::move(record));return {};
        }
    };
}
Result<std::unique_ptr<StagedAssetIntake>> StageAssetIntake(const Descriptor& p,const AssetIntakeRequest& request,const std::atomic_bool& stop)
{
    if(auto name=ValidateName(request.name);!name)return std::unexpected(name.error());
    const auto uri="project://"+request.folder+"/"+request.name;
    if(request.textureCandidates.size()>32)return Fail(ErrorCode::Limit,p.file,"A material accepts up to 32 source candidates.");
    auto dest=IntakeDestination(p,uri);if(!dest)return std::unexpected(dest.error());
    std::error_code ec;if(fs::exists(*dest,ec)||ec)return Fail(ErrorCode::Conflict,*dest,"Destination exists. Choose another name or folder.");
    auto out=std::make_unique<StagedAssetIntake>();out->owner=p;out->folderUri=uri;
    const auto id=NewId();const auto temp=p.Root()/(".asset-intake-"+FormatId(id));
    if(!fs::create_directory(temp,ec))return Fail(ErrorCode::Io,temp,"Cannot reserve a staging directory.");
    out->staging=temp;
    auto lease=IntakeLease(temp,true);
    if(!lease){fs::remove(temp,ec);return Fail(ErrorCode::Io,temp,"Cannot reserve the import transaction lease.");}
    out->stagingLease=std::move(lease);
    out->asset={id,uri+"/"+request.name+(request.type==IntakeType::Model?".gemodel":request.type==IntakeType::Texture?".getexture":request.type==IntakeType::Environment?".geenvironment":".gematerial")};
    auto stage=p;stage.file=temp/p.file.filename();
    out->previewProject=stage;
    out->meshWork.directory=request.derivedMeshes;
    IntakeWriter write{request,*out,stop,std::move(stage)};
    auto result=request.type==IntakeType::Model?write.Model():request.type==IntakeType::Texture?write.Texture():request.type==IntakeType::Environment?write.Environment():write.Material();
    if(!result)return std::unexpected(result.error());
    if(stop.load())return Fail(ErrorCode::Conflict,temp,"Import cancelled.");
    if(auto receipt=RecordIntake(*out);!receipt)return std::unexpected(receipt.error());
    return out;
}
Result<void> VerifyIntakeSources(const StagedAssetIntake& group,const std::atomic_bool& stop)
{
    std::array<char,32768> a,b;
    for(auto& [original,copy]:group.capturedFiles){
        std::ifstream left(original,std::ios::binary),right(copy,std::ios::binary);
        if(!left || !right)return Fail(ErrorCode::Io,original,"The reviewed source is unavailable. Restore it and retry.");
        do{
            if(stop.load())return Fail(ErrorCode::Conflict,original,"Import cancelled.");
            left.read(a.data(),a.size());right.read(b.data(),b.size());
            if(left.bad() || right.bad() || left.gcount()!=right.gcount() || std::memcmp(a.data(),b.data(),size_t(left.gcount())))
                return Fail(ErrorCode::Conflict,original,"Source changed since preview. Prepare a new review.");
        }while(!left.eof() && !right.eof());
    }
    return {};
}
Result<void> PublishAssetIntake(const Descriptor& current,StagedAssetIntake& group)
{
    if(current.id!=group.owner.id || current.file!=group.owner.file || group.staging.empty())
        return Fail(ErrorCode::Conflict,current.file,"The initiating project is no longer active.");
    auto real=OpenProject(current.file);
    if(!real || real->id!=current.id)return Fail(ErrorCode::Conflict,current.file,"The destination project identity has changed.");
    for(const auto& [ref,role]:group.existingTextures){
        auto texture=ReadTexture(current,ref.uri);
        if(!texture || texture->id!=ref.id || texture->role!=role)return Fail(ErrorCode::Conflict,current.file,"A referenced project texture changed. Review the material again.");
    }
    auto to=IntakeDestination(current,group.folderUri);if(!to)return std::unexpected(to.error());
    auto from=ResolveProjectUri(group.staging,group.folderUri);if(!from)return std::unexpected(from.error());
    std::error_code ec;fs::create_directories(to->parent_path(),ec);
    if(ec)return Fail(ErrorCode::Io,*to,ec.message());
    // Windows directory rename refuses an occupied destination. All descriptors and dependencies travel together.
    if(fs::exists(*to,ec)||ec)return Fail(ErrorCode::Conflict,*to,"Destination exists. Choose another name or folder.");
    fs::rename(*from,*to,ec);if(ec)return Fail(ErrorCode::Conflict,*to,"Could not publish the complete asset group: "+ec.message());
    return {};
}
