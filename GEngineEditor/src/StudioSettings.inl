// Both document workspaces use this widget; each owns its own environment.
void ProjectContent::State::StudioSettings(StudioEnvironment& env)
{
    if(D::Action("Preview Settings",D::Icon::Settings,D::ButtonKind::Compact))ImGui::OpenPopup("Studio settings");
    ImGui::SetNextWindowSizeConstraints({std::min(E::Px(330),ImGui::GetMainViewport()->Size.x-E::Px(12)),0},{E::Px(355),ImGui::GetMainViewport()->Size.y*.84f});
    if(!ImGui::BeginPopup("Studio settings"))return;
    D::Header("Preview Settings","This workspace only",D::Icon::Settings);
    constexpr std::array profiles{"Neutral Studio","Daylight","Dark Studio","Geometry Inspection","Custom"};
    {E::PropertyRow row("Profile");if(ImGui::BeginCombo("##profile",profiles[int(env.profile)])){
        for(int i=0;i<4;++i)if(ImGui::Selectable(profiles[i],i==int(env.profile)))env=StudioPreset(StudioProfile(i));
        ImGui::EndCombo();
    }}
    bool edited=false;int background=int(env.background);
    {E::PropertyRow row("Background");if(ImGui::Combo("##background",&background,"Solid Color\0Gradient\0Skybox\0")){
        env.background=StudioBackground(background);edited=true;}}
    auto color=[](const char* label,Vec3f& value){return E::ColorSwatch(label,&value.x);};
    if(env.background==StudioBackground::Skybox){

        bool clear=false;const Item* choice=nullptr;
        {E::PropertyRow row("Environment");choice=ChooseSky(env.projectSky,int(env.sky),false,clear);}
        if(choice){env.projectSky=choice->ref.id?choice->ref:SceneAssetRef{};if(!choice->ref.id)env.sky=InstalledVisual(choice->provider);edited=true;}
        const auto asset=std::ranges::find_if(items,[&](const Item& i){
            return i.kind==Kind::Environment && (env.projectSky.id?i.ref==env.projectSky:!i.ref.id && i.provider==int(env.sky));
        });
        if(asset!=items.end() && D::Action("Open Environment Editor",D::Icon::Environments,D::ButtonKind::Compact)){
            ImGui::CloseCurrentPopup();OpenEnvironment(*asset);
        }
        edited|=E::PreviewNumber("Sky rotation",env.skyDegrees,.35f,-180.f,180.f,0.f,"%.1f deg");
        edited|=E::PreviewNumber("Sky intensity",env.skyIntensity,.02f,0.f,8.f,1.f,"%.2f");
    }else{
        edited|=color(env.background==StudioBackground::Solid?"Color":"Lower color",env.bottom);
        if(env.background==StudioBackground::Gradient)edited|=color("Upper color",env.top);
    }
    edited|=E::Check("Show floor",env.floor);edited|=E::Check("Show grid",env.grid);
    if(ImGui::CollapsingHeader("Lighting")){
        edited|=color("Directional key",env.keyColor);
        const StudioEnvironment defaults;
        edited|=E::PreviewNumber("Intensity",env.intensity,.02f,0.f,8.f,defaults.intensity,"%.2f");
        edited|=E::PreviewNumber("Yaw",env.yaw,.35f,-180.f,180.f,defaults.yaw,"%.1f deg");
        edited|=E::PreviewNumber("Elevation",env.elevation,.25f,-85.f,85.f,defaults.elevation,"%.1f deg");
        if(D::Button("Reset key light",D::ButtonKind::Compact)){StudioEnvironment neutral;
            env.keyColor=neutral.keyColor;env.intensity=neutral.intensity;env.yaw=neutral.yaw;env.elevation=neutral.elevation;edited=true;}
    }
    if(edited)env.profile=StudioProfile::Custom;
    ImGui::Separator();
    if(D::Action("Reset Preview Settings",D::Icon::Reset,D::ButtonKind::Compact))env=StudioPreset(StudioProfile::Neutral);
    ImGui::EndPopup();
}
