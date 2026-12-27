#pragma once

#include "Mesh/GpuMesh.h"
#include "Scene/RenderState.h"
#include <glad/glad.h>
namespace GEngine::GeometryArena {
    struct Range {
        GLuint vao{};
        GLenum type{};
        unsigned firstIndex{};
        GLint baseVertex{};
        GLuint elements{},indexCapacity{};
    };
    struct Command {
        GLuint count, instances, firstIndex;
        GLint baseVertex;
        GLuint baseInstance;
    };
    static_assert(sizeof(Command)==20);
    bool SupportsObjectDraws();
    Range Resolve(const GpuMesh& mesh);

    // A compact fit of a static triangle range, independent of its material.
    // Mesh-wide bounds can include several unrelated walls and their trim.
    struct PlanePatch {
        glm::vec3 origin{}, normal{}, lo{}, hi{};
        float area{}, deviation{};
    };
    struct SurfaceRange {
        glm::vec3 lo{}, hi{};
        float area{};
        std::vector<PlanePatch> planes;
    };
    const SurfaceRange* Surface(const GpuMesh&,std::size_t submesh);
}

namespace GEngine::ShadowGeometry {
    struct Part { unsigned first{}, count{}; LocalBounds local; WorldBounds world; };
    struct Geometry {
        GLuint vao{}; GLenum type{}; GLint base{}; unsigned first{};
        std::vector<Part> parts;
        Math::Mat4 matrix{1.f}; bool transformed{};
    };
    Geometry* Find(const GpuMesh&,std::size_t,const Math::Mat4&);
}
