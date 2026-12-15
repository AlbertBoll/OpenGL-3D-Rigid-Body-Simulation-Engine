#pragma once

#include "Core/GpuMemoryBudget.h"
#include "Project/ProjectDescriptor.h"
#include <memory>

namespace GEngine
{
    struct IrradianceField final
    {
        static constexpr unsigned StorageBinding=6;
        GpuMemoryCharge charge;
        unsigned buffer{};
        bool classifiedCells{};
        ~IrradianceField();
        static Project::Result<std::shared_ptr<const IrradianceField>> Load(
            const std::filesystem::path&, std::string_view expectedSha256);
    };
}
