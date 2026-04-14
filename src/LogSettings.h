#pragma once

#include <cstdint>
#include <string>

namespace DLLMAIN::GoldInInventory::LogSettings
{
    std::string GetIniPath();

    std::int32_t LoadStartupLogLevel();
    void ApplyLogLevel(std::int32_t a_logLevel);
    void SaveAndApplyLogLevel(std::int32_t a_logLevel);
}