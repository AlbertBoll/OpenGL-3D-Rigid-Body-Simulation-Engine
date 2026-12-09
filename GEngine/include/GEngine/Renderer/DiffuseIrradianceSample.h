#pragma once

#include <glm/vec3.hpp>
#include <array>

namespace GEngine
{
    // A static second diffuse sample for a region with different occlusion.
    // Coefficients are RGB triples in the world-space, orthonormal real SH9
    // basis, after cosine convolution divided by pi. Their units match the
    // unscaled scene capture, independent of the GPU cubemap's storage scale.
    struct DiffuseIrradianceSample
    {
        glm::vec3 origin{}, minimum{}, maximum{};
        std::array<float,27> coefficients{};
        float blendDistance = .5f;
        bool operator==(const DiffuseIrradianceSample&) const = default;
    };
}
