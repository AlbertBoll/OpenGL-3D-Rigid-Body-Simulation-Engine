#pragma once

#include "ProgramBinaryCache.h"

namespace GEngine::SceneShaders
{
    // On some drivers the link-status query locks even unrelated contexts
    // in the process. Only packed text goes to the isolated GL driver. The
    // parent never uses a foreign GL object, file path or uniform location.
    namespace CompilerProtocol
    {
        // A small window of independent receiver links can occupy the
        // driver's compiler threads. Source and response transport stays
        // strictly serial, with one bounded mapping and no second scheduler.
        constexpr unsigned Window = 4;
        enum class Command : unsigned { Link, Issue, Collect };
        struct Timing
        {
            double submitMs, linkMs, completionMs, checkMs, reflectMs, exportMs;
            unsigned polls;
        };
        struct Pending
        {
            Asset::ShaderVariantSource source;
            Asset::Shader shader;
            double submitMs{}, linkMs{};
        };
        struct Message
        {
            static constexpr unsigned Version = 3;
            Command command;
            unsigned slot;
            unsigned version, count, length, format;
            struct Stage { unsigned type, length; } stages[6];
            Digest driver, layout;
            enum class Result : unsigned { Request, Issued, Linked, Failed, Unsupported } result;
            unsigned failedStage;
            Timing timing;
            std::byte payload[Binary::MaxBytes];
        };
        static_assert(std::is_trivial_v<Message>);

        struct Handle
        {
            HANDLE value{};
            Handle() = default;
            Handle(const Handle&) = delete;
            ~Handle() { if (value) CloseHandle(value); }
        };
        struct View
        {
            Message* data{};
            View() = default;
            View(const View&) = delete;
            ~View() { if (data) UnmapViewOfFile(data); }
            bool Map(HANDLE section)
            {
                data = static_cast<Message*>(MapViewOfFile(section, FILE_MAP_WRITE, 0, 0, sizeof(Message)));
                return data != nullptr;
            }
        };

        inline void Compile(Message& message, const Driver& driver, std::array<Pending, Window>& pending)
        {
            using Backend = Asset::ShaderBackendAccess;
            message.result = Message::Result::Unsupported;
            if (message.version != Message::Version || driver.identity != message.driver ||
                (message.command != Command::Link && message.slot >= Window)) return;
            const auto fail = [&](const Asset::ShaderError& error) {
                message.result = Message::Result::Failed;
                message.failedStage = error.shaderType ? unsigned(*error.shaderType) : 0;
                message.length = unsigned((std::min)(error.log.size(), size_t{65536}));
                std::memcpy(message.payload, error.log.data(), message.length);
            };
            Pending work;
            if (message.command == Command::Collect)
            {
                work = std::move(pending[message.slot]);
                if (!Backend::Program(work.shader)) return;
                glFlush();
            }
            else
            {
                if (!message.count || message.count > 6 || message.length > sizeof(message.payload)) return;
                size_t offset{};
                for (unsigned i = 0; i < message.count; ++i)
                {
                    const auto [type, length] = message.stages[i];
                    if (type < 1 || type > 6 || !length || length > message.length - offset) return;
                    work.source.stages.push_back({Asset::ShaderStage(type),
                        std::string(reinterpret_cast<const char*>(message.payload + offset), length), {}});
                    offset += length;
                }
                if (offset != message.length) return;
                const auto start = std::chrono::steady_clock::now();
                auto shader = Backend::Submit(work.source, true, &work.linkMs);
                work.submitMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now()-start).count();
                if (!shader) return fail(shader.error());
                work.shader = std::move(*shader);
                if (message.command == Command::Issue)
                {
                    pending[message.slot] = std::move(work);
                    message.result = Message::Result::Issued;
                    return;
                }
            }
            // Even after COMPLETION_STATUS the final link check can be
            // expensive. Keep both operations on this isolated context.
            using Timer = std::chrono::steady_clock;
            auto last = Timer::now();
            const auto lap = [&] {
                const auto now = Timer::now();
                return std::chrono::duration<double, std::milli>(now-std::exchange(last,now)).count();
            };
            auto& time = message.timing;
            time = {work.submitMs-work.linkMs, work.linkMs};
            if (GLAD_GL_ARB_parallel_shader_compile || GLAD_GL_KHR_parallel_shader_compile)
            {
                glFlush();
                // Bound polling even in the child. The final status remains
                // authoritative even on drivers that never signal the hint.
                do {
                    ++time.polls;
                    if (Backend::Complete(work.shader)) break;
                    SDL_Delay(1);
                } while (Timer::now()-last < std::chrono::seconds(15));
            }
            time.completionMs = lap();
            if (auto status = Backend::CheckLink(work.shader, work.source); !status) return fail(status.error());
            time.checkMs = lap();
            const auto layout = Inspect(Backend::Program(work.shader), work.source.stages);
            time.reflectMs = lap();
            auto output = Extract(work.shader, layout);
            time.exportMs = lap();
            if (!driver.Supports(output.format) || output.bytes.empty() || glGetError() != GL_NO_ERROR) return;
            message.format = output.format;
            message.layout = output.layout;
            message.length = unsigned(output.bytes.size());
            std::memcpy(message.payload, output.bytes.data(), output.bytes.size());
            message.result = Message::Result::Linked;
        }

        inline int Run(int argc, wchar_t** argv)
        {
            if (argc != 7) return 2;
            Handle handles[5];
            for (unsigned i = 0; i < std::size(handles); ++i)
            {
                wchar_t* end{};
                auto value = std::wcstoull(argv[i+2], &end, 10);
                DWORD flags{};
                if (!value || *end || !GetHandleInformation(reinterpret_cast<HANDLE>(value), &flags) ||
                    !(flags & HANDLE_FLAG_INHERIT)) return 3;
                handles[i].value = reinterpret_cast<HANDLE>(value);
            }
            View view;
            if (!view.Map(handles[0].value)) return 4;
            if (SDL_Init(SDL_INIT_VIDEO) != 0) return 5;
            struct Session
            {
                SDL_Window* window{};
                SDL_GLContext gl{};
                ~Session()
                {
                    if (gl) SDL_GL_DeleteContext(gl);
                    if (window) SDL_DestroyWindow(window);
                    SDL_Quit();
                }
            } session;
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
            session.window = SDL_CreateWindow("GEngine shader compiler", 0, 0, 1, 1, SDL_WINDOW_HIDDEN | SDL_WINDOW_OPENGL);
            if (!session.window || !(session.gl = SDL_GL_CreateContext(session.window)) || !gladLoadGL()) return 6;
            const auto driver = Driver::Current();
            if (GLAD_GL_ARB_parallel_shader_compile && glMaxShaderCompilerThreadsARB) glMaxShaderCompilerThreadsARB(4);
            else if (GLAD_GL_KHR_parallel_shader_compile && glMaxShaderCompilerThreadsKHR) glMaxShaderCompilerThreadsKHR(4);
            const HANDLE wake[]{handles[4].value, handles[3].value, handles[1].value};
            std::array<Pending, Window> pending;
            for (;;)
            {
                // Parent death, normal closure, or exactly one new request.
                const auto event = WaitForMultipleObjects(3, wake, FALSE, 250);
                if (event == WAIT_OBJECT_0 || event == WAIT_OBJECT_0 + 1) return 0;
                SDL_PumpEvents();
                if (event == WAIT_TIMEOUT) continue;
                if (event != WAIT_OBJECT_0 + 2 || view.data->result != Message::Result::Request) return 7;
                Compile(*view.data, driver, pending);
                if (!SetEvent(handles[2].value)) return 8;
            }
        }
    }

    class CompilerProcess
    {
        using Handle = CompilerProtocol::Handle;
        using Message = CompilerProtocol::Message;
        Handle inherited[5], child;
        CompilerProtocol::View view;
        bool started{};

        bool Start()
        {
            if (std::exchange(started, true)) return child.value != nullptr;
            SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
            inherited[0].value = CreateFileMappingW(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE, 0, sizeof(Message), nullptr);
            if (!inherited[0].value || !view.Map(inherited[0].value)) return false;
            for (int i = 1; i <= 3; ++i) inherited[i].value = CreateEventW(&sa, FALSE, FALSE, nullptr);
            inherited[4].value = OpenProcess(SYNCHRONIZE, TRUE, GetCurrentProcessId());
            std::wstring exe(32768, L'\0');
            const auto size = GetModuleFileNameW(nullptr, exe.data(), DWORD(exe.size()));
            if (!size || size >= exe.size()) return false;
            exe.resize(size);
            auto command = L"\"" + exe + L"\" --shader-compiler";
            HANDLE list[5]{};
            for (int i = 0; i < 5; ++i)
            {
                list[i] = inherited[i].value;
                if (!list[i]) return false;
                command += L" " + std::to_wstring(reinterpret_cast<uintptr_t>(list[i]));
            }
            SIZE_T bytes{};
            InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
            std::vector<std::byte> storage(bytes);
            STARTUPINFOEXW start{};
            start.StartupInfo.cb = sizeof(start);
            start.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
            if (!InitializeProcThreadAttributeList(start.lpAttributeList, 1, 0, &bytes)) return false;
            PROCESS_INFORMATION process{};
            const bool created = UpdateProcThreadAttribute(start.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                list, sizeof(list), nullptr, nullptr) && CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, TRUE,
                CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr, &start.StartupInfo, &process);
            DeleteProcThreadAttributeList(start.lpAttributeList);
            for (auto handle : list) SetHandleInformation(handle, HANDLE_FLAG_INHERIT, 0);
            if (!created) return false;
            child.value = process.hProcess;
            CloseHandle(process.hThread);
            return true;
        }

    public:
        ~CompilerProcess()
        {
            if (!child.value) return;
            SetEvent(inherited[3].value);
            if (WaitForSingleObject(child.value, 5000) == WAIT_TIMEOUT)
            {
                // Only our private child owns this driver, never the Editor.
                TerminateProcess(child.value, 9);
                WaitForSingleObject(child.value, 1000);
            }
        }

        // Empty output means the platform cannot transport this executable.
        // A real GLSL error is returned separately and must never fall back.
        std::expected<Binary, Asset::ShaderError> Link(const Asset::ShaderVariantSource& program,
            const Driver& driver, const std::atomic_bool& cancelled,
            CompilerProtocol::Command command = CompilerProtocol::Command::Link, unsigned slot = 0,
            CompilerProtocol::Timing* timing = nullptr)
        {
            if (driver.formats.empty() || !Start()) return Binary{};
            auto& message = *view.data;
            message.command = command;
            message.slot = slot;
            message.version = Message::Version;
            message.driver = driver.identity;
            message.count = message.length = 0;
            message.result = Message::Result::Request;
            for (const auto& stage : program.stages)
            {
                if (command == CompilerProtocol::Command::Collect) break;
                if (message.count == 6 || stage.source.size() > sizeof(message.payload) - message.length) return Binary{};
                message.stages[message.count++] = {unsigned(stage.type), unsigned(stage.source.size())};
                std::memcpy(message.payload + message.length, stage.source.data(), stage.source.size());
                message.length += unsigned(stage.source.size());
            }
            if (!SetEvent(inherited[1].value)) return Binary{};
            const HANDLE wake[]{child.value, inherited[2].value};
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(90);
            for (;;)
            {
                const auto event = WaitForMultipleObjects(2, wake, FALSE, 50);
                if (event == WAIT_OBJECT_0 + 1) break;
                if (cancelled.load()) return Binary{};
                if (event == WAIT_OBJECT_0)
                {
                    // An unavailable child video backend can safely use our
                    // current shared context. Never retry a driver crash here.
                    DWORD exitCode{};
                    if (GetExitCodeProcess(child.value, &exitCode) && (exitCode == 5 || exitCode == 6))
                        return Binary{};
                }
                if (event != WAIT_TIMEOUT) throw std::runtime_error("Shader compiler process exited before completion");
                if (std::chrono::steady_clock::now() >= deadline) throw std::runtime_error("Shader compiler process timed out");
            }
            if (message.length > sizeof(message.payload)) throw std::runtime_error("Invalid shader reply");
            if (message.result == Message::Result::Failed)
            {
                const auto type = message.failedStage ? std::optional{Asset::ShaderStage(message.failedStage)} : std::nullopt;
                return std::unexpected(Asset::ShaderError{type ? Asset::ShaderErrorCode::Compile : Asset::ShaderErrorCode::Link,
                    type, {}, std::string(reinterpret_cast<const char*>(message.payload), message.length)});
            }
            if (message.result == Message::Result::Issued && command == CompilerProtocol::Command::Issue) return Binary{};
            if (message.result != Message::Result::Linked || !driver.Supports(message.format)) return Binary{};
            if (timing) *timing = message.timing;
            return Binary{message.format, message.layout, {message.payload, message.payload + message.length}};
        }
    };
}
