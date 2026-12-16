void ProjectContent::State::ResetReview(ImportJob& job)
{
    if(!job.prepared)return;
    auto& group=*job.prepared;
    if(job.request.type==IntakeType::Model){
        releaseModel=true;
        auto& pending=doc.ModelAssets().pendingImport;
        if(pending && pending->id==group.asset.id)pending.reset();
    }
    if(job.request.type==IntakeType::Material)releaseStudio=true;
    thumbs.Invalidate(group.asset);
    job.viewFrame=-2;job.mappingConfirmed=job.verified=job.returnWhenPublished=job.imageFailed=false;job.renderItem.reset();retiringImports.push_back(std::move(job.prepared));
}
void ProjectContent::State::ReviewImage::Upload(const ModelImage& image,int mode)
{
    if(failed || (complete && channel==mode))return;
    // This inspection image is private to the viewer. Swizzles never change a project texture.
    if(!name)glGenTextures(1,&name);
    if(!name){failed=true;return;}
    GLint binding{},unpack{},stride{},alignment{},skipX{},skipY{};
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&binding);glBindTexture(GL_TEXTURE_2D,name);
    if(!complete){
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        glGetIntegerv(GL_UNPACK_ROW_LENGTH,&stride);glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);
        glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&skipX);glGetIntegerv(GL_UNPACK_SKIP_ROWS,&skipY);
        glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_ALIGNMENT,1);glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);glPixelStorei(GL_UNPACK_SKIP_ROWS,0);
        if(!rows){
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,image.width,image.height,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
            GLint allocatedWidth{},allocatedHeight{};
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&allocatedWidth);
            glGetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&allocatedHeight);
            failed=allocatedWidth!=image.width || allocatedHeight!=image.height;
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        }
        const size_t bytes=size_t(image.width)*4;
        const auto count=std::min(image.height-rows,std::max(1,int(512*1024/bytes)));
        if(!failed && count>0)glTexSubImage2D(GL_TEXTURE_2D,0,0,rows,image.width,count,GL_RGBA,GL_UNSIGNED_BYTE,image.rgba.data()+size_t(rows)*bytes);
        rows+=count;complete=!failed && rows==image.height;
        glPixelStorei(GL_UNPACK_SKIP_PIXELS,skipX);glPixelStorei(GL_UNPACK_SKIP_ROWS,skipY);glPixelStorei(GL_UNPACK_ROW_LENGTH,stride);glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack);
    }
    if(channel!=mode){
        constexpr GLint single[]{GL_RED,GL_GREEN,GL_BLUE,GL_ALPHA};
        GLint rgba[]{GL_RED,GL_GREEN,GL_BLUE,mode==0?GL_ALPHA:GL_ONE};
        if(mode>=2)rgba[0]=rgba[1]=rgba[2]=single[mode-2];
        glTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_SWIZZLE_RGBA,rgba);channel=mode;
    }
    glBindTexture(GL_TEXTURE_2D,binding);
}
void ProjectContent::State::RenderImport(MousePickFrameBuffer& picking,PointShadowFrameBuffer& point,CascadeShadowFrameBuffer& sun)
{
    if(currentJob<0 || currentJob>=int(jobs.size()))return;
    auto& j=jobs[currentJob];
    if(j.stage!=JobStage::Review || !j.prepared || j.viewFrame<ImGui::GetFrameCount()-1)return;
    auto& group=*j.prepared;
    if(j.request.type==IntakeType::Environment)return;
    if(imageOwner!=group.asset.id){reviewImages={};imageOwner=group.asset.id;}
    auto prepareImage=[&](size_t i,const ModelImage& image,int mode){
        if(!reviewImages[i])reviewImages[i]=std::make_unique<ReviewImage>();
        reviewImages[i]->Upload(image,mode);
    };
    if(group.previewImage){
        prepareImage(0,*group.previewImage,j.imageChannel);
        if(reviewImages[0]->failed && !j.imageFailed){j.imageFailed=true;j.detail="The current GPU could not allocate the original image size. Edit settings or cancel.";}
        return;
    }
    for(size_t i=0;i<group.sourceThumbnails.size();++i)if(!reviewImages[i+1] || !reviewImages[i+1]->complete){
        prepareImage(i+1,group.sourceThumbnails[i].second,0);break;
    }
    if(!j.renderItem)j.renderItem.emplace(Item{group.asset,AssetType(j.request.type),j.request.name,0,{},{},&group.previewProject,j.prepared});
    const auto& item=*j.renderItem;
    if(j.request.type==IntakeType::Model){
        thumbs.RenderModel(item,j.modelView,picking,point,sun);
    }else if(group.previewMaterial)thumbs.RenderDraft(item,*group.previewMaterial,group.asset.id,j.modelView.camera,picking,point,sun);
}
void ProjectContent::State::DrawImportStudio(ImportJob& j)
{
    auto& view=j.modelView.camera;
    const bool model=j.request.type==IntakeType::Model;
    if(D::Button("Frame",D::ButtonKind::Compact)){view.azimuth=.45f;view.elevation=.19f;view.distance=1;}
    NextImportControl("Preview settings");StudioSettings(view.environment);
    if(model){NextImportControl("Bounds");if(ImGui::Checkbox("Bounds",&j.includeBounds)){j.modelView.bounds=j.includeBounds;++j.modelView.revision;}}
    auto size=ImGui::GetContentRegionAvail();size.x=std::max(1.f,size.x);size.y=std::max(E::Px(48),size.y-E::Px(26));
    auto a=ImGui::GetCursorScreenPos();ImVec2 b{a.x+size.x,a.y+size.y};
    const auto dpi=ImGui::GetIO().DisplayFramebufferScale;auto factor=std::min(1.f,1536.f/std::max(size.x*dpi.x,size.y*dpi.y));
    auto dimension=[&](float value){return std::clamp(int(std::ceil(value*factor/16))*16,32,1536);};
    view.width=dimension(size.x*dpi.x);view.pixels=dimension(size.y*dpi.y);
    ImGui::InvisibleButton("Orbit import preview",size);
    if(ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)){
        const auto d=ImGui::GetIO().MouseDelta;view.azimuth-=d.x*.009f/D::DisplayScale();
        view.elevation=std::clamp(view.elevation+d.y*.009f/D::DisplayScale(),-1.48f,1.48f);
    }
    if(ImGui::IsItemHovered())view.distance=std::clamp(view.distance*std::pow(.91f,ImGui::GetIO().MouseWheel),.4f,5.f);
    ImGui::GetWindowDrawList()->AddRectFilled(a,b,IM_COL32(38,43,51,255));
    if(j.stage==JobStage::Review && j.prepared){
        if(j.viewFrame>=ImGui::GetFrameCount()-1){
            if(model)thumbs.DrawModel(a,b,&j.prepared->asset);else thumbs.DrawDraft(a,b,&j.prepared->asset);
        }
        j.viewFrame=ImGui::GetFrameCount();
        const auto& status=model?thumbs.ModelStatus():thumbs.DraftStatus();
        ImGui::TextWrapped("%s",status.empty()?"Drag to orbit  /  Wheel to zoom":status.c_str());
    }else ImGui::TextDisabled("Prepare the model to preview it.");
    if(model && (j.stage==JobStage::Queued || j.stage==JobStage::Preparing || j.stage==JobStage::Review)){
        auto tasks=j.renderItem ? thumbs.ImportPreviewTasks(*j.renderItem) :
            std::vector{PreparationStep("Geometry",j.stage==JobStage::Queued ? TaskState::Queued : TaskState::Running)};
        const auto* error=j.renderItem?thumbs.Error(*j.renderItem):"";
        if(!tasks.empty() || *error){
            auto progress=PreparationStep(j.request.name.c_str(),*error ? TaskState::Failed : TaskState::Running);
            progress.progress.cancelable=true;
            progress.cancel=[&j]{j.cancelPreview=true;};
            progress.detail=*error ? "Edit settings to prepare again." :
                j.stage==JobStage::Review ? "Unpublished model" : "Reading the source model";
            progress.diagnostic=*error ? error : std::format("Mesh cache   {} / {}\nDrag to orbit, wheel to zoom.",j.meshHits,j.meshRequests);
            DrawPreparationOverlay(a,b,progress,tasks,j.previewDetails);
        }
    }
}
void ProjectContent::State::DrawTextureInspector(ImportJob& j)
{
    if(!j.prepared || !j.prepared->previewImage){ImGui::TextWrapped("Prepare the image to preview it.");return;}
    const auto& image=*j.prepared->previewImage;const int channels=image.sourceChannels;
    constexpr std::array labels{"RGBA","RGB","R","G","B","A"};
    for(int n=0;n<6;++n){
        NextImportControl(labels[n]);
        const bool available=(n==0 || n==5)?(channels==2 || channels==4):n==1 || n==2 || channels>=3;
        ImGui::BeginDisabled(!available);
        if(D::Button(labels[n],D::ButtonKind::Toggle,{},j.imageChannel==n))j.imageChannel=n;
        ImGui::EndDisabled();
    }
    if(D::Button("Fit",D::ButtonKind::Compact)){j.imageZoom=0;j.imagePan={};}
    NextImportControl("100%");if(D::Button("100%",D::ButtonKind::Compact)){j.imageZoom=1;j.imagePan={};}
    const auto area=ImGui::GetContentRegionAvail(),a=ImGui::GetCursorScreenPos();const ImVec2 b{a.x+area.x,a.y+std::max(1.f,area.y-E::Px(25))};
    if(b.x<=a.x)return;
    ImGui::InvisibleButton("Pan image",{b.x-a.x,b.y-a.y});
    float density=std::max(.25f,ImGui::GetIO().DisplayFramebufferScale.x);
    const float fit=std::min((b.x-a.x)*density/image.width,(b.y-a.y)*density/image.height);
    float zoom=j.imageZoom>0?j.imageZoom:fit;
    if(ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel)j.imageZoom=zoom=std::clamp(zoom*std::pow(1.18f,ImGui::GetIO().MouseWheel),.025f,16.f);
    if(ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left)){
        auto d=ImGui::GetIO().MouseDelta;j.imagePan.x+=d.x;j.imagePan.y+=d.y;
    }
    float w=image.width*zoom/density,h=image.height*zoom/density;
    j.imagePan.x=std::clamp(j.imagePan.x,-w*.5f,w*.5f);j.imagePan.y=std::clamp(j.imagePan.y,-h*.5f,h*.5f);
    ImVec2 c{(a.x+b.x-w)*.5f+j.imagePan.x,(a.y+b.y-h)*.5f+j.imagePan.y},d{c.x+w,c.y+h};
    auto* draw=ImGui::GetWindowDrawList();draw->PushClipRect(a,b,true);draw->AddRectFilled(a,b,IM_COL32(34,38,45,255));
    if(j.imageChannel==0 && (channels==2 || channels==4)){
        const float step=E::Px(15);ImVec2 lo{std::max(c.x,a.x),std::max(c.y,a.y)},hi{std::min(d.x,b.x),std::min(d.y,b.y)};
        draw->AddRectFilled(lo,hi,IM_COL32(80,85,91,255));
        for(int y=0;lo.y+y*step<hi.y;++y)for(int x=y%2;lo.x+x*step<hi.x;x+=2)
            draw->AddRectFilled({lo.x+x*step,lo.y+y*step},{std::min(hi.x,lo.x+(x+1)*step),std::min(hi.y,lo.y+(y+1)*step)},IM_COL32(109,114,121,255));
    }
    if(imageOwner==j.prepared->asset.id && reviewImages[0] && reviewImages[0]->complete)
        draw->AddImage((ImTextureID)(uintptr_t)reviewImages[0]->name,c,d);
    draw->PopClipRect();j.viewFrame=ImGui::GetFrameCount();
    ImGui::Text("%d x %d   /   %d source channels   /   %.0f%%",image.width,image.height,channels,zoom*100);
}
void ProjectContent::State::OpenTextureSet()
{
    auto files=BrowseAssetFiles(PickerKind::Texture,doc.Project().Root(),diagnostic);
    if(files.empty())return;
    if(files.size()>32){diagnostic="Choose up to 32 candidate images per material.";return;}
    ImportJob j;j.request.type=IntakeType::Material;j.request.folder=Destination(IntakeType::Material);
    j.origin="PBR texture set";j.request.name=Utf8(files.front().parent_path().filename())+" Material";
    j.candidates=std::move(files);
    auto suggest=[&](size_t slot,const fs::path& f,ModelTextureChannel ch){
        auto& b=j.request.sourceBindings[slot];
        if(j.ambiguous[slot])return;
        if(b){b.reset();j.ambiguous[slot]=true;}else b=AssetIntakeRequest::SourceBinding{f,ch};
    };
    using C=ModelTextureChannel;
    for(auto& f:j.candidates){
        auto stem=Utf8(f.stem());std::ranges::transform(stem,stem.begin(),[](unsigned char c){return char(std::tolower(c));});
        // Only explicit, delimited semantic tokens propose a binding. Unknown packings stay unassigned.
        for(char& c:stem)if(c=='-' || c=='.' || c==' ')c='_';
        stem="_"+stem+"_";
        auto token=[&](std::string_view word){return stem.find("_"+std::string(word)+"_")!=std::string::npos;};
        if(token("orm") || token("occlusionroughnessmetallic")){suggest(2,f,C::B);suggest(3,f,C::G);suggest(4,f,C::R);}
        else if(token("basecolor") || token("albedo") || token("base_color") || token("diffuse"))suggest(0,f,C::RGBA);
        else if(token("normal") || token("normalgl") || token("normaldx")){
            suggest(1,f,C::RGB);
            if(token("normalgl"))j.request.material.factors.normalConvention=static_cast<decltype(j.request.material.factors.normalConvention)>(1);
        }
        else if(token("metallic") || token("metalness"))suggest(2,f,C::R);
        else if(token("roughness"))suggest(3,f,C::R);
        else if(token("ao") || token("occlusion"))suggest(4,f,C::R);
        else if(token("emission") || token("emissive"))suggest(5,f,C::RGB);
    }
    if(j.request.sourceBindings[2])j.request.material.factors.metallic=1.f;
    if(j.request.sourceBindings[5])j.request.material.factors.emissive={1,1,1};
    AddJob(std::move(j));
}

