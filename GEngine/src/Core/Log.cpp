#include "gepch.h"

#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/ostream_sink.h>
#include <fstream>

namespace GEngine
{

	//RefPtr<spdlog::logger> Log::s_CoreLogger;
	//RefPtr<spdlog::logger> Log::s_Logger;

	void Log::Initialize()
	{
        InitializeSinks(CreateRefPtr<spdlog::sinks::basic_file_sink_mt>("GEngine.log", true));
    }

    PlatformResult Log::Initialize(const std::filesystem::path& logFile)
    {
        if (s_CoreLogger || s_Logger)
            return std::unexpected(PlatformError{PlatformErrorCode::InvalidState, "initialize project log",
                                                 "Process loggers are already initialized"});
        if (!logFile.is_absolute())
            return std::unexpected(PlatformError{PlatformErrorCode::ResourcePath, "initialize project log",
                                                 "The project host must supply an absolute per-user log path"});
        // std::ofstream takes a native path, including Unicode Windows profiles.
        struct NativeFileSink
        {
            std::ofstream file;
            spdlog::sinks::ostream_sink_mt sink;
            explicit NativeFileSink(const std::filesystem::path& path)
                : file(path, std::ios::binary | std::ios::trunc), sink(file) {}
        };
        try
        {
            auto owner = std::make_shared<NativeFileSink>(logFile);
            if (!owner->file)
                return std::unexpected(PlatformError{PlatformErrorCode::ResourcePath, "open project log",
                                                      "Unable to open the per-user log file"});
            InitializeSinks(spdlog::sink_ptr(owner, &owner->sink));
            return {};
        }
        catch (const std::exception& error)
        {
            return std::unexpected(PlatformError{PlatformErrorCode::Initialization, "initialize project log", error.what()});
        }
    }

    void Log::InitializeSinks(spdlog::sink_ptr fileSink)
    {
		std::vector<spdlog::sink_ptr> logSinks;
		logSinks.emplace_back(CreateRefPtr<spdlog::sinks::stdout_color_sink_mt>());
        logSinks.emplace_back(std::move(fileSink));

		logSinks[0]->set_pattern("%^[%D %T] %n: %v%$");
		logSinks[1]->set_pattern("[%D %T] [%l] %n: %v");

        auto core = CreateRefPtr<spdlog::logger>("GENGINE", begin(logSinks), end(logSinks));
        auto app = CreateRefPtr<spdlog::logger>("APP", begin(logSinks), end(logSinks));
        for (auto* logger : {core.get(), app.get()})
        {
            logger->set_level(spdlog::level::trace);
            logger->flush_on(spdlog::level::trace);
        }
        spdlog::register_logger(core);
        try { spdlog::register_logger(app); }
        catch (...) { spdlog::drop(core->name()); throw; }
        s_CoreLogger = std::move(core);
        s_Logger = std::move(app);
	}
}
