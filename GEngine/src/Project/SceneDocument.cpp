#include "gepch.h"
#include "Core/Utf8Path.h"
#include "Project/SceneDocument.h"
#include "Project/ProjectAsset.h"
#include "Scene/_Entity.h"
#include "Core/RuntimeAssets.h"
#include "Core/InitializationProgress.h"
#include "ProjectJson.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <unordered_set>

namespace GEngine::Project
{
    namespace fs = std::filesystem;
    static bool ValidProbeBox(const Vec3f& origin,const Vec3f& minimum,const Vec3f& maximum,float blend) noexcept
    {
        if(!Math::IsFinite(origin) || !Math::IsFinite(minimum) || !Math::IsFinite(maximum) ||
           !std::isfinite(blend) || blend<=0.f)return false;
        for(int axis=0;axis<3;++axis)
            if(minimum[axis]>=maximum[axis] || origin[axis]<minimum[axis] || origin[axis]>maximum[axis] ||
               blend>(double(maximum[axis])-minimum[axis])*.5)return false;
        return true;
    }
    bool LocalLightingProbe::Valid() const noexcept
    {
        if(!environment.id || !environment.uri.starts_with("project://Assets/") || !environment.uri.ends_with(".geenvironment") ||
           !std::isfinite(captureGain) || captureGain<0.f || captureGain>8.f ||
           !ValidProbeBox(origin,minimum,maximum,blendDistance))return false;
        const auto validSample=[](const std::optional<SecondaryDiffuseCapture>& capture){
            if(!capture)return true;
            const auto& sample=capture->lighting;
            const auto& revision=capture->parentCaptureRevision;
            return revision.size()==64 && revision.find_first_not_of("0123456789abcdef")==std::string::npos &&
                ValidProbeBox(sample.origin,sample.minimum,sample.maximum,sample.blendDistance) &&
                std::ranges::all_of(sample.coefficients,[](float v){return std::isfinite(v);});
        };
        return validSample(secondaryDiffuse) && validSample(roomDiffuse);
    }
    namespace
    {
        using Wire::Fields;

        void RotationXYZW(Fields& f,const char* name,Quat& rotation,bool required=false)
        {
            std::array<float,4> xyzw{rotation.x,rotation.y,rotation.z,rotation.w};
            f.vector(name,xyzw,xyzw.size(),required);
            if(f.src){rotation.x=xyzw[0];rotation.y=xyzw[1];rotation.z=xyzw[2];rotation.w=xyzw[3];}
            if(std::abs(glm::dot(rotation,rotation)-1.f)>1e-4f)f.fail(std::string(name)+" must be a unit quaternion in XYZ,W order");
        }
        void TransformFields(Fields& f,EditorTransformValue& t)
        {
            f.vector("position",t.translation,3,true);RotationXYZW(f,"rotationXYZW",t.rotation,true);f.vector("scale",t.scale,3,true);
        }
        void AssetFields(Fields& f,SceneAssetRef& a){f.id("id",a.id);f.str("uri",a.uri,true);}
        void MaterialRef(Fields& f,const char* key,SceneAssetRef& a)
        {
            if((f.src&&yyjson_is_str(yyjson_obj_get(f.src,key)))||(!f.src&&!a.id)){
                f.str(key,a.uri,true);
                if(a.uri!="engine://materials/default")f.fail("unknown built-in material");
                a.id=0;
            } else f.object(key,[&](Fields& x){AssetFields(x,a);});
        }
        void GeometryFields(Fields& f,GeometryTemplates::Request& request)
        {
            using namespace GeometryTemplates;
            auto kind=static_cast<Kind>(request.index());
            f.choice("kind",kind,{"Box","Plane","Quad","Grid","Sphere","Cylinder","Cone","Capsule","Torus","Diamond"},true);
            if(f.src) {
                const std::array<Request,10> defaults{Cube{},Plane{},Quad{},Grid{},Sphere{},Cylinder{},Cone{},Capsule{},Torus{},Diamond{}};
                request=defaults[static_cast<std::size_t>(kind)];
            }
            std::visit([&](auto& v){
                if constexpr(requires{v.width;})f.num("width",v.width);
                if constexpr(requires{v.depth;})f.num("depth",v.depth);
                if constexpr(requires{v.height;})f.num("height",v.height);
                if constexpr(requires{v.radius;})f.num("radius",v.radius);
                if constexpr(requires{v.segments;})f.num("segments",v.segments);
                if constexpr(requires{v.rings;})f.num("rings",v.rings);
                if constexpr(requires{v.heightSegments;})f.num("heightSegments",v.heightSegments);
                if constexpr(requires{v.hemisphereRings;})f.num("hemisphereRings",v.hemisphereRings);
                if constexpr(requires{v.cellsX;}){f.num("cellsX",v.cellsX);f.num("cellsZ",v.cellsZ);}
                if constexpr(requires{v.majorRadius;}){
                    f.num("majorRadius",v.majorRadius);f.num("minorRadius",v.minorRadius);
                    f.num("majorSegments",v.majorSegments);f.num("minorSegments",v.minorSegments);
                }
                if constexpr(requires{v.UVLayout;})f.choice("uvLayout",v.UVLayout,{"LegacyReference","PerFace"});
                auto& o=v.Options;
                f.boolean("generateUVs",o.GenerateUVs);f.vector("uvTiling",o.UVTiling,2);
                f.choice("shading",o.Shading,{"PrimitiveDefault","Smooth","Flat"});
                f.choice("tangents",o.Tangents,{"PrimitiveDefault","Generate","Omit"});
                f.choice("pivot",o.Pivot,{"Center","Base","MinimumCorner"});
            },request);
            if(auto k=KeyFor(request);!k)f.fail(std::format("invalid geometry field, provider code {}",int(k.error().code)));
        }
        void MeshFields(Fields& f,ProjectMesh& mesh)
        {
            if(f.src&&yyjson_is_str(yyjson_obj_get(f.src,"geometry"))){
                std::string uri;f.str("geometry",uri,true);
                if(uri!="engine://geometry/unit-box")f.fail("unknown built-in geometry");
                mesh.geometry=GeometryTemplates::Cube{};
            }else f.object("geometry",[&](Fields& n){GeometryFields(n,mesh.geometry);});
            MaterialRef(f,"material",mesh.material);
            f.boolean("castShadows",mesh.castShadows);f.boolean("receiveShadows",mesh.receiveShadows);
            f.boolean("pickable",mesh.pickable);f.boolean("unique",mesh.unique);f.vector("bakedScale",mesh.bakedScale,3);
            if(f.src?yyjson_obj_get(f.src,"variation")!=nullptr:mesh.variation!=0)
                f.id("variation",mesh.variation);
            if(mesh.variation&&!mesh.unique)f.fail("Only independent geometry may reference a local variation");
        }
        void LightFields(Fields& f,Component::RenderLightComponent& v)
        {
            using K=Component::RenderLightKind;
            f.choice("kind",v.kind,{"Directional","Point","Spot"},true);
            f.vector("color",v.color,3);f.num("intensity",v.intensity);f.boolean("castShadows",v.castShadows);
            if(f.src || v.shadow!=Component::ShadowAppearance{}){
                f.object("shadow",[&](Fields& fields){
                    fields.choice("quality",v.shadow.quality,{"World","Low","Medium","High"});
                    fields.choice("filter",v.shadow.filter,{"Profile","PCF","ContactHardening","Hard"});
                    if(fields.src ? yyjson_obj_get(fields.src,"filterOverride")!=nullptr : v.shadow.filterOverride.has_value()){
                        auto mode=v.shadow.filterOverride.value_or(Component::LightShadowFilter::Profile);
                        fields.choice("filterOverride",mode,{"Profile","PCF","ContactHardening","Hard"},true);
                        v.shadow.filterOverride=mode;
                    }
                    if(v.kind==K::Directional)fields.num("sourceAngleDegrees",v.shadow.sourceAngleDegrees);
                    else fields.num("sourceRadius",v.shadow.sourceRadius);
                    if(!v.shadow.Valid(v.kind))fields.fail("Invalid light shadow settings.");
                },false);
            }
            if(v.kind!=K::Directional){
                f.num("range",v.range);
                auto& a=v.attenuation;
                // Keep legacy/default scene records compact. Missing fields retain their typed defaults.
                if(f.src || a!=Component::LightAttenuation{}){
                    f.object("attenuation",[&](Fields& curve){
                        curve.choice("distance",a.distance,{"Current","Smooth","Linear","Quadratic"});
                        curve.num("fadeStartFraction",a.fadeStart);
                        if(v.kind==K::Spot)curve.choice("angular",a.angular,{"Current","Linear","Quadratic"});
                        if(!a.Valid())curve.fail("Falloff start must be at least zero and below the cutoff");
                    },false);
                }
            }
            if(v.kind==K::Spot){
                auto inner=glm::degrees(v.innerConeRadians),outer=glm::degrees(v.outerConeRadians);
                f.num("innerDegrees",inner);f.num("outerDegrees",outer);
                if(f.src){v.innerConeRadians=glm::radians(inner);v.outerConeRadians=glm::radians(outer);}
                f.num("shadowResolution",v.spotShadow.resolution);f.num("shadowBias",v.spotShadow.bias);
                f.num("shadowPcfRadius",v.spotShadow.pcfRadius);
            }
        }
        void CameraFields(Fields& f,Component::RenderCameraComponent& v)
        {
            f.choice("projection",v.projection,{"Perspective","Orthographic"},true);
            if(v.projection==Component::CameraProjection::Perspective){
                auto degrees=glm::degrees(v.verticalFovRadians);f.num("verticalFovDegrees",degrees);
                if(f.src)v.verticalFovRadians=glm::radians(degrees);
                if(f.src || v.shiftY!=0.f)f.num("shiftY",v.shiftY);
            }else f.num("orthographicHeight",v.orthographicHeight);
            f.num("nearPlane",v.nearPlane);f.num("farPlane",v.farPlane);
            f.num("visibleLayers",v.visibleLayers);f.boolean("primary",v.primary);
            if(f.src || v.toneMapping!=ToneMapping::PbrNeutral)
                f.choice("toneMapping",v.toneMapping,{"PbrNeutral","RawClipping","AgX","Filmic"});
            if(f.src || v.exposureEV!=0.f)f.num("exposureEV",v.exposureEV);
            if(!Component::ValidExposureEV(v.exposureEV))f.fail("Camera exposure must be between -8 and +8 EV");
        }
        void BodyFields(Fields& f,ProjectBody& body)
        {
            f.boolean("rigidAttached",body.rigidAttached);f.boolean("colliderAttached",body.colliderAttached);
            if(!body.rigidAttached && !body.colliderAttached)f.fail("empty Physics component record");
            if(body.rigidAttached){
            auto& p=body.properties;
            f.choice("motion",p.type,{"Static","Dynamic","Kinematic"},true);
            f.num("mass",p.mass);f.vector("linearVelocity",body.linearVelocity,3);f.vector("angularVelocity",body.angularVelocity,3);
            f.num("layer",body.layer);f.num("mask",body.mask);f.num("friction",p.material.friction);
            f.num("restitution",p.material.restitution);f.num("spinResistanceLength",p.material.spinResistanceLength);
            f.num("rollingResistanceLength",p.material.rollingResistanceLength);f.num("linearDamping",p.linearDamping);
            f.num("angularDamping",p.angularDamping);f.num("gravityFactor",p.gravityFactor);
            f.boolean("continuousCollision",p.continuousCollision);f.boolean("allowSleeping",p.allowSleeping);
            f.num("velocityStepsOverride",p.velocityStepsOverride);f.num("positionStepsOverride",p.positionStepsOverride);
            f.num("linearSleepThreshold",p.sleep.linearSpeedThreshold);f.num("angularSleepThreshold",p.sleep.angularSpeedThreshold);
            f.num("sleepSeconds",p.sleep.inactivitySeconds);
            }
            if(body.colliderAttached)f.object("collider",[&](Fields& c){
                auto kind=body.collider.index();
                c.choice("kind",kind,{"Box","Sphere","Capsule","ConvexHull"},true);
                if(c.src){
                    if(kind==0)body.collider=BoxShapeDesc{};else if(kind==1)body.collider=SphereShapeDesc{};
                    else if(kind==2)body.collider=CapsuleShapeDesc{};else body.collider=ConvexHullShapeDesc{};
                }
                std::visit([&](auto& s){
                    if constexpr(requires{s.halfExtents;}){c.vector("halfExtents",s.halfExtents,3,true);c.vector("center",s.center,3);}
                    if constexpr(requires{s.radius;})c.num("radius",s.radius,true);
                    if constexpr(requires{s.halfLength;})c.num("halfLength",s.halfLength,true);
                    if constexpr(requires{s.points;})c.list("points",s.points,[](Fields& point,Vec3f& v){point.vector("position",v,3,true);},true);
                },body.collider);
                c.optional("modelFit",body.fit,[&](Fields& x,ModelColliderFit& fit){
                    x.num("maxVertices",fit.vertexLimit);x.num("toleranceMetres",fit.tolerance);
                    x.num("sourceVertices",fit.sourceVertices);x.num("sourceTriangles",fit.sourceTriangles);
                    x.num("draws",fit.sourceDraws);x.num("generatedFaces",fit.faces);x.boolean("vertexLimitReached",fit.limited);
                    if(fit.vertexLimit<4 || fit.vertexLimit>256 || !(fit.tolerance>0) || !std::isfinite(fit.tolerance))
                        x.fail("Invalid model collider generation settings");
                });
            });
        }
        void InstalledVisualFields(Fields& n,InstalledVisual& visual)
        {
            n.choice("uri",visual,{"engine://visuals/sky-day","engine://visuals/sky-night","engine://visuals/axis",
                "engine://visuals/grid","engine://visuals/point-light","engine://visuals/courtyard-day","engine://visuals/courtyard-night"},true);
        }
        void EntityFields(Fields& f,EntityRecord& entity)
        {
            f.id("id",entity.id);f.id("parent",entity.parent,true);f.str("name",entity.name,true);
            f.object("transform",[&](Fields& x){TransformFields(x,entity.transform);});
            f.object("visibility",[&](Fields& x){x.boolean("enabled",entity.visibility.enabled);x.num("layers",entity.visibility.layers);},false);
            f.optional("meshRenderer",entity.mesh,MeshFields);
            f.optional("light",entity.light,[&](Fields& field,Component::RenderLightComponent& light){
                field.boolean("enabled",entity.lightEnabled);
                LightFields(field,light);
            });
            if(f.src&&entity.mesh&&entity.mesh->unique&&!entity.mesh->variation)
                entity.mesh->variation=entity.id;
            f.optional("camera",entity.camera,CameraFields);f.optional("body",entity.body,BodyFields);
            f.optional("installedVisual",entity.visual,InstalledVisualFields);
            f.optional("environment",entity.environment,[](Fields& n,SceneAssetRef& ref){AssetFields(n,ref);});
            f.optional("modelInstance",entity.model,[](Fields& n,ProjectModelInstance& m){
                n.object("model",[&](Fields& a){AssetFields(a,m.asset);});
                n.list("overrides",m.overrides,[](Fields& a,ModelSlotOverride& o){
                    a.num("node",o.node,true);a.num("mesh",o.mesh,true);a.num("primitive",o.primitive,true);MaterialRef(a,"material",o.material);});
                n.list("nodeEdits",m.nodeEdits,[](Fields& a,ModelNodeEdit& e){
                    a.num("node",e.node,true);a.object("transform",[&](Fields& t){TransformFields(t,e.transform);});});
            });
        }
        void AssemblyFields(Fields& f,SceneAssembly& assembly)
        {
            f.id("id",assembly.id);f.str("name",assembly.name,true);
            auto* m=f.get("members",true);
            if(f.src){
                if(!yyjson_is_arr(m))f.fail("members must be an array of entity IDs");
                std::size_t i,n;yyjson_val* value;
                yyjson_arr_foreach(m,i,n,value){
                    auto id=ParseId(Wire::String(value),{});
                    if(!id)f.fail("invalid member ID");assembly.members.push_back(*id);
                }
            }else{
                auto* list=yyjson_mut_arr(f.doc);f.put("members",list);
                for(auto id:assembly.members)if(!yyjson_mut_arr_add_strcpy(f.doc,list,FormatId(id).c_str()))throw std::bad_alloc();
            }
            f.list("joints",assembly.joints,[](Fields& n,SceneJoint& joint){
                auto& j=joint.parameters;
                n.id("id",joint.id);n.id("bodyA",joint.bodyA);n.id("bodyB",joint.bodyB);
                n.choice("kind",j.kind,{"Distance","BallSocket","Hinge","ConstantVelocity","LimitedConstantVelocity"},true);
                n.vector("anchorA",j.localAnchorA,3);n.vector("anchorB",j.localAnchorB,3);n.boolean("collideConnected",j.collideConnected);
                if(j.kind==JointKind::Distance)n.num("length",j.targetDistance,true);
                if(j.kind!=JointKind::Distance&&j.kind!=JointKind::BallSocket){
                    RotationXYZW(n,"frameA",j.angular.localFrameA);RotationXYZW(n,"frameB",j.angular.localFrameB);
                    n.boolean("limitsEnabled",j.angular.limitsEnabled);
                    if(j.kind==JointKind::Hinge){
                        n.num("lowerRadians",j.angular.lower);n.num("upperRadians",j.angular.upper);
                        n.optional("motor",j.angular.motor,[](Fields& a,HingeMotorSettings& motor){
                            a.boolean("enabled",motor.enabled);a.num("targetVelocity",motor.targetVelocity);a.num("maxTorque",motor.maxTorque);});
                    }else{n.num("halfAngleU",j.angular.halfAngleU);n.num("halfAngleV",j.angular.halfAngleV);}
                }
            });
            f.optional("mover",assembly.mover,[](Fields& n,SceneMover& m){
                n.id("id",m.id);n.id("platform",m.platform);n.id("rider",m.rider);n.vector("center",m.path.center,3);
                n.vector("direction",m.path.direction,3);n.num("amplitude",m.path.amplitude);
                n.num("frequencyHz",m.path.frequencyHz);n.num("phase",m.path.phase);
            });
        }
        void SceneFields(Fields& f,SceneContents& contents)
        {
            std::string format="GEngineScene";unsigned version=1;
            f.str("format",format,true);f.num("version",version,true);f.id("sceneId",contents.id);
            f.object("physics",[&](Fields& w){
                w.vector("gravity",contents.gravity,3);w.num("sleepPointVelocity",contents.sleep.pointVelocityThreshold);
                w.num("timeBeforeSleep",contents.sleep.timeBeforeSleep);
                w.optional("joltSolver",contents.solver,[](Fields& n,ProjectSolverDefaults& solver){
                    n.num("velocitySteps",solver.velocitySteps,true);n.num("positionSteps",solver.positionSteps,true);
                    n.num("substeps",solver.collisionSteps,true);n.boolean("allowSleeping",solver.allowSleeping);
                    PhysicsJoltSettings settings;solver.ApplyTo(settings);if(auto error=ValidateJoltSettings(settings))n.fail(error);
                });
            },false);
            bool legacyBackground=f.src!=nullptr;
            f.object("view",[&](Fields& w){
                auto& view=contents.view;auto& shadow=view.shadows;
                legacyBackground=w.src && !yyjson_obj_get(w.src,"backgroundType");
                w.choice("backgroundType",view.background,{"None","Solid","Gradient","Skybox"});
                if(w.src || view.skyDegrees!=0)w.num("skyRotationDegrees",view.skyDegrees);
                if(w.src || view.skyIntensity!=1)w.num("skyIntensity",view.skyIntensity);
                if(w.src || !view.skyVisible)w.boolean("skyVisible",view.skyVisible);
                if(w.src || view.iblEnabled)w.boolean("iblEnabled",view.iblEnabled);
                if(w.src || view.localDiffuseBounce)w.boolean("localDiffuseBounce",view.localDiffuseBounce);
                if(w.src || view.iblIntensity!=1.f)w.num("iblIntensity",view.iblIntensity);
                w.optional("localLightingProbe",view.localProbe,[&](Fields& n,LocalLightingProbe& p){
                    n.object("environment",[&](Fields& asset){AssetFields(asset,p.environment);});
                    // Archived room panoramas were divided by the authored sky gain at capture.
                    // Preserve their saved appearance on first read. New probes own their gain.
                    if(n.src && !yyjson_obj_get(n.src,"captureGain"))p.captureGain=view.iblIntensity;
                    n.num("captureGain",p.captureGain);
                    n.str("captureRevision",p.captureRevision);
                    n.vector("origin",p.origin,3,true);n.vector("minimum",p.minimum,3,true);n.vector("maximum",p.maximum,3,true);
                    n.num("blendDistance",p.blendDistance);n.boolean("enabled",p.enabled);
                    n.boolean("localSpecular",p.specular);
                    n.boolean("localDiffuse",p.diffuse);n.boolean("boxProjection",p.boxProjection);
                    const auto sampleFields=[](Fields& s,SecondaryDiffuseCapture& capture){
                        auto& sample=capture.lighting;
                        s.str("parentCaptureRevision",capture.parentCaptureRevision,true);
                        s.vector("origin",sample.origin,3,true);s.vector("minimum",sample.minimum,3,true);
                        s.vector("maximum",sample.maximum,3,true);s.num("blendDistance",sample.blendDistance,true);
                        s.vector("irradianceSH9",sample.coefficients,sample.coefficients.size(),true);
                        s.boolean("enabled",capture.enabled);
                    };
                    n.optional("secondaryDiffuse",p.secondaryDiffuse,sampleFields);
                    n.optional("roomDiffuse",p.roomDiffuse,sampleFields);
                    if(!p.Valid())n.fail("Invalid local probe bounds, origin, edge blend, capture gain or environment reference.");
                });
                if(w.src || view.correlatedDirectSpecular)w.boolean("correlatedDirectSpecular",view.correlatedDirectSpecular);
                w.optional("directionalLightmap",view.directionalLightmap,[](Fields& f,DirectionalLightmapReference& map){
                    f.str("uri",map.uri,true); f.str("sha256",map.sha256,true);
                    if(f.src || map.fallbackSkyScale!=1.f)f.num("fallbackSkyScale",map.fallbackSkyScale);
                    if(f.src || map.analyticIndirect)f.boolean("analyticIndirect",map.analyticIndirect);
                    if(f.src || map.mixedSurface)f.boolean("mixedSurface",map.mixedSurface);
                    if(f.src || map.diagnostic)f.boolean("diagnostic",map.diagnostic);
                    if(!map.ValidScale())
                        f.fail("Lightmap fallback sky fraction must be between zero and one.");
                    if(!map.uri.starts_with("project://Assets/") || !map.uri.ends_with(".gelm") ||
                       map.sha256.size()!=64 || map.sha256.find_first_not_of("0123456789abcdef")!=std::string::npos)
                        f.fail("Expected a project directional lightmap and its SHA-256.");
                });
                w.optional("reflectionVisibility",view.reflectionVisibility,[](Fields& f,ReflectionVisibilityReference& map){
                    f.str("uri",map.uri,true);f.str("sha256",map.sha256,true);
                    if(!map.uri.starts_with("project://Assets/") || !map.uri.ends_with(".gerv") ||
                       map.sha256.size()!=64 || map.sha256.find_first_not_of("0123456789abcdef")!=std::string::npos)
                        f.fail("Expected a project reflection visibility asset and its SHA-256.");
                    if(f.src || !map.radianceSha256.empty())f.str("radianceSha256",map.radianceSha256);
                    if(!map.radianceSha256.empty() && (map.radianceSha256.size()!=64 ||
                       map.radianceSha256.find_first_not_of("0123456789abcdef")!=std::string::npos))
                        f.fail("Expected the local radiance companion SHA-256.");
                });
                w.optional("irradianceField",view.irradianceField,[](Fields& f,IrradianceFieldReference& field){
                    f.str("uri",field.uri,true);
                    f.str("sha256",field.sha256,true);
                    f.boolean("enabled",field.enabled);
                    f.boolean("showUnsupported",field.showUnsupported);
                    if(!field.uri.starts_with("project://Assets/") || !field.uri.ends_with(".geirr") ||
                       field.sha256.size()!=64 || field.sha256.find_first_not_of("0123456789abcdef")!=std::string::npos)
                        f.fail("Expected a project irradiance field and its SHA-256.");
                });
                if(view.iblIntensity<0 || view.iblIntensity>8)w.fail("IBL intensity must be between 0 and 8.");
                if(std::abs(view.skyDegrees)>180 || view.skyIntensity<0 || view.skyIntensity>8)w.fail("Invalid skybox rotation or intensity");
                w.vector("backgroundColor",view.backgroundColor,3);w.vector("gradientTop",view.gradientTop,3);w.vector("gradientBottom",view.gradientBottom,3);
                for(auto color:{view.backgroundColor,view.gradientTop,view.gradientBottom})
                    if(!Math::IsFinite(color)||glm::any(glm::lessThan(color,Vec3f(0)))||glm::any(glm::greaterThan(color,Vec3f(1))))w.fail("Invalid background color");
                // Preserve legacy file bytes for Standard. Surface lighting pins
                // its exact supplemental bake as well as the base lightmap.
                if(w.src || view.lightingQuality!=LightingQuality::Standard) {
                    w.choice("lightingQuality",view.lightingQuality,{"Standard","High Fidelity","Balanced"});
                    w.str("lightingSha256",view.lightingSha256,view.lightingQuality!=LightingQuality::Standard);
                }
                if(!view.ValidLighting())w.fail("Surface lighting requires a directional lightmap and its lighting digest.");
                w.num("msaaSamples",view.samples);
                if(w.src || view.exposureEV!=decltype(view.exposureEV){})
                    w.vector("exposureEV",view.exposureEV,view.exposureEV.size());
                if(!std::ranges::all_of(view.exposureEV,Component::ValidExposureEV))
                    w.fail("Viewport exposure must be between -8 and +8 EV");
                if(w.src || view.toneMapping!=decltype(view.toneMapping){})w.object("toneMapping",[&](Fields& group){
                    constexpr std::array names{"view1","view2","view3","view4"};
                    for(size_t i=0;i<names.size();++i)
                        if(group.src || view.toneMapping[i]!=ToneMapping::PbrNeutral)
                            group.choice(names[i],view.toneMapping[i],{"PbrNeutral","RawClipping","AgX","Filmic"});
                },false);
                if(w.src || view.bloom!=decltype(view.bloom){})w.object("bloom",[&](Fields& group){
                    constexpr std::array names{"view1","view2","view3","view4"};
                    for(unsigned i=0;i<names.size();++i){
                        auto& setting=view.bloom[i];
                        if(group.src || setting!=BloomSettings{})group.object(names[i],[&](Fields& fields){
                            fields.boolean("enabled",setting.enabled);
                            fields.num("strength",setting.strength);fields.num("radius",setting.radius);
                            if(!setting.Valid())fields.fail("Invalid Bloom strength or radius");
                        },false);
                    }
                },false);
                if(!SceneViewSettings::ValidSamples(view.samples))w.fail("MSAA samples must be 1, 2, 4, 8 or 16");
                if(w.src || view.textureDetail!=TextureDetail::Full)
                    w.choice("textureDetail",view.textureDetail,{"Full","Half","Quarter"});
                if(w.src || view.shadowFilter!=Component::LightShadowFilter::Profile)
                    w.choice("shadowFilter",view.shadowFilter,{"PerLight","PCF","ContactHardening","Hard"});
                if(!view.ValidFilters())w.fail("Invalid texture detail or shadow filter");
                w.num("textureAnisotropy",view.anisotropy);
                if(!SceneViewSettings::ValidAnisotropy(view.anisotropy))w.fail("Texture anisotropy must be 1, 2, 4, 8 or 16");
                w.num("visibleLayers",view.visibleLayers);w.vector("cascadeSplits",view.cascadeSplits,5);
                w.choice("shadowQuality",shadow.quality,{"Low","Medium","High","Custom"});
                w.num("customShadowResolution",shadow.customResolution);
                w.num("shadowByteBudget",shadow.byteBudget);
                w.choice("shadowFallback",shadow.fallback,{"None","LowerTiers"});
                if(!PlanShadowQuality(shadow))w.fail("Invalid shadow quality request");
                float last=0;
                for(float split:view.cascadeSplits){if(!(split>last))w.fail("Cascade splits must be finite, positive and increasing");last=split;}
            },false);
            f.list("entities",contents.entities,EntityFields,true);f.list("assemblies",contents.assemblies,AssemblyFields,true);
            if(legacyBackground && std::ranges::any_of(contents.entities,[](const auto& e){
                return e.visual==InstalledVisual::DaySky || e.visual==InstalledVisual::NightSky ||
                    e.visual==InstalledVisual::CourtyardDay || e.visual==InstalledVisual::CourtyardNight;
            }))contents.view.background=BackgroundType::Skybox;
            f.finish();
        }
        Result<SceneContents> ReadScene(const fs::path& file,std::string* exactBytes=nullptr)
        {
            auto read=Wire::Read(file,exactBytes);if(!read)return std::unexpected(read.error());
            auto root=Wire::Header(**read,"GEngineScene",file);if(!root)return std::unexpected(root.error());
            try{
                SceneContents contents;
                contents.view.samples=16; // Older files can omit msaaSamples or the entire view object.
                Fields fields{*root,nullptr,nullptr,"scene"};SceneFields(fields,contents);
                return contents;
            }catch(const std::exception& e){return std::unexpected(Error{ErrorCode::InvalidDocument,file,e.what()});}
        }
        Result<void> WriteScene(const fs::path& file,SceneContents& contents,std::string* bytes=nullptr,bool createOnly=false)
        {
            try{
                Wire::MutableDocument doc(yyjson_mut_doc_new(nullptr),yyjson_mut_doc_free);
                if(!doc)throw std::bad_alloc();auto* root=yyjson_mut_obj(doc.get());if(!root)throw std::bad_alloc();
                yyjson_mut_doc_set_root(doc.get(),root);
                Fields fields{nullptr,doc.get(),root,"scene"};SceneFields(fields,contents);
                return Wire::Write(file,*doc,bytes,nullptr,createOnly);
            }catch(const std::exception& e){return std::unexpected(Error{ErrorCode::InvalidDocument,file,e.what()});}
        }
        using IdMap=std::unordered_map<std::uint64_t,std::uint64_t>;
        void RemapObjects(SceneContents& c,Vec3f offset={},bool keepExternalParents=false)
        {
            IdMap ids;
            auto add=[&](std::uint64_t id){if(!id||!ids.emplace(id,NewId()).second)throw std::runtime_error("Duplicate source ID in scene or assembly");};
            add(c.id);for(const auto& e:c.entities)add(e.id);
            for(const auto& a:c.assemblies){add(a.id);for(const auto& j:a.joints)add(j.id);if(a.mover)add(a.mover->id);}
            c.id=ids.at(c.id);
            for(auto& e:c.entities){
                e.id=ids.at(e.id);
                if(e.parent && (!keepExternalParents || ids.contains(e.parent)))e.parent=ids.at(e.parent);
                if(!e.parent||e.body)e.transform.translation+=offset;
            }
            for(auto& a:c.assemblies){
                a.id=ids.at(a.id);for(auto& member:a.members)member=ids.at(member);
                for(auto& j:a.joints){j.id=ids.at(j.id);j.bodyA=ids.at(j.bodyA);j.bodyB=ids.at(j.bodyB);}
                if(a.mover){auto& m=*a.mover;m.id=ids.at(m.id);m.platform=ids.at(m.platform);m.rider=ids.at(m.rider);m.path.center+=offset;}
            }
        }
        Result<std::vector<SceneContents>> ReadRecipes(const fs::path& file)
        {
            auto doc=Wire::Read(file);if(!doc)return std::unexpected(doc.error());
            auto root=Wire::Header(**doc,"GEngineAssemblies",file);if(!root)return std::unexpected(root.error());
            try{
                Fields fields{*root,nullptr,nullptr,"catalog"};fields.get("format");fields.get("version");
                std::vector<SceneContents> recipes;
                fields.list("recipes",recipes,[](Fields& f,SceneContents& c){
                    std::string name;f.str("name",name,true);c.id=NewId();
                    f.list("entities",c.entities,EntityFields,true);f.list("assemblies",c.assemblies,AssemblyFields,true);
                    if(c.assemblies.size()!=1||c.assemblies[0].name!=name)f.fail("recipe requires one matching named assembly");
                },true);
                fields.finish();return recipes;
            }catch(const std::exception& e){return std::unexpected(Error{ErrorCode::InvalidDocument,file,e.what()});}
        }
    }

    static Result<fs::path> RecipeFile(const Descriptor& project,std::string* uri=nullptr)
    {
        std::string_view location="project://Assets/Scenes/Assemblies.json";
        auto file=ResolveProjectUri(project.Root(),location);
        if(!file)return file;
        std::error_code error;
        if(!fs::exists(*file,error)){
            if(error)return std::unexpected(Error{ErrorCode::Io,*file,error.message()});
            location="project://Scenes/Assemblies.json";
            file=ResolveProjectUri(project.Root(),location);
        }
        if(uri)*uri=location;
        return file;
    }

    Result<std::vector<AssemblyRecipeInfo>> AssemblyRecipeCatalog(const Descriptor& project,std::string* catalogUri)
    {
        const auto file=RecipeFile(project,catalogUri);
        if(!file)return std::unexpected(file.error());
        std::error_code error;
        if(!fs::exists(*file,error) && !error)return std::vector<AssemblyRecipeInfo>{};
        auto recipes=ReadRecipes(*file);
        if(!recipes)return std::unexpected(recipes.error());
        std::vector<AssemblyRecipeInfo> result;result.reserve(recipes->size());
        for(const auto& recipe:*recipes){
            const auto& assembly=recipe.assemblies.front();
            result.push_back({assembly.id,assembly.name});
        }
        return result;
    }
    namespace
    {
        // Match Snapshot.build, movable and light in tools/irradiance_bake/snapshot.py.
        // A light can share an owner or an ancestor with a static mesh. Accumulate
        // the poses needed by all consumers before dropping any transform fields.
        struct LightmapInput
        {
            const EntityRecord* record{};
            bool geometry{},environment{},light{},position{},rotation{},scale{};

            std::uint64_t Id() const { return record->id; }
            EditorTransformValue Pose(EditorTransformValue t) const
            {
                if(!position)t.translation=Vec3f{0};
                if(!rotation)t.rotation=Quat{1,0,0,0};
                // A reflected axis can reverse a Spot or sun direction.
                if(!scale)t.scale=rotation?glm::sign(t.scale):Vec3f{1};
                return t;
            }
        };
        // A single contiguous allocation also serves interactive transform previews.
        using LightmapInputs=std::vector<LightmapInput>;
        LightmapInput* FindLightmapInput(LightmapInputs& inputs,std::uint64_t id)
        {
            auto i=std::ranges::lower_bound(inputs,id,{},&LightmapInput::Id);
            return i!=inputs.end() && i->Id()==id?&*i:nullptr;
        }
        bool CollectLightmapInputs(const SceneContents& src,LightmapInputs& inputs,
                                   const SceneViewSettings& view)
        {
            using K=Component::RenderLightKind;
            inputs.reserve(src.entities.size());
            for(const auto& e:src.entities)inputs.push_back({&e});
            std::ranges::sort(inputs,{},&LightmapInput::Id);
            std::uint64_t previous=0;
            for(auto& row:inputs){
                const auto& e=*row.record;
                if(e.id==previous)return false;
                previous=e.id;
                if(!e.visibility.enabled || !(e.visibility.layers & view.visibleLayers))continue;
                const bool light=e.light && e.lightEnabled && (view.MixedSurface() || e.light->intensity>0);
                if(!light && !e.mesh && !e.model && !e.visual && !e.environment)continue;
                bool movable=false;
                size_t depth=0;
                for(auto p=&e;p;){
                    if(++depth>inputs.size())return false;
                    if(p->body && p->body->rigidAttached && p->body->properties.type!=Component::BodyType::Static)
                        movable=true;
                    if(!p->parent)break;
                    const auto ancestor=FindLightmapInput(inputs,p->parent);
                    if(!ancestor)return false;
                    p=ancestor->record;
                }
                if(movable)continue;
                row.geometry=e.mesh || e.model || e.visual;
                row.environment=e.environment.has_value();
                row.light=light;
                const bool position=row.geometry || (light && e.light->kind!=K::Directional);
                const bool rotation=row.geometry || (light && e.light->kind!=K::Point);
                row.position|=position;
                row.rotation|=rotation;
                row.scale|=row.geometry;
                for(auto parent=e.parent;parent && (position || rotation);){
                    auto ancestor=FindLightmapInput(inputs,parent);
                    ancestor->position|=position;
                    ancestor->rotation=ancestor->scale=true;
                    parent=ancestor->record->parent;
                }
            }
            return true;
        }
        void NormalizeLightmapLight(Component::RenderLightComponent& light)
        {
            // The baker uses shadow casting and the sun's angular diameter.
            // Local emitter radii, filter profiles and spot map tuning are live.
            const float angle=light.shadow.sourceAngleDegrees;
            light.shadow={};
            if(light.kind==Component::RenderLightKind::Directional)light.shadow.sourceAngleDegrees=angle;
            light.spotShadow={};
            light.attenuation.angular=Component::AngularFalloff::Current;
        }
    }
    bool SceneDocument::PreviewChangesLightmap(std::span<const EditorTransformEdit> edits) const
    {
        LightmapInputs inputs;
        if(!CollectLightmapInputs(contents_,inputs,contents_.view))return true;
        for(const auto& edit:edits){
            const auto live=Scene().RenderData().Resolve(edit.entity);
            if(!live)return true;
            const auto input=FindLightmapInput(inputs,_Entity{*live,&Scene()}.GetUUID());
            if(!input || input->Pose(edit.before)!=input->Pose(edit.after))return true;
        }
        return false;
    }
    bool SceneDocument::MatchesLightmapScene(std::string_view bytes,const SceneViewSettings& candidate) const
    {
        Wire::Document doc(yyjson_read(bytes.data(),bytes.size(),0),yyjson_doc_free);
        if(!doc)return false;
        auto root=Wire::Header(*doc,"GEngineScene",project_.file);
        if(!root)return false;
        SceneContents baked;
        Fields fields{*root,nullptr,nullptr,"lightmap source"};
        try { SceneFields(fields,baked); } catch(const std::exception&) { return false; }
        const auto& a=baked.view;
        const auto& b=candidate;
        if(a.skyDegrees!=b.skyDegrees || a.iblEnabled!=b.iblEnabled || a.iblIntensity!=b.iblIntensity)return false;
        LightmapInputs source,current;
        if(!CollectLightmapInputs(baked,source,b.MixedSurface()?b:a) || !CollectLightmapInputs(contents_,current,b))return false;
        // Compare effective transport inputs by ID. Authored defaults may become
        // explicit on save and unrelated editor revisions can change row order.
        const bool mixed=b.MixedSurface();
        if(mixed && a.visibleLayers!=b.visibleLayers)return false;
        const auto entities=[mixed](const LightmapInputs& inputs){
            Wire::MutableDocument normalized(yyjson_mut_doc_new(nullptr),yyjson_mut_doc_free);
            if(!normalized)throw std::bad_alloc();
            auto* array=yyjson_mut_arr(normalized.get());
            yyjson_mut_doc_set_root(normalized.get(),array);
            for(const auto& input:inputs){
                if(!input.geometry && !input.environment && !input.light && !input.rotation)continue;
                EntityRecord e;
                e.id=input.Id();
                const auto& record=*input.record;
                e.parent=record.parent;
                e.transform=input.Pose(record.transform);
                if(mixed)e.visibility=record.visibility;
                if(input.geometry){
                    e.mesh=record.mesh;
                    e.model=record.model;
                    e.visual=record.visual;
                }
                if(input.environment)e.environment=record.environment;
                if(input.light){
                    e.light=record.light;
                    if(!mixed)NormalizeLightmapLight(*e.light);
                }
                auto* row=yyjson_mut_obj(normalized.get());
                if(!row || !yyjson_mut_arr_append(array,row))throw std::bad_alloc();
                Fields f{nullptr,normalized.get(),row,"lightmap entity"};
                EntityFields(f,e);
            }
            return normalized;
        };
        auto left=entities(source), right=entities(current);
        return yyjson_mut_equals(yyjson_mut_doc_get_root(left.get()),yyjson_mut_doc_get_root(right.get()));
    }
    Result<std::unique_ptr<SceneDocument>> SceneDocument::Open(const Descriptor& project,EngineContext& context)
    {
        auto doc=BeginOpen(project,context);
        if(!doc)return doc;
        for(;;){
            auto done=(*doc)->AdmitOpeningStep();
            if(!done)return std::unexpected(done.error());
            if(*done)return doc;
        }
    }

    Result<std::unique_ptr<SceneDocument>> SceneDocument::BeginOpen(const Descriptor& project, EngineContext& context)
    {
        auto result = StageOpen(project, context);
        if (!result) return result;
        if (auto ready = (*result)->AdmitOpeningView(); !ready) return std::unexpected(ready.error());
        return result;
    }

    Result<std::unique_ptr<SceneDocument>> SceneDocument::StageSandbox(Descriptor project, EngineContext& context)
    {
        project.startupScene.clear();
        auto result=std::unique_ptr<SceneDocument>(new SceneDocument(std::move(project),context));
        result->contents_.id=NewId();
        if(auto ready=result->InitializeOpening();!ready)return std::unexpected(ready.error());
        return result;
    }

    Result<std::unique_ptr<SceneDocument>> SceneDocument::StageOpen(const Descriptor& project, EngineContext& context)
    {
        auto path=ResolveProjectUri(project.Root(),project.startupScene);
        if(!path)return std::unexpected(path.error());
        try{
            auto result=std::unique_ptr<SceneDocument>(new SceneDocument(project,context));
            auto data=ReadScene(*path,&result->diskBytes_);if(!data)return std::unexpected(data.error());
            for(auto& entity:data->entities)if(entity.body && entity.body->colliderAttached && entity.body->fit){
                if(auto* hull=std::get_if<ConvexHullShapeDesc>(&entity.body->collider)){
                    if(hull->points.size()<4 || hull->points.size()>256)
                        return std::unexpected(Error{ErrorCode::InvalidDocument,*path,"A generated hull requires 4–256 stored vertices."});
                    if(auto prepared=PrepareColliderHull(*hull,entity.transform.scale);!prepared)
                        return std::unexpected(Error{ErrorCode::InvalidDocument,*path,std::string(prepared.error().message)});
                }
            }
            result->contents_=std::move(*data);
            if(auto ready=result->InitializeOpening();!ready)return std::unexpected(ready.error());
            return result;
        }catch(const std::exception& e){return std::unexpected(Error{ErrorCode::InvalidDocument,*path,e.what()});}
    }

    Result<SceneContents> SceneDocument::ReadPreview(const Descriptor& project,std::string_view uri)
    {
        auto file=ResolveProjectUri(project.Root(),uri);
        if(!file)return std::unexpected(file.error());
        return ReadScene(*file);
    }

    Result<std::unique_ptr<SceneDocument>> SceneDocument::BeginPreview(std::string uri,SceneContents&& saved,
        std::shared_ptr<PreparedDirectionalLightmap> lightmap) const
    {
        auto project=project_;
        project.startupScene=std::move(uri);
        auto preview=std::unique_ptr<SceneDocument>(new SceneDocument(std::move(project),context_));
        preview->contents_=std::move(saved);
        if (auto ready = preview->InitializeOpening(); !ready) return std::unexpected(ready.error());
        if (auto ready = preview->AdmitOpeningView(std::move(lightmap)); !ready) return std::unexpected(ready.error());
        return preview;
    }

    Result<void> SceneDocument::SaveAs(std::string name)
    {
        if(name.ends_with(".gescene"))name.resize(name.size()-8);
        if(auto valid=ValidateName(name);!valid)return valid;
        std::string uri="project://Assets/Scenes/"+name+".gescene";
        auto file=ResolveProjectUri(project_.Root(),uri);
        if(!file)return std::unexpected(file.error());
        if(!Scene().IsPaused())return std::unexpected(Error{ErrorCode::Conflict,*file,"Pause the working scene before saving."});
        if(auto ready=CheckLightingForSave();!ready)return ready;
        std::error_code ec;
        fs::create_directories(file->parent_path(),ec);
        if(ec)return std::unexpected(Error{ErrorCode::Io,*file,ec.message()});
        // A first save keeps the live identity. Save As on a named document
        // forks its scene ID, retaining all entity and asset references.
        auto copy=contents_;
        if(!Untitled())copy.id=NewId();
        if(auto write=WriteScene(*file,copy,&diskBytes_,true);!write)return write;
        contents_.id=copy.id;
        project_.startupScene=std::move(uri);
        savedRevision_=revision_;
        return {};
    }

    Result<void> SceneDocument::Save()
    {
        auto file=ResolveProjectUri(project_.Root(),project_.startupScene);if(!file)return std::unexpected(file.error());
        if(!Scene().IsPaused())return std::unexpected(Error{ErrorCode::Conflict,*file,"Pause the working scene before saving."});
        std::string actual;
        auto previous=Wire::Read(*file,&actual);if(!previous)return std::unexpected(previous.error());
        if(actual!=diskBytes_)return std::unexpected(Error{ErrorCode::Conflict,*file,"Scene file changed since it was opened or saved."});
        if(auto ready=CheckLightingForSave();!ready)return ready;
        if(auto write=WriteScene(*file,contents_,&diskBytes_);!write)return write;
        savedRevision_=revision_;return {};
    }

    void SceneDocument::NameNewEntities(std::span<EntityRecord> created) const
    {
        if (created.size()==1 && std::ranges::none_of(contents_.entities,[&](const auto& e) {
            return e.parent==created.front().parent && e.name==created.front().name;
        })) return;

        struct Siblings {
            std::unordered_set<std::string> names;
            std::unordered_map<std::string,std::size_t> nextSuffix;
        };
        std::unordered_map<std::uint64_t,Siblings> parents;
        for (const auto& e:created) parents.try_emplace(e.parent);
        for (const auto& e:contents_.entities)
            if (auto group=parents.find(e.parent);group!=parents.end()) group->second.names.insert(e.name);
        // Reserve every available authored name before generating a suffix for conflicts.
        // A legacy duplicate earlier in a copied subtree must not displace a later named sibling.
        std::vector<EntityRecord*> conflicts;
        for (auto& e:created)
            if (!parents.at(e.parent).names.insert(e.name).second) conflicts.push_back(&e);
        for (auto* entity:conflicts) {
            auto& e=*entity;
            auto& group=parents.at(e.parent);
            std::string base=e.name;
            const auto tail=base.rfind(" (");
            if (tail!=std::string::npos && tail>0 && base.back()==')') {
                const auto digits=std::string_view(base).substr(tail+2,base.size()-tail-3);
                if (!digits.empty() && digits.front()!='0' && digits.find_first_not_of("0123456789")==digits.npos)
                    base.resize(tail);
            }
            auto& suffix=group.nextSuffix[base];
            do { e.name=std::format("{} ({})",base,++suffix); } while (!group.names.insert(e.name).second);
        }
    }

    Result<std::uint64_t> SceneDocument::PlaceAssembly(std::string_view name,Vec3f offset)
    {
        auto source=RecipeFile(project_);if(!source)return std::unexpected(source.error());
        const auto& file=*source;
        auto recipes=ReadRecipes(file);if(!recipes)return std::unexpected(recipes.error());
        auto it=std::find_if(recipes->begin(),recipes->end(),[&](const auto& c){return c.assemblies.front().name==name;});
        if(it==recipes->end())return std::unexpected(Error{ErrorCode::InvalidDocument,file,"Unknown assembly recipe."});
        try{
            RemapObjects(*it,offset);NameNewEntities(it->entities);const auto id=it->assemblies.front().id;
            auto next=contents_;
            next.entities.insert(next.entities.end(),it->entities.begin(),it->entities.end());
            next.assemblies.push_back(std::move(it->assemblies.front()));
            if(auto r=CommitContents(std::move(next));!r)return std::unexpected(r.error());
            return id;
        }catch(const std::exception& e){return std::unexpected(Error{ErrorCode::InvalidDocument,file,e.what()});}
    }

    Result<SceneContents> SceneDocument::CopyEntities(std::span<const std::uint64_t> selection) const
    {
        auto fail=[&](std::string reason){return std::unexpected(Error{ErrorCode::Conflict,project_.file,std::move(reason)});};
        if(selection.empty())return fail("Select an entity or assembly first.");
        std::unordered_map<std::uint64_t,std::vector<std::uint64_t>> children;
        std::unordered_set<std::uint64_t> live,members,assemblies;
        for(const auto& e:contents_.entities){live.insert(e.id);children[e.parent].push_back(e.id);}
        std::vector<std::uint64_t> pending;
        for(auto id:selection){
            if(live.contains(id)){pending.push_back(id);continue;}
            auto a=std::ranges::find(contents_.assemblies,id,&SceneAssembly::id);
            if(a==contents_.assemblies.end())return fail("The selection has changed.");
            assemblies.insert(id);pending.insert(pending.end(),a->members.begin(),a->members.end());
        }
        while(!pending.empty()){
            auto id=pending.back();pending.pop_back();
            if(!members.insert(id).second)continue;
            if(auto list=children.find(id);list!=children.end())pending.insert(pending.end(),list->second.begin(),list->second.end());
        }
        SceneContents result;result.id=contents_.id;
        for(const auto& e:contents_.entities)if(members.contains(e.id))result.entities.push_back(e);
        for(const auto& a:contents_.assemblies){
            if(!std::ranges::any_of(a.members,[&](auto id){return members.contains(id);}))continue;
            if(!assemblies.contains(a.id)&&!std::ranges::all_of(a.members,[&](auto id){return members.contains(id);}))
                return fail("Select the entire connected assembly to keep its references intact.");
            result.assemblies.push_back(a);
        }
        return result;
    }

    Result<std::uint64_t> SceneDocument::PasteEntities(const SceneContents& source,std::vector<std::uint64_t>* newRoots)
    {
        if(source.id!=contents_.id || source.entities.empty())
            return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The clipboard belongs to a different scene or is empty."});
        auto copy=source;
        std::unordered_set<std::uint64_t> members;
        for(const auto& e:copy.entities)members.insert(e.id);
        std::vector<std::size_t> roots;
        for(size_t i=0;i<copy.entities.size();++i){
            auto& e=copy.entities[i];
            if(members.contains(e.parent))continue;
            if(e.parent && !Find(e.parent))return std::unexpected(Error{ErrorCode::Conflict,project_.file,"The original parent is unavailable."});
            roots.push_back(i);
        }
        if(roots.empty())return std::unexpected(Error{ErrorCode::Conflict,project_.file,"No valid hierarchy root in the clipboard."});
        try {RemapObjects(copy,{},true);NameNewEntities(copy.entities);}
        catch(const std::exception& e){return std::unexpected(Error{ErrorCode::InvalidDocument,project_.file,e.what()});}
        for(auto& a:copy.assemblies)a.name+=" Copy";
        const auto selected=copy.assemblies.empty()?copy.entities[roots.front()].id:copy.assemblies.front().id;
        std::vector<std::uint64_t> published;
        if(newRoots && copy.assemblies.empty())for(auto index:roots)published.push_back(copy.entities[index].id);
        const auto single=copy.entities.size()==1&&copy.assemblies.empty()?selected:0;
        auto next=contents_;
        next.entities.append_range(std::move(copy.entities));next.assemblies.append_range(std::move(copy.assemblies));
        if(auto r=CommitContents(std::move(next),single);!r)return std::unexpected(r.error());
        if(newRoots)*newRoots=std::move(published);
        return selected;
    }

    Result<void> SceneDocument::DeleteEntities(std::span<const std::uint64_t> selection)
    {
        auto cut=CopyEntities(selection);if(!cut)return std::unexpected(cut.error());
        std::unordered_set<std::uint64_t> removed;
        for(const auto& e:cut->entities)removed.insert(e.id);
        for(const auto& a:cut->assemblies)removed.insert(a.id);
        auto next=contents_;
        std::erase_if(next.entities,[&](const auto& e){return removed.contains(e.id);});
        std::erase_if(next.assemblies,[&](const auto& a){return removed.contains(a.id);});
        return CommitContents(std::move(next),removed.size()==1?*removed.begin():0);
    }

    Result<std::uint64_t> SceneDocument::Duplicate(std::uint64_t id)
    {
        auto copy=CopyEntities({&id,1});if(!copy)return std::unexpected(copy.error());
        if(copy->entities.size()==1 && copy->assemblies.empty() && !copy->entities.front().body && !copy->entities.front().model && !copy->entities.front().light && !copy->entities.front().parent)
            return DuplicateVisual(copy->entities.front());
        return PasteEntities(*copy);
    }

    Result<void> InstantiateSandbox(const Descriptor& project,const fs::path& directory)
    {
        const auto manifest=directory/"template.json";
        auto parsed=Wire::Read(manifest);if(!parsed)return std::unexpected(parsed.error());
        auto header=Wire::Header(**parsed,"GEngineTemplate",manifest);if(!header)return std::unexpected(header.error());
        try{
            Fields f{*header,nullptr,nullptr,"template"};f.get("format");f.get("version");
            std::string templateId,name,scene,assemblies;
            f.str("templateId",templateId,true);f.str("name",name,true);f.str("scene",scene,true);f.str("assemblies",assemblies,true);
            if(templateId!="Sandbox"||name.empty())f.fail("unsupported template");
            auto* initializeAssets=f.get("initializeAssets");
            if(initializeAssets && !yyjson_is_bool(initializeAssets))f.fail("initializeAssets must be a boolean");
            auto source=[&](std::string_view relative){auto result=ResolveProjectUri(directory,"project://"+std::string(relative));
                if(!result)f.fail(result.error().detail);return *result;};
            auto contents=ReadScene(source(scene));if(!contents)return std::unexpected(contents.error());
            // Installed packages select their licensed source set before project creation.
            // A development template keeps that alternative as packaging metadata.
            if(auto* profile=f.get("distributionProfile");profile && !yyjson_is_obj(profile))f.fail("invalid distribution profile");
            struct EntityName {std::uint64_t id{};std::string name;std::optional<InstalledVisual> visual;};std::vector<EntityName> names;
            f.list("entityNames",names,[](Fields& row,EntityName& name){
                row.id("id",name.id);row.str("name",name.name,true);row.optional("installedVisual",name.visual,InstalledVisualFields);
            });
            for(const auto& label:names){
                auto entity=std::ranges::find(contents->entities,label.id,&EntityRecord::id);
                if(entity==contents->entities.end() || label.name.empty())f.fail("invalid seed entity label");
                entity->name=label.name;
                if(label.visual){
                    if(!entity->visual)f.fail("visual override requires an installed visual component");
                    entity->visual=label.visual;
                }
            }
            RemapObjects(*contents);
            const auto output=ResolveProjectUri(project.Root(),project.startupScene);if(!output)return std::unexpected(output.error());
            fs::create_directories(output->parent_path());
            auto catalog=source(assemblies);if(auto checked=ReadRecipes(catalog);!checked)return std::unexpected(checked.error());
            fs::copy_file(catalog,output->parent_path()/"Assemblies.json");
            if(initializeAssets && !yyjson_get_bool(initializeAssets)){
                if(!contents->entities.empty() || !contents->assemblies.empty())f.fail("An empty Sandbox requires an empty authored scene");
                fs::create_directories(project.Root()/"Assets"/"Environments");
                return WriteScene(*output,*contents);
            }
            std::unordered_map<std::uint64_t,SceneAssetRef> replacements;
            struct ImageImport { std::uint64_t id{};std::string source;TextureRole role{}; };
            std::vector<ImageImport> images;
            f.list("installedImages",images,[](Fields& item,ImageImport& image){
                item.id("id",image.id);item.str("source",image.source,true);
                item.choice("role",image.role,{"BaseColor","Emissive","Normal","Scalar","PackedORM"},true);
                item.object("credit",[](Fields& s){
                    std::string page,author,license,hash,libraryPath;
                    s.str("page",page,true);s.str("author",author,true);s.str("license",license,true);s.str("sha256",hash,true);
                    s.str("libraryPath",libraryPath,true);
                    if(page.empty() || author.empty() || license.empty() || hash.size()!=64) s.fail("incomplete source credit");
                },false);
            });
            std::uint64_t completedImages{};
            for(const auto& image:images){
                InitializationProgress::Report(InitializationProgress::Stage::Scene,"Preparing project textures",completedImages,images.size());
                auto installed=RuntimeAssets::TryFile(image.source);
                if(!installed)f.fail("missing installed image "+image.source);
                TextureRecord settings;settings.role=image.role;
                settings.colorSpace=image.role>=TextureRole::Normal?Asset::TextureColorSpace::Linear:Asset::TextureColorSpace::SRGB;
                settings.orientation=Asset::TextureDesc{}.orientation;
                auto fresh=ImportTexture(project,PathFromUtf8(*installed),std::move(settings));
                if(!fresh)return std::unexpected(fresh.error());
                if(!replacements.emplace(image.id,*fresh).second)f.fail("duplicate seed image ID");
                ++completedImages;
            }
            InitializationProgress::Report(InitializationProgress::Stage::Scene,"Preparing project textures",completedImages,images.size());
            auto* files=f.get("files",true);if(!yyjson_is_arr(files))f.fail("files must be an array");
            std::size_t i,n;yyjson_val* value;
            yyjson_arr_foreach(files,i,n,value){
                auto relative=Wire::String(value);auto from=source(relative);
                if(from.extension()!=".gematerial")f.fail("unsupported declared seed document");
                auto mat=Wire::Read(from);if(!mat)return std::unexpected(mat.error());
                auto root=Wire::Header(**mat,"GEngineMaterial",from);if(!root)return std::unexpected(root.error());
                auto id=ParseId(Wire::String(yyjson_obj_get(*root,"id")),from);if(!id)return std::unexpected(id.error());
                SceneAssetRef fresh{NewId(),"project://"+std::string(relative)};
                auto target=ResolveProjectUri(project.Root(),fresh.uri);if(!target)return std::unexpected(target.error());
                fs::create_directories(target->parent_path());
                Wire::MutableDocument copy(yyjson_doc_mut_copy(mat->get(),nullptr),yyjson_mut_doc_free);
                if(!copy||!yyjson_mut_obj_put(yyjson_mut_doc_get_root(copy.get()),yyjson_mut_str(copy.get(),"id"),
                    yyjson_mut_strcpy(copy.get(),FormatId(fresh.id).c_str())))throw std::bad_alloc();
                if(!replacements.emplace(*id,fresh).second)f.fail("duplicate seed asset ID");
                if(auto written=Wire::Write(*target,*copy);!written)return written;
            }
            struct SeedImport {std::uint64_t id{};std::string source;};std::vector<SeedImport> imports;
            struct SeedMaterial { std::string uri;MaterialRecord record; };
            std::vector<SeedMaterial> materials;
            f.list("materials",materials,[&](Fields& item,SeedMaterial& m){
                item.str("uri",m.uri,true);
                item.object("asset",[&](Fields& fields){Wire::MaterialFields(fields,project,m.record);});
            });
            for(auto& [uri,mat]:materials){
                const auto key=mat.id;mat.id=NewId();
                for(auto& slot:mat.bindings)if(slot)slot->asset=replacements.at(slot->asset.id);
                if(!replacements.emplace(key,SceneAssetRef{mat.id,uri}).second)f.fail("duplicate seed material ID");
                if(auto written=WriteMaterial(project,uri,mat);!written)return written;
            }
            f.list("modelImports",imports,[](Fields& item,SeedImport& b){item.id("id",b.id);item.str("source",b.source,true);},true);
            f.finish();
            for(const auto& seed:imports){
                auto model=ImportModel(project,source(seed.source));if(!model)return std::unexpected(model.error());
                if(!replacements.emplace(seed.id,SceneAssetRef{model->id,model->uri}).second)f.fail("duplicate seed model ID");
            }
            auto remap=[&](SceneAssetRef& asset){if(asset.id)asset=replacements.at(asset.id);};
            for(auto& e:contents->entities){
                if(e.mesh)remap(e.mesh->material);
                if(e.model){remap(e.model->asset);for(auto& o:e.model->overrides)remap(o.material);}
            }
            return WriteScene(*output,*contents);
        }catch(const std::exception& e){return std::unexpected(Error{ErrorCode::InvalidDocument,manifest,e.what()});}
    }
}
