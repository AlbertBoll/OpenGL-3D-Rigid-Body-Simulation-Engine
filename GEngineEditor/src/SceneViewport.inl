// ProjectEditorHost's ordinary scene panels. These observation cameras never enter the document.
namespace
{
    enum class ViewDirection { Free, Front, FrontRight, Right, BackRight, Back, BackLeft, Left, FrontLeft, Top, Bottom, Elevated };
    constexpr std::array directionNames{"Free View","Front","Front Right","Right","Back Right","Back","Back Left","Left","Front Left","Top","Bottom","Elevated Diagonal"};
    constexpr std::array viewTitles{"Viewport 1###SceneView0","Viewport 2###SceneView1","Viewport 3###SceneView2","Viewport 4###SceneView3"};
    constexpr std::array layoutNames{"Single View","Two Views","Three Views","Four Views","Custom Docking"};
    enum class ViewUpdates { Adaptive, OnDemand, AllLive };
    constexpr std::array updateNames{"Adaptive","On Demand","All Live"};
    using Projection=Component::CameraProjection;
    constexpr float defaultOrbitDistance=10.f;
    enum class CameraAction { ToggleProjection, RestorePrevious };
    using CameraCommand = std::variant<ViewDirection, Projection, CameraAction>;
    enum CameraModifiers : unsigned { CameraShift=1, CameraCtrl=2, CameraAlt=4 };
    struct CameraBinding {
        CameraCommand command;
        SDL_Scancode keypad;
        unsigned modifiers;
        SDL_Scancode numberRow;
        const char* numpadLabel;
        const char* standardLabel;
        unsigned numberRowExtraModifiers{};
    };
    constexpr CameraBinding cameraBindings[]{
        {ViewDirection::Front,      SDL_SCANCODE_KP_1,0,           SDL_SCANCODE_1,"Num 1","Ctrl+Alt+1"},
        {ViewDirection::FrontRight, SDL_SCANCODE_KP_6,0,           SDL_SCANCODE_3,"Num 6","Ctrl+Alt+Shift+3",CameraShift},
        {ViewDirection::Right,      SDL_SCANCODE_KP_3,0,           SDL_SCANCODE_3,"Num 3","Ctrl+Alt+3"},
        {ViewDirection::BackRight,  SDL_SCANCODE_KP_6,CameraCtrl,  SDL_SCANCODE_9,"Ctrl+Num 6","Ctrl+Alt+Shift+9",CameraShift},
        {ViewDirection::Back,       SDL_SCANCODE_KP_1,CameraCtrl,  SDL_SCANCODE_2,"Ctrl+Num 1","Ctrl+Alt+2"},
        {ViewDirection::BackLeft,   SDL_SCANCODE_KP_4,CameraCtrl,  SDL_SCANCODE_7,"Ctrl+Num 4","Ctrl+Alt+Shift+7",CameraShift},
        {ViewDirection::Left,       SDL_SCANCODE_KP_3,CameraCtrl,  SDL_SCANCODE_4,"Ctrl+Num 3","Ctrl+Alt+4"},
        {ViewDirection::FrontLeft,  SDL_SCANCODE_KP_4,0,           SDL_SCANCODE_1,"Num 4","Ctrl+Alt+Shift+1",CameraShift},
        {ViewDirection::Top,        SDL_SCANCODE_KP_7,0,           SDL_SCANCODE_7,"Num 7","Ctrl+Alt+7"},
        {ViewDirection::Bottom,     SDL_SCANCODE_KP_7,CameraCtrl,  SDL_SCANCODE_8,"Ctrl+Num 7","Ctrl+Alt+8"},
        {ViewDirection::Elevated,   SDL_SCANCODE_KP_9,0,           SDL_SCANCODE_9,"Num 9","Ctrl+Alt+9"},
        {CameraAction::ToggleProjection,SDL_SCANCODE_KP_5,0,       SDL_SCANCODE_5,"Num 5","Ctrl+Alt+5"},
        {CameraAction::RestorePrevious, SDL_SCANCODE_KP_0,0,       SDL_SCANCODE_0,"Num 0","Ctrl+Alt+0"}
    };

    const CameraBinding* CameraShortcut(const Manager::InputEvent& event) {
        using namespace Manager;
        if(event.kind!=InputKind::KeyDown || event.repeated || event.cleanup ||
           (event.modifiers & (RightAlt|LeftSuper|RightSuper)))return nullptr;
        const auto key=static_cast<SDL_Scancode>(event.key);
        const unsigned mods=((event.modifiers&(LeftShift|RightShift))?CameraShift:0u) |
                            ((event.modifiers&(LeftControl|RightControl))?CameraCtrl:0u) |
                            ((event.modifiers&LeftAlt)?CameraAlt:0u);
        for(const auto& binding:cameraBindings){
            const unsigned laptop=CameraCtrl|CameraAlt|binding.numberRowExtraModifiers;
            if((key==binding.keypad && mods==binding.modifiers) || (key==binding.numberRow && mods==laptop))
                return &binding;
        }
        return nullptr;
    }

    struct CameraBookmark {
        Vec3f position,pivot;
        Quat offset;
        float yaw,pitch,distance;
        Projection projection;
        double height;
    };
    enum class ResolutionMode { Match, Scale, Fixed, Custom };
    constexpr std::array renderScales{50,75,100,125,150,200};
    constexpr std::array<EditorViewportPixelSize,4> fixedResolutions{{
        {1280,720},{1920,1080},{2560,1440},{3840,2160}
    }};
    struct ViewResolution {
        ResolutionMode mode=ResolutionMode::Match;
        int percent=100, fixedPreset=1, width=1920, height=1080;
        bool operator==(const ViewResolution&) const = default;
        bool FollowsPanel() const { return mode==ResolutionMode::Match || mode==ResolutionMode::Scale; }
        bool Valid() const {
            return mode>=ResolutionMode::Match && mode<=ResolutionMode::Custom &&
                std::find(renderScales.begin(),renderScales.end(),percent)!=renderScales.end() &&
                fixedPreset>=0 && fixedPreset<int(fixedResolutions.size()) &&
                width>0 && height>0 && width<=8192 && height<=8192;
        }
        EditorViewportPixelSize Target(EditorViewportPixelSize panel) const {
            if(mode==ResolutionMode::Fixed)return fixedResolutions[fixedPreset];
            if(mode==ResolutionMode::Custom)return {unsigned(width),unsigned(height)};
            if(mode==ResolutionMode::Scale){
                auto scaled=[&](unsigned value){return std::max(1u,(value*unsigned(percent)+50u)/100u);};
                return {scaled(panel.Width),scaled(panel.Height)};
            }
            return panel;
        }
    };
    std::uint64_t ViewTargetBytes(const RenderTarget& target,unsigned width,unsigned height,unsigned samples){
        const auto& d=target.Description().Storage;
        const auto color=FramebufferTexelBytes(d.Colors[0]);
        const auto picking=FramebufferTexelBytes(FramebufferFormat::RedInteger)+FramebufferTexelBytes(FramebufferFormat::Depth24);
        const auto display=target.IsLinearHdr()?FramebufferTexelBytes(FramebufferFormat::RGBA8):0u;
        const auto ink=target.OverlayBytes()?FramebufferTexelBytes(FramebufferFormat::RGBA8)*samples:0u;
        return std::uint64_t(width)*height*((color+FramebufferTexelBytes(d.Depth))*samples+(samples>1?color:0u)+display+picking+ink);
    }
    std::uint64_t BloomTargetBytes(unsigned w,unsigned h) {
        std::uint64_t bytes=0;
        ForEachBloomLevel(w,h,[&](unsigned,unsigned width,unsigned height){
            bytes+=std::uint64_t(width)*height*FramebufferTexelBytes(FramebufferFormat::RGBA16F);
        });
        return bytes;
    }
    struct SceneViewport {
        Camera::_EditorCamera camera{45.f,1280.f,720.f,.1f,1000.f};
        CameraSnapshotDesc initialLens{};
        bool pendingAuthoredFocus{};
        Quat navigationOffset{1,0,0,0};
        ViewDirection direction=ViewDirection::Free;
        std::optional<CameraBookmark> freeView;
        std::optional<CameraSnapshot> snapshot;
        EntityRenderId view;
        EntityPickTable picks;
        EditorViewportLogicalSize logical{};
        EditorViewportPixelSize pixels{};
        EditorViewportPixelSize framingPixels{};
        EditorViewportPixelSize requestedPixels{},completedPixels{};
        std::uint64_t extentGeneration{},completedGeneration{},completedBytes{};
        FramebufferStorageHandle completedDisplay{},tracedDisplay{};
        Asset::AttachmentView completedColor;

        void InitializeCamera(SceneDocument& document, std::string& message) {
            camera.m_FocalPoint={0,0,0};camera.m_Pitch=.40f;camera.m_Yaw=-.45f;
            camera.SetDistance(defaultOrbitDistance);camera.m_Position=camera.m_FocalPoint-camera.GetForwardDirection()*defaultOrbitDistance;
            camera.UpdateView();
            const EntityRecord* primary=nullptr;
            for (const auto& entity:document.Entities()) if (entity.camera && entity.camera->primary) {
                if (primary) {message="Several cameras are marked primary. Using the Editor's default view.";return;}
                primary=&entity;
            }
            if (primary) {
                auto access=document.Resources().Publication().BeginFrame();
                auto authored=document.Scene().SnapshotSceneCamera(*document.Resolve(primary->id),document.Resources().ForFrame(access),{});
                if (authored) {
                    initialLens=authored->Description();
                    navigationOffset=SetNavigationPose(camera,initialLens);
                    pendingAuthoredFocus=initialLens.projection==Projection::Perspective;
                } else message="The primary camera has no usable projection. Using the Editor's default view.";
            }
        }

        void RequestExtent(EditorViewportPixelSize requested){
            if(requested!=requestedPixels){requestedPixels=requested;++extentGeneration;}
        }
        FramebufferResult RecordResolvedImage(const RenderTarget& target,FramebufferStorageHandle drawn,std::uint64_t generation){
            const auto& display=target.Buffer(RenderTargetSurface::Display);
            const EditorViewportPixelSize size{unsigned(target.GetWidth()),unsigned(target.GetHeight())};
            if(generation!=extentGeneration || drawn!=display.StorageIdentity() || size!=requestedPixels)return {};
            if(drawn!=completedDisplay){
                auto image=display.AcquireColor();
                if(!image)return std::unexpected(image.error());
                completedColor=std::move(*image);
                completedDisplay=drawn;
                completedPixels=size;
                completedBytes=std::uint64_t(size.Width)*size.Height*FramebufferTexelBytes(display.Description().Colors[0]);
            }
            completedGeneration=generation;
            return {};
        }
        ViewResolution resolution;
        std::optional<ViewResolution> requestedResolution;
        int draftWidth=1920,draftHeight=1080;
        unsigned resolutionSamples{};
        bool sizePending=true,restoringResolution{};
        std::string resolutionError;
        Vec2f panelOrigin{},panelSize{};
        Vec2f bounds[2]{};
        std::optional<RenderTarget> color;
        std::optional<MousePickFrameBuffer> picking;
        bool navigationPending{},visible{},focused{},hovered{},imageValid{},pickValid{},overlayHovered{},postDirty{};
        ImGuiID dockNode{};
        ImGuiID resizeOwner{};
        std::uint64_t renders{},reuses{},targetSets{};
        std::size_t draws{},triangles{},dirtyShadows{},selectionBytes{};
        struct Stamp {
            std::uint64_t document{},assets{},assignments{},selection{},primary{},transformPreview{},simulation{};
            unsigned shadowResolution{},samples{};
            bool grid{},inspection{},sky{};
            glm::vec3 skySampling{};
            std::uint64_t skyGeneration{};
            int colliderMode{};
            std::uint64_t localCollider{};
            bool colliderPreviewReady{};
            bool operator==(const Stamp&)const=default;
        } stamp;
        // One rectangle drives the image, its camera snapshot, and all pointer operations.
        Vec2f FittedSize(EditorViewportPixelSize framing) const {
            Vec2f size=panelSize;
            if(pixels.Width && pixels.Height && framing.Width && framing.Height){
                const auto across=std::uint64_t(framing.Width)*pixels.Height;
                const auto down=std::uint64_t(framing.Height)*pixels.Width;
                if(across>down)size.y*=float(double(down)/double(across));
                if(down>across)size.x*=float(double(across)/double(down));
            }
            return size;
        }
        void FitImage(EditorViewportPixelSize framing){
            framingPixels=framing;
            const auto size=FittedSize(framing);
            const auto origin=panelOrigin+(panelSize-size)*.5f;
            if(logical.Width!=size.x || logical.Height!=size.y || bounds[0]!=origin){
                if(size.x>0 && size.y>0 && (logical.Width!=size.x || logical.Height!=size.y))
                    camera.SetViewportSize(size.x,size.y);
                pickValid=false;
                logical={size.x,size.y};
                bounds[0]=origin;bounds[1]=origin+size;
            }
        }
        CameraBookmark Bookmark()const {
            return {camera.GetPosition(),camera.m_FocalPoint,navigationOffset,camera.GetYaw(),camera.GetPitch(),
                camera.GetDistance(),initialLens.projection,initialLens.orthographicHeight};
        }
        void SetPose(const CameraBookmark& p) {
            camera.m_Yaw=p.yaw;camera.m_Pitch=p.pitch;camera.m_Position=p.position;camera.m_FocalPoint=p.pivot;
            camera.SetDistance(p.distance);camera.m_YawDelta=camera.m_PitchDelta=0;camera.m_PositionDelta={};
            camera.m_CameraMode=Camera::CameraMode::ARCBALL;camera.UpdateView();navigationOffset=p.offset;
            initialLens.projection=p.projection;initialLens.orthographicHeight=p.height;imageValid=pickValid=false;
        }
        void CenterOnPivot(const glm::dvec3& target) {
            const auto& view=snapshot->Description();
            auto pose=Bookmark();
            const auto delta=target-view.position;
            const double range=glm::length(delta);
            // Aim in place with the navigation axes, keeping the existing roll offset.
            if(direction==ViewDirection::Free && view.projection==Projection::Perspective &&
               range>view.nearPlane && range<view.farPlane){
                pose.pitch=float(-std::asin(std::clamp(delta.y/range,-1.,1.)));
                if(delta.x!=0. || delta.z!=0.)pose.yaw=float(std::atan2(delta.x,-delta.z));
                pose.distance=float(range);
            }else{
                // Preserve axis views and orthographic scale. Recover a depth for clipped pivots.
                const auto forward=view.orientation*glm::dvec3(0,0,-1);
                const double depth=glm::dot(delta,forward);
                if(depth>view.nearPlane && depth<view.farPlane && depth>0.)pose.distance=float(depth);
                if(pose.distance<=view.nearPlane || pose.distance>=view.farPlane)
                    pose.distance=float((view.nearPlane+view.farPlane)*.5);
                pose.position=Vec3f(target-forward*double(pose.distance));
            }
            pose.pivot=Vec3f(target);
            pendingAuthoredFocus=false;
            SetPose(pose);
        }
        void SetDirection(ViewDirection next) {
            if(next==direction)return;
            if(next==ViewDirection::Free){
                if(freeView){SetPose(*freeView);freeView.reset();}
                direction=next;return;
            }
            if(direction==ViewDirection::Free && !freeView)freeView=Bookmark();
            auto p=Bookmark();
            p.yaw=next==ViewDirection::Elevated?-glm::quarter_pi<float>():
                int(next)<=int(ViewDirection::FrontLeft)?-float(int(next)-1)*glm::quarter_pi<float>():0.f;
            p.pitch=next==ViewDirection::Top?glm::half_pi<float>():next==ViewDirection::Bottom?-glm::half_pi<float>():
                next==ViewDirection::Elevated?std::asin(1.f/std::sqrt(3.f)):0.f;
            p.offset=Quat(1,0,0,0);
            const auto orientation=Quat(Vec3f(-p.pitch,-p.yaw,0));
            p.position=p.pivot+orientation*Vec3f(0,0,p.distance);
            SetPose(p);direction=next;
        }
        void SetProjection(Projection next,SceneDocument& document) {
            if(initialLens.projection==next)return;
            const double span=2.*std::tan(initialLens.verticalFovRadians*.5);
            if(next==Projection::Orthographic){
                // An authored camera supplies a pose but no orbit target. Resolve its
                // synthetic pivot at first use, preserving user-framed and saved poses.
                if(std::exchange(pendingAuthoredFocus,false) && direction==ViewDirection::Free &&
                   glm::distance(Vec3f(initialLens.position),camera.GetPosition())<.0001f &&
                   std::abs(camera.GetDistance()-defaultOrbitDistance)<.0001f &&
                   std::abs(glm::dot(camera.GetOrientation()*navigationOffset,Quat(initialLens.orientation)))>.999999f){
                    E::PlacementScene geometry;
                    geometry.Collect(document,{});
                    const auto forward=camera.GetForwardDirection();
                    const float nearPlane=float(initialLens.nearPlane);
                    const auto start=camera.GetPosition()+forward*nearPlane;
                    // A distant background should not pull an existing view farther out.
                    const float limit=std::min(camera.GetDistance(),float(initialLens.farPlane))-nearPlane;
                    if(limit>0)if(auto hit=geometry.Ray(start,forward,limit,0)){
                        camera.SetDistance(nearPlane+hit->distance);
                        camera.m_FocalPoint=camera.GetPosition()+forward*camera.GetDistance();
                    }
                }
                initialLens.orthographicHeight=std::max(.001,span*camera.GetDistance());
            }
            else {
                auto p=Bookmark();p.distance=float(std::clamp(initialLens.orthographicHeight/span,.01,1.e6));
                p.position=p.pivot-camera.GetForwardDirection()*p.distance;SetPose(p);
            }
            initialLens.projection=next;imageValid=pickValid=false;
        }
        bool ApplyCameraCommand(CameraCommand command,SceneDocument& document) {
            if(const auto* look=std::get_if<ViewDirection>(&command)){
                if(*look==direction)return false;
                SetDirection(*look);
            }else if(const auto* lens=std::get_if<Projection>(&command)){
                if(*lens==initialLens.projection)return false;
                SetProjection(*lens,document);
            }else if(std::get<CameraAction>(command)==CameraAction::ToggleProjection){
                SetProjection(initialLens.projection==Projection::Orthographic?Projection::Perspective:Projection::Orthographic,document);
            }else{
                if(!freeView)return false;
                SetPose(*freeView);
                freeView.reset();
                direction=ViewDirection::Free;
            }
            return true;
        }
    };

    bool DrawOrientation(SceneViewport& pane,const ImVec2 origin,const ImVec2 size,bool enabled,bool& preferencesDirty,Manager::InputManager& input) {
        if(!pane.snapshot || size.x<E::Px(100) || size.y<E::Px(90))return false;
        auto& ui=ImGui::GetIO();auto& draw=*ImGui::GetWindowDrawList();
        const float radius=E::Px(size.x<E::Px(350)?24.f:30.f),hit=E::Px(8);
        const ImVec2 center{origin.x+size.x-radius-hit-E::Px(7),origin.y+radius+hit+E::Px(5)};
        const auto rotation=glm::inverse(pane.snapshot->Description().orientation);
        constexpr std::array names{"+X","-X","+Y","-Y","+Z","-Z"};
        constexpr std::array directions{ViewDirection::Right,ViewDirection::Left,ViewDirection::Top,ViewDirection::Bottom,ViewDirection::Front,ViewDirection::Back};
        constexpr std::array colors{IM_COL32(228,113,111,255),IM_COL32(124,191,133,255),IM_COL32(105,157,221,255)};
        struct Tip { int id;ImVec2 point;double z; };
        std::array<Tip,6> tips;
        for(int i=0;i<6;++i){
            glm::dvec3 axis(0);axis[i/2]=i%2?-1.:1.;
            const auto v=rotation*axis;
            tips[i]={i,{center.x+radius*float(v.x),center.y-radius*float(v.y)},v.z};
        }
        std::ranges::sort(tips,{},&Tip::z);
        // Coincident end-on axes share the center. Give the far endpoint a separate hit area.
        for(auto& t:tips)if(t.z<-.985)t.point.x-=hit*1.8f;
        const ImRect rect{{center.x-radius-hit,center.y-radius-hit},{center.x+radius+hit,center.y+radius+hit+E::Px(17)}};
        const bool hovered=enabled && ImGui::IsWindowHovered() && rect.Contains(ui.MousePos);
        int over=-1;float closest=hit*hit*1.6f;
        if(hovered)for(const auto& t:tips){
            const float dx=t.point.x-ui.MousePos.x,dy=t.point.y-ui.MousePos.y,d=dx*dx+dy*dy;
            if(d<=closest){over=t.id;closest=d;}
        }
        for(const auto& t:tips) {
            const auto color=colors[t.id/2];draw.AddLine(center,t.point,color,E::Px(t.id%2?1.f:1.7f));
            draw.AddCircleFilled(t.point,hit,over==t.id?D::Ink:IM_COL32(31,36,43,245),14);
            draw.AddCircle(t.point,hit,color,14,E::Px(1));
            const auto text=ImGui::CalcTextSize(names[t.id]);const float fs=E::Px(10);
            const float halfScale=.5f*fs/ImGui::GetFontSize();
            draw.AddText(ImGui::GetFont(),fs,{t.point.x-text.x*halfScale,t.point.y-text.y*halfScale},color,names[t.id]);
        }
        const char* name=directionNames[int(pane.direction)];const float fs=E::Px(11);
        draw.AddText(ImGui::GetFont(),fs,{center.x-ImGui::CalcTextSize(name).x*.5f*fs/ImGui::GetFontSize(),center.y+radius+hit},D::Ink,name);
        if(over>=0){
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if(ImGui::IsMouseClicked(0) && pane.direction!=directions[over]){
                pane.SetDirection(directions[over]);preferencesDirty=true;
            }
        }
        if(enabled){
            const auto offset=ImGui::GetMainViewport()->Pos;
            for(const auto& tip:tips)
                (void)input.AddUIRegion({tip.point.x-hit-offset.x,tip.point.y-hit-offset.y,
                                         tip.point.x+hit-offset.x,tip.point.y+hit-offset.y});
        }
        return over>=0;
    }
}
