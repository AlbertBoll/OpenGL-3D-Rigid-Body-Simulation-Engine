#pragma once

// Backend-private access for existing renderer implementations and driver fixtures.
// Never include this file from a normal consumer header.
#include "Assets/Shaders/Shader.h"
#include "Core/RenderCounters.h"
#include <functional>
#include <map>
#include <thread>
#include <glad/glad.h>
#include <sdl2/SDL.h>

namespace GEngine::Asset
{
    struct ShaderStorage
    {
        GLuint program{};
        bool linked{};
        SDL_GLContext context{};
        // Captured only for real GPU owners; empty/CPU-only owner retirement has
        // no platform import. The callback still checks the actual current context.
        decltype(&SDL_GL_GetCurrentContext) currentContext{};
        std::thread::id thread;
        std::map<std::string, GLint, std::less<>> uniforms;
        // Only the legacy manager allows one-shot setters. Replay their
        // current values by name when the linked program is replaced.
        using Assignments = std::map<std::string, std::function<void(GLint)>, std::less<>>;
        std::unique_ptr<Assignments> assignments;
        std::vector<GLuint> stages;
        // Both optional receivers belong to this generation and retire with it.
        // Only sparse surfaces need the separate finite directional kernel.
        Shader profileReceiver, finiteSunReceiver;
        bool submitted{};
        ~ShaderStorage();
        void RequireOwner() const noexcept;
        void RetireStages() noexcept;
    };
    struct ShaderBackendAccess
    {
        static std::weak_ptr<ShaderStorage> Observe(const Shader& shader) { return shader.m_Storage; }
        static std::optional<ShaderStage> FileType(std::string_view file);
        static Shader Share(std::shared_ptr<ShaderStorage> owner)
        {
            Shader view;
            view.m_Storage = std::move(owner);
            RequireBindable(view);
            return view;
        }
        // First admission only. The producer has completed all commands and
        // parked. There are no references, pending stages or previous users.
        static void Adopt(Shader& candidate, SDL_GLContext producer) noexcept
        {
            auto& fresh = *candidate.m_Storage;
            AssetDetail::RequireInvariant(producer && fresh.context == producer && fresh.linked &&
                fresh.stages.empty() && candidate.m_Storage.use_count() == 1);
            fresh.thread = std::this_thread::get_id();
            fresh.context = SDL_GL_GetCurrentContext();
            fresh.RequireOwner();
#if GENGINE_RENDER_COUNTERS
            RenderCounters::Detail::Created(RenderCounters::Resource::Program, 1, &fresh.program);
#endif
        }
        static ShaderResult Compile(Shader&, const std::string&, ShaderStage, const char*, bool defer);
        static ShaderResult FinishLink(Shader&);
        static ShaderCreationResult Submit(const ShaderVariantSource&, bool retrievable = false,
                                           double* linkSubmitMs = nullptr);
        static ShaderCreationResult LoadBinary(GLenum, std::span<const std::byte>);
        static bool Complete(const Shader&);
        static ShaderResult CheckLink(Shader&, const ShaderVariantSource&);
        // The shared slot and its profile relationship survive the exchange.
        // The candidate takes ownership of the displaced GL name for deletion.
        // Called only while the producer is parked after glFinish. The two
        // context owners do not move. Only detached, linked names transfer.
        static void Exchange(ShaderStorage& slot, Shader& candidate, SDL_GLContext producer) noexcept
        {
            auto& fresh = *candidate.m_Storage;
            slot.RequireOwner();
            AssetDetail::RequireInvariant(producer && fresh.context == producer && fresh.linked &&
                fresh.stages.empty() && slot.linked && candidate.m_Storage.use_count() == 1);
            RenderCounters::ExchangeProgram(slot.program, fresh.program);
            std::swap(slot.program, fresh.program);
            slot.uniforms.swap(fresh.uniforms);
            slot.submitted = false;
        }
        static GLuint Program(const Shader& shader) noexcept
        { return shader.m_Storage ? shader.m_Storage->program : 0; }
        static void RequireBindable(const Shader& shader)
        { AssetDetail::RequireInvariant(shader.IsLinked()); shader.m_Storage->RequireOwner(); }
        static Shader ShareLinked(const Shader& shader)
        {
            return Share(shader.m_Storage);
        }
        static const auto& Uniforms(const Shader& shader) { return shader.m_Storage->uniforms; }
        static void SetProfileReceiver(Shader& owner, Shader receiver, bool finiteSun = false)
        {
            auto& slot = finiteSun ? owner.m_Storage->finiteSunReceiver : owner.m_Storage->profileReceiver;
            slot = std::move(receiver);
        }
        static const Shader* ProfileReceiver(const Shader& owner, bool finiteSun = false) noexcept
        {
            const auto& slot = finiteSun ? owner.m_Storage->finiteSunReceiver : owner.m_Storage->profileReceiver;
            return slot.IsLinked() ? &slot : nullptr;
        }
        static bool Submitted(const Shader& shader) noexcept { return shader.m_Storage->submitted; }
        static void RecordSubmission(const Shader& shader) noexcept { shader.m_Storage->submitted = true; }
        static void BindTexture(Shader& shader, const char* uniform, GLenum target, GLuint name, GLuint unit);
    };
}
