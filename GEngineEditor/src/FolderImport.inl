void ProjectContent::State::OpenFolder(const fs::path& root)
{
    if(!Writable())return;
    ImportJob j;j.origin="Folder import";j.request.folder=Destination(IntakeType::Model);
    if(history[historyAt]=="Assets")j.request.folder="Assets";
    j.request.name=Utf8(root.filename());j.folder.emplace();j.folder->root=root;
    j.detail="Waiting to scan";AddJob(std::move(j));
}
void ProjectContent::State::PollFolder()
{
    for(auto& parent:jobs)if(parent.folder){
        auto& batch=*parent.folder;
        if(parent.cancel->load())continue;
        if(batch.future.valid()){
            if(batch.future.wait_for(std::chrono::seconds(0))!=std::future_status::ready)continue;
            try{
                auto read=batch.future.get();
                if(read){
                    batch.entries=std::move(*read);
                    for(size_t i=0;i<batch.entries.size();++i){
                        auto* branch=&batch.tree;
                        for(const auto& part:batch.entries[i].relative.parent_path())branch=&branch->folders[Utf8(part)];
                        branch->files.push_back(i);
                    }
                    parent.detail=batch.entries.empty()?"The folder is empty.":"Folder scanned";}
                else {parent.detail=read.error().detail;parent.stage=JobStage::Failed;}
            }catch(const std::exception& e){parent.stage=JobStage::Failed;parent.detail=e.what();}
        }else if(parent.detail=="Waiting to scan"){
            auto task=std::make_shared<FolderImport::Task>([dir=batch.root,stop=parent.cancel]()->Result<std::vector<FolderEntry>>{
                auto fail=[&](const fs::path& p,std::string reason){return std::unexpected(Project::Error{ErrorCode::InvalidPath,p,std::move(reason)});};
                auto linked=[](const fs::path& p){auto bits=GetFileAttributesW(p.c_str());return bits==INVALID_FILE_ATTRIBUTES || (bits&FILE_ATTRIBUTE_REPARSE_POINT)!=0;};
                std::error_code ec;auto root=fs::absolute(dir,ec).lexically_normal();
                if(ec)return fail(dir,"Cannot resolve source folder.");
                for(auto p=root;p!=p.root_path();p=p.parent_path())if(linked(p))return fail(p,"The source folder passes through a link or is unavailable.");
                std::vector<FolderEntry> entries;unsigned visited{};
                for(fs::recursive_directory_iterator it(root,ec),end;it!=end && !ec;it.increment(ec)){
                    if(stop->load())return fail(root,"Scan cancelled.");
                    if(++visited>4096 || it.depth()>24)return fail(root,"Scan limit reached (4096 entries or 24 levels). Choose a smaller folder.");
                    FolderEntry row;row.relative=it->path().lexically_relative(root);
                    if(linked(it->path())){it.disable_recursion_pending();row.note="Skipped linked or inaccessible entry";}
                    else if(it->is_directory(ec)){
                        if(it->path().filename().native().starts_with(L".")){it.disable_recursion_pending();row.note="Skipped hidden staging folder";}
                        else continue;
                    }else if(it->is_regular_file(ec)){
                        auto ext=IntakeExtension(it->path());
                        if(ext==".glb" || ext==".gltf" || ext==".fbx" || ext==".obj" || ext==".gemodel")row.type=IntakeType::Model;
                        else if(ext==".png" || ext==".jpg" || ext==".jpeg" || ext==".getexture")row.type=IntakeType::Texture;
                        else if(ext==".gematerial")row.type=IntakeType::Material;
                        else row.note=ext==".bin" || ext==".mtl"?"Model sidecar / no standalone import":"Unsupported file type";
                    }else row.note="Skipped non-regular file";
                    entries.push_back(std::move(row));
                }
                if(ec)return fail(root,"Cannot complete folder scan: "+ec.message());
                std::ranges::sort(entries,{},&FolderEntry::relative);return entries;
            });
            if(thumbs.ScheduleAuthoring([task]{(*task)();},64*1024)){
                batch.future=task->get_future();parent.detail="Scanning folder";
            }
        }
        for(const auto& child:jobs)if(child.batch==parent.serial && child.batchIndex<batch.entries.size()){
            auto& row=batch.entries[child.batchIndex];
            if(row.job==child.serial && (row.stage!=child.stage || row.note!=child.detail)){row.stage=child.stage;row.note=child.detail;}
        }
    }
}
void ProjectContent::State::DrawFolder(ImportJob& parent,bool editing)
{
    auto& b=*parent.folder;
    D::Header("Import folder",doc.Project().name.c_str(),D::Icon::Folder);
    const float height=std::max(E::Px(60),ImGui::GetContentRegionAvail().y-D::ButtonHeight(D::ButtonKind::Primary)-E::Px(27));
    auto stateText=[](const FolderEntry& row){
        if(!row.dependencyOwners.empty())return "Dependency";
        if(!row.type || row.skipped)return "Skipped";
        return JobNames[int(row.stage)];
    };
    auto row=b.selected<b.entries.size()?&b.entries[b.selected]:nullptr;
    ImportPanes({"Source tree","Dependency review","Batch settings"},parent.compactPane,height,[&](int pane){
        if(pane==0){
            D::Label(parent.request.name.c_str(),D::Type::Semibold);
            auto branch=[&](auto&& self,const FolderImport::Branch& tree,int depth)->void{
                for(const auto& [name,child]:tree.folders){
                    ImGui::SetNextItemOpen(depth<2,ImGuiCond_Once);
                    if(ImGui::TreeNodeEx(name.c_str(),ImGuiTreeNodeFlags_SpanAvailWidth)){self(self,child,depth+1);ImGui::TreePop();}
                }
                ImGuiListClipper clip;clip.Begin(int(tree.files.size()));
                while(clip.Step())for(int n=clip.DisplayStart;n<clip.DisplayEnd;++n){
                    auto i=tree.files[n];const auto& entry=b.entries[i];
                    ImGui::PushID(int(i));auto file=Utf8(entry.relative.filename());
                    if(ImGui::Selectable(file.c_str(),i==b.selected))b.selected=i;
                    if(ImGui::IsItemHovered())ImGui::SetTooltip("%s  /  %s",Utf8(entry.relative).c_str(),stateText(entry));
                    ImGui::PopID();
                }
            };
            branch(branch,b.tree,0);
        }else if(pane==1){
            if(!row){ImGui::TextWrapped("%s",parent.detail.c_str());return;}
            D::Label(Utf8(row->relative.filename()).c_str(),D::Type::PanelHeading);
            ImGui::TextDisabled("%s   /   %s",row->type?IntakeNames[int(*row->type)]:"Supporting file",stateText(*row));ImGui::TextWrapped("%s",row->note.c_str());
            ImGui::TextWrapped("Project destination   %s/%s",parent.request.folder.c_str(),Utf8(row->relative.parent_path()/row->relative.stem()).c_str());
            if(row->job){
                if(auto it=std::ranges::find(jobs,row->job,&ImportJob::serial);it!=jobs.end() && it->prepared)
                    for(auto& dep:it->prepared->dependencies)ImGui::TextWrapped("%s",dep.c_str());
            }
            ImGui::Spacing();ImGui::TextWrapped("Models capture their declared sidecars. Review model groups before independent textures. Each group publishes together.");
        }else{
            ImGui::TextWrapped("%s",Utf8(b.root).c_str());
            {E::PropertyRow field("Project folder");ImGui::InputText("##folder",&parent.request.folder);}
            std::array<size_t,7> count{};
            for(const auto& entry:b.entries){
                if(!entry.dependencyOwners.empty())++count[6];
                else if(!entry.type || entry.skipped)++count[2];
                else if(entry.stage==JobStage::Completed)++count[0];
                else if(entry.stage==JobStage::Failed)++count[1];
                else if(entry.stage==JobStage::Cancelled)++count[3];
                else if(entry.stage==JobStage::Review)++count[4];else ++count[5];
            }
            ImGui::TextWrapped("%zu published   %zu failed   %zu skipped   %zu cancelled   %zu ready   %zu pending   %zu dependencies",
                count[0],count[1],count[2],count[3],count[4],count[5],count[6]);
            ImGui::TextDisabled("16 active jobs per project");
        }
    });
    ImGui::Separator();
    auto prepare=[&](FolderEntry& entry){
        if(!entry.type || !entry.dependencyOwners.empty() || entry.stage==JobStage::Completed)return;
        if(auto it=std::ranges::find(jobs,entry.job,&ImportJob::serial);entry.job && it!=jobs.end()){ShowJob(int(it-jobs.begin()));return;}
        ImportJob child;child.batch=parent.serial;child.batchIndex=b.selected;child.origin="Folder / "+parent.request.name;child.request.file=b.root/entry.relative;
        child.request.folder=Utf8(PathFromUtf8(parent.request.folder)/entry.relative.parent_path());
        if(child.request.folder.ends_with('/'))child.request.folder.pop_back();
        child.request.name=Utf8(entry.relative.stem());child.request.type=*entry.type;
        child.stage=JobStage::Queued;const auto id=nextJob+1;entry.job=id;AddJob(std::move(child));
        // Adding a job can move the parent. Reacquire by serial on the next frame.
    };
    const bool available=!parent.cancel->load() && row && !row->skipped && row->type && row->dependencyOwners.empty() && row->stage!=JobStage::Completed;
    ImGui::BeginDisabled(!editing || !available);
    bool inspect=D::Button(row && row->job?"Review group":"Prepare group",D::ButtonKind::Primary);
    ImGui::EndDisabled();
    if(inspect){prepare(*row);return;}
    NextImportControl("Prepare batch");
    if(!parent.cancel->load() && editing && D::Button("Prepare batch",D::ButtonKind::Compact)){
        const auto parentId=parent.serial;
        const auto pendingModel=[](const FolderEntry& e){
            return e.type==IntakeType::Model && e.dependencyOwners.empty() && e.stage!=JobStage::Cancelled && e.stage!=JobStage::Completed && e.stage!=JobStage::Review;
        };
        const bool modelsFirst=std::ranges::any_of(b.entries,pendingModel);
        const auto dir=b.root;const auto destination=parent.request.folder;
        std::vector<std::pair<size_t,ImportJob>> next;
        const auto occupied=std::ranges::count_if(jobs,[](auto& j){return !IsTerminal(unsigned(j.stage));});
        for(size_t n=0;n<b.entries.size() && next.size()+occupied<16;++n){
            const auto& entry=b.entries[n];
            if(entry.job || entry.stage!=JobStage::Draft || !entry.dependencyOwners.empty() || !entry.type || (modelsFirst && entry.type!=IntakeType::Model))continue;
            ImportJob child;child.batch=parentId;child.batchIndex=n;child.origin="Folder / "+parent.request.name;
            child.request.folder=destination;
            if(!entry.relative.parent_path().empty())child.request.folder+="/"+Utf8(entry.relative.parent_path());
            child.request.file=dir/entry.relative;child.request.name=Utf8(entry.relative.stem());
            child.request.type=*entry.type;child.stage=JobStage::Queued;next.emplace_back(n,std::move(child));
        }
        if(next.empty())parent.detail="Finish or skip the current groups before preparing another partition.";
        for(auto& [index,child]:next){
            auto it=std::ranges::find(jobs,parentId,&ImportJob::serial);
            it->folder->entries[index].job=nextJob+1;AddJob(std::move(child));
        }
        auto current=std::ranges::find(jobs,parentId,&ImportJob::serial);ShowJob(int(current-jobs.begin()));return;
    }
    NextImportControl("Publish ready");ImGui::BeginDisabled(!editing || !std::ranges::any_of(jobs,[&](auto& j){return j.batch==parent.serial && j.stage==JobStage::Review && (j.request.type!=IntakeType::Material || j.mappingConfirmed);}));
    if(D::Button("Publish ready"))for(auto& child:jobs)if(child.batch==parent.serial && child.stage==JobStage::Review)Publish(child);
    ImGui::EndDisabled();
    if(!parent.cancel->load() && row && row->type && row->dependencyOwners.empty() && (!row->job || row->stage==JobStage::Failed || row->stage==JobStage::Cancelled)){
        NextImportControl("Skip group");if(D::Button(row->skipped?"Restore group":"Skip group")){
            row->skipped=!row->skipped;
            row->stage=row->skipped?JobStage::Cancelled:JobStage::Draft;
            if(auto child=std::ranges::find(jobs,row->job,&ImportJob::serial);child!=jobs.end()){ReleaseDependencies(*child);child->stage=JobStage::Cancelled;}
            row->job=0;
        }
    }
    NextImportControl("Return");if(D::Button("Return"))RestoreWorkspace(parent.returnTo);
    if(!parent.cancel->load()){
        NextImportControl("Cancel batch");
        if(D::Button("Cancel batch")){
            parent.cancel->store(true);parent.stage=JobStage::Cancelled;parent.detail="Batch cancelled. Published groups retained.";
            for(auto& child:jobs)if(child.batch==parent.serial && !IsTerminal(unsigned(child.stage))){
                child.cancel->store(true);ReleaseDependencies(child);
                if(child.stage!=JobStage::Preparing && child.stage!=JobStage::Verifying){ResetReview(child);child.stage=JobStage::Cancelled;}
            }
            for(auto& entry:b.entries)if(entry.type && !entry.skipped && entry.dependencyOwners.empty() && entry.stage!=JobStage::Completed)entry.stage=JobStage::Cancelled;
            RestoreWorkspace(parent.returnTo);
        }
    }
}

