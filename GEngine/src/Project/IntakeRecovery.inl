// A lease is exclusive for the transaction lifetime. Recovery never follows directory links.
namespace {
    constexpr auto LeaseFile=".gengine-import.lock", InventoryFile=".gengine-import.files";
    bool PlainPath(const fs::path& p){
        auto flags=GetFileAttributesW(p.c_str());
        return flags!=INVALID_FILE_ATTRIBUTES && !(flags&FILE_ATTRIBUTE_REPARSE_POINT);
    }
    std::shared_ptr<void> IntakeLease(const fs::path& dir,bool create){
        auto h=CreateFileW((dir/LeaseFile).c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,
            create?CREATE_NEW:OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        return h==INVALID_HANDLE_VALUE?std::shared_ptr<void>{}:std::shared_ptr<void>(h,[](void* v){CloseHandle(v);});
    }
    bool OwnIntakeRoot(const Descriptor& owner,const fs::path& path){
        std::error_code ec;const auto name=Portable(path.filename());
        return !owner.installedView && path.parent_path()==owner.Root() && name.starts_with(".asset-intake-") &&
            name.size()==30 && bool(ParseId(std::string_view(name).substr(14),path)) && PlainPath(path) && fs::is_directory(path,ec);
    }
    struct IntakeInventory {std::map<std::string,std::pair<uintmax_t,int64_t>> files;std::vector<fs::path> dirs;};
    Result<IntakeInventory> ListIntake(const fs::path& root){
        IntakeInventory inv;std::error_code ec;unsigned count{};
        for(fs::recursive_directory_iterator it(root,ec),end;!ec && it!=end;it.increment(ec)){
            const auto p=it->path();const auto rel=Portable(p.lexically_relative(root));
            if(!PlainPath(p) || it.depth()>32 || ++count>16384)return Fail(ErrorCode::InvalidPath,p,"Unverified or linked staging contents. Retained.");
            if(it->is_directory(ec)){inv.dirs.push_back(p);continue;}
            if(!it->is_regular_file(ec) || ec)return Fail(ErrorCode::InvalidPath,p,"Non-regular staging entry. Retained.");
            if(rel==LeaseFile || rel==InventoryFile)continue;
            auto bytes=it->file_size(ec);if(ec)break;
            auto mtime=it->last_write_time(ec);if(ec)break;
            inv.files.emplace(rel,std::pair{bytes,int64_t(mtime.time_since_epoch().count())});
        }
        if(ec)return Fail(ErrorCode::Io,root,ec.message());return inv;
    }
    Result<void> RecordIntake(StagedAssetIntake& group){
        auto listed=ListIntake(group.staging);if(!listed)return std::unexpected(listed.error());
        std::set<std::string> names;
        for(const auto& f:group.writtenFiles)names.insert(Portable(f.lexically_relative(group.staging)));
        for(const auto& e:group.entries)names.insert(e.ref.uri.substr(10));
        for(const auto& [rel,stamp]:listed->files)if(!names.contains(rel))
            return Fail(ErrorCode::Conflict,group.staging,"Unrecognized staging file. Group retained for inspection.");
        std::ofstream f(group.staging/InventoryFile,std::ios::binary);
        f<<"GEngine.AssetIntake/1 "<<FormatId(group.owner.id)<<" "<<FormatId(group.asset.id)<<"\n";
        for(auto& [rel,stamp]:listed->files)f<<std::quoted(rel)<<" "<<stamp.first<<" "<<stamp.second<<"\n";
        for(auto& p:listed->dirs)f<<std::quoted(Portable(p.lexically_relative(group.staging))+"/")<<" 0 0\n";
        f.close();if(!f)return Fail(ErrorCode::Io,group.staging,"Could not record the staged dependency inventory.");
        return {};
    }
    Result<IntakeInventory> VerifiedIntake(const Descriptor& p,const fs::path& dir){
        auto bad=[&](){return Fail(ErrorCode::Conflict,dir,"Ownership or contents cannot be verified. Retained.");};
        if(!OwnIntakeRoot(p,dir) || !PlainPath(dir/InventoryFile) || !PlainPath(dir/LeaseFile))return bad();
        std::error_code ec;if(fs::file_size(dir/InventoryFile,ec)>4*1024*1024 || ec)return bad();
        std::ifstream f(dir/InventoryFile,std::ios::binary);
        std::string format,owner,id;
        if(!(f>>format>>owner>>id) || format!="GEngine.AssetIntake/1" || owner!=FormatId(p.id) ||
           Portable(dir.filename())!=".asset-intake-"+id)return bad();
        auto inv=ListIntake(dir);if(!inv)return inv;
        auto remaining=inv->files;std::set<std::string> dirs;
        for(const auto& d:inv->dirs)dirs.insert(Portable(d.lexically_relative(dir))+"/");
        std::string name;uintmax_t bytes;int64_t stamp;
        while(f>>std::ws && f.peek()!=EOF){
            if(!(f>>std::quoted(name)>>bytes>>stamp))return bad();
            if(name.ends_with("/")){if(!dirs.erase(name))return bad();continue;}
            auto it=remaining.find(name);
            if(it==remaining.end() || it->second!=std::pair{bytes,stamp})return bad();
            remaining.erase(it);
        }
        if(!remaining.empty() || !dirs.empty())return bad();return inv;
    }
    void CleanIntake(const fs::path& dir,const IntakeInventory& inv,std::shared_ptr<void>& lease){
        // Validate the open handle as well as the inventoried path. A link or replacement
        // introduced between discovery and removal must not redirect deletion.
        auto remove=[&](const fs::path& path,bool directory,const std::pair<uintmax_t,int64_t>* stamp=nullptr){
            auto h=CreateFileW(path.c_str(),FILE_READ_ATTRIBUTES|DELETE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                FILE_FLAG_OPEN_REPARSE_POINT|(directory?FILE_FLAG_BACKUP_SEMANTICS:0),nullptr);
            if(h==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND;
            std::shared_ptr<void> guard(h,[](void* v){CloseHandle(v);});
            BY_HANDLE_FILE_INFORMATION info{};
            if(!GetFileInformationByHandle(h,&info) || info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)return false;
            if(bool(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)!=directory)return false;
            if(stamp){
                const uint64_t size=(uint64_t(info.nFileSizeHigh)<<32)|info.nFileSizeLow;
                const uint64_t time=(uint64_t(info.ftLastWriteTime.dwHighDateTime)<<32)|info.ftLastWriteTime.dwLowDateTime;
                if(size!=stamp->first || time!=uint64_t(stamp->second))return false;
            }
            const auto required=GetFinalPathNameByHandleW(h,nullptr,0,FILE_NAME_NORMALIZED);
            if(!required)return false;std::wstring actual(required,L'\0');
            const auto count=GetFinalPathNameByHandleW(h,actual.data(),required,FILE_NAME_NORMALIZED);
            if(!count || count>=required)return false;actual.resize(count);
            if(actual.starts_with(LR"(\\?\UNC\)"))actual=LR"(\\)"+actual.substr(8);
            else if(actual.starts_with(LR"(\\?\)"))actual.erase(0,4);
            if(_wcsicmp(actual.c_str(),path.lexically_normal().c_str())!=0)return false;
            FILE_DISPOSITION_INFO disposition{TRUE};
            return SetFileInformationByHandle(h,FileDispositionInfo,&disposition,sizeof(disposition))!=0;
        };
        for(const auto& [file,stamp]:inv.files)if(!remove(dir/PathFromUtf8(file),false,&stamp))return;
        for(auto it=inv.dirs.rbegin();it!=inv.dirs.rend();++it)if(!remove(*it,true))return;
        if(!remove(dir/InventoryFile,false))return;
        lease.reset();if(remove(dir/LeaseFile,false))remove(dir,true);
    }
}
StagedAssetIntake::~StagedAssetIntake(){
    if(!stagingLease || !OwnIntakeRoot(owner,staging))return;
    try{
        if(auto inv=VerifiedIntake(owner,staging);inv){CleanIntake(staging,*inv,stagingLease);return;}
        // After atomic publication or a failed write only remove our known files and empty directories.
        auto actual=ListIntake(staging);if(!actual)return;
        std::set<std::string> ours;
        for(auto& f:writtenFiles)ours.insert(Portable(f.lexically_relative(staging)));
        for(auto& e:entries)ours.insert(e.ref.uri.substr(10));
        if(std::ranges::any_of(actual->files,[&](auto& f){return !ours.contains(f.first);}))return;
        if(!actual->files.empty() && fs::exists(staging/InventoryFile))return;
        std::set<fs::path> allowedDirs;
        for(auto& rel:ours){
            auto parent=(staging/PathFromUtf8(rel)).parent_path();
            while(parent!=staging && parent!=parent.root_path()){allowedDirs.insert(parent);parent=parent.parent_path();}
        }
        if(std::ranges::any_of(actual->dirs,[&](const fs::path& d){return !allowedDirs.contains(d);}))return;
        CleanIntake(staging,*actual,stagingLease);
    }catch(const fs::filesystem_error&){}
}
std::vector<IntakeRecovery> InspectIntakeRecovery(const Descriptor& p){
    std::vector<IntakeRecovery> rows;std::error_code ec;
    for(fs::directory_iterator it(p.Root(),ec),end;it!=end && !ec && rows.size()<64;it.increment(ec)){
        auto path=it->path();if(!Portable(path.filename()).starts_with(".asset-intake-"))continue;
        IntakeRecovery row{path,"Unknown ownership. Retained."};
        if(OwnIntakeRoot(p,path) && PlainPath(path/LeaseFile)){
            auto lock=IntakeLease(path,false);
            if(!lock)row.status="Active or unavailable. Retained.";
            else if(auto check=VerifiedIntake(p,path);check){row.status="Abandoned unpublished import";row.removable=true;}
        }
        rows.push_back(std::move(row));
    }
    return rows;
}
Result<void> RemoveAbandonedIntake(const Descriptor& p,const fs::path& dir){
    auto real=OpenProject(p.file);
    if(!real || real->id!=p.id || !OwnIntakeRoot(p,dir) || !PlainPath(dir/LeaseFile))
        return Fail(ErrorCode::Conflict,dir,"Project or staging ownership changed.");
    auto lock=IntakeLease(dir,false);if(!lock)return Fail(ErrorCode::Conflict,dir,"The transaction is in use.");
    auto inv=VerifiedIntake(p,dir);if(!inv)return std::unexpected(inv.error());
    CleanIntake(dir,*inv,lock);std::error_code ec;
    if(fs::exists(dir,ec) || ec)return Fail(ErrorCode::Io,dir,"Some staging contents were retained.");
    return {};
}

