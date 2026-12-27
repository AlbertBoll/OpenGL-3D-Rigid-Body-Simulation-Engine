#pragma once
#include "Renderer/SpotShadowSettings.h"

#include "Assets/AssetHandle.h"
#include <array>
#include <concepts>
#include <cstdint>
#include <optional>

namespace GEngine
{
    struct EntityRenderTag;
    // The shared identity model: 32-bit slot, 64-bit generation, 64-bit domain.
    // Default construction is invalid. This is not a packed picking pixel.
    using EntityRenderId = Asset::AssetHandle<EntityRenderTag>;

    enum class ToneMapping : std::uint8_t { PbrNeutral, RawClipping, AgX, Filmic };
    constexpr bool ValidToneMapping(ToneMapping value) noexcept
    {
        return value == ToneMapping::PbrNeutral || value == ToneMapping::RawClipping ||
               value == ToneMapping::AgX || value == ToneMapping::Filmic;
    }

    namespace Component
    {
        // One mesh submesh/material pairing. Resources are resolved after publication,
        // outside ECS; components neither own GPU resources nor bind textures/programs.
        struct MeshRendererComponent
        {
            Asset::MeshHandle mesh;
            Asset::MaterialInstanceHandle material;
            std::uint32_t submesh = 0;
            bool castShadows = true;
            bool receiveShadows = true;
            bool pickable = true;
            bool operator==(const MeshRendererComponent&) const = default;
        };

        struct VisibilityComponent
        {
            bool enabled = true;
            std::uint32_t layers = ~std::uint32_t{0};
            bool operator==(const VisibilityComponent&) const = default;
        };

        enum class CameraProjection { Perspective, Orthographic };
        constexpr bool ValidExposureEV(float value) noexcept { return value >= -8.f && value <= 8.f; }

        // Authored lens and exposure. Pose comes from the entity transform; viewport
        // dimensions, matrices, camera selection and target ownership belong to consumers.
        struct RenderCameraComponent
        {
            CameraProjection projection = CameraProjection::Perspective;
            float verticalFovRadians = 0.785398163f;
            float orthographicHeight = 10.f;
            float nearPlane = 0.1f;
            float farPlane = 1000.f;
            std::uint32_t visibleLayers = ~std::uint32_t{0};
            bool primary = true;
            ToneMapping toneMapping = ToneMapping::PbrNeutral;
            float exposureEV = 0.f;
            float shiftY = 0.f;
            bool operator==(const RenderCameraComponent&) const = default;
        };

        enum class RenderLightKind { Directional, Point, Spot };
        enum class LightShadowQuality : std::uint8_t { World, Low, Medium, High };
        enum class LightShadowFilter : std::uint8_t { Profile, Pcf, ContactHardening, Hard };
        struct ShadowAppearance
        {
            LightShadowQuality quality = LightShadowQuality::World;
            LightShadowFilter filter = LightShadowFilter::Profile; // Authored fallback in the world's Per Light mode.
            std::optional<LightShadowFilter> filterOverride;
            float sourceAngleDegrees = .53f; // Full angular diameter.
            float sourceRadius = .05f;       // Metres.
            constexpr LightShadowFilter EffectiveFilter(LightShadowFilter world) const noexcept
            {
                return filterOverride.value_or(world==LightShadowFilter::Profile ? filter : world);
            }
            constexpr bool Valid(RenderLightKind kind) const noexcept
            {
                return kind <= RenderLightKind::Spot && quality <= LightShadowQuality::High && filter <= LightShadowFilter::Hard
                    && (!filterOverride || *filterOverride <= LightShadowFilter::Hard)
                    && sourceAngleDegrees >= 0.f && sourceAngleDegrees <= 20.f
                    && sourceRadius >= 0.f && sourceRadius <= 100.f;
            }
            bool operator==(const ShadowAppearance&) const = default;
        };
        enum class DistanceFalloff : std::uint8_t { Current, Smooth, Linear, Quadratic };
        enum class AngularFalloff : std::uint8_t { Current, Linear, Quadratic };

        struct LightAttenuation
        {
            static constexpr float CurrentFadeStart = .5f; // Fraction of the authored range.
            float fadeStart = CurrentFadeStart;
            DistanceFalloff distance = DistanceFalloff::Current;
            AngularFalloff angular = AngularFalloff::Current;

            constexpr bool Valid() const
            {
                return distance <= DistanceFalloff::Quadratic && angular <= AngularFalloff::Quadratic
                    && fadeStart >= 0.f && fadeStart < 1.f;
            }
            constexpr float InverseFadeWidth() const
            {
                return distance == DistanceFalloff::Current ? 2.f : 1.f / (1.f - fadeStart);
            }
            bool operator==(const LightAttenuation&) const = default;
        };

        // Linear color and authored intensity/range/cone intent. Pose is supplied by
        // the transform. Shadow targets, uniforms and light ordering are renderer work.
        struct RenderLightComponent
        {
            RenderLightKind kind = RenderLightKind::Directional;
            std::array<float, 3> color{1.f, 1.f, 1.f};
            float intensity = 1.f;
            float range = 10.f;
            float innerConeRadians = 0.4f;
            float outerConeRadians = 0.6f;
            bool castShadows = false;
            SpotShadowSettings spotShadow;
            LightAttenuation attenuation;
            ShadowAppearance shadow;
            bool operator==(const RenderLightComponent&) const = default;
        };

        template<class T>
        concept RenderDataComponent = std::same_as<T, MeshRendererComponent>
            || std::same_as<T, VisibilityComponent> || std::same_as<T, RenderCameraComponent>
            || std::same_as<T, RenderLightComponent>;
    }
}
