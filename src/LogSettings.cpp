#include "LogSettings.h"

#include "util/LogUtil.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

namespace DLLMAIN::GoldInInventory::LogSettings
{
    namespace
    {
        inline constexpr std::string_view kIniName = "GoldInInventory.ini";
        inline constexpr std::string_view kSectionHeader = "[Logging]";
        inline constexpr std::string_view kKeyName = "LogLevel";
        inline constexpr std::int32_t kDefaultLogLevel = 1;

        std::filesystem::path GetPluginDirectoryPath()
        {
            auto logDir = SKSE::log::log_directory();
            if (!logDir) {
                return std::filesystem::path("Data/SKSE/Plugins");
            }

            return logDir->parent_path();
        }

        std::int32_t ClampLogLevel(std::int32_t a_logLevel)
        {
            return std::clamp(a_logLevel, 0, 2);
        }

        spdlog::level::level_enum ToSpdlogLevel(std::int32_t a_logLevel)
        {
            switch (ClampLogLevel(a_logLevel)) {
            case 0:
                return spdlog::level::off;
            case 1:
                return spdlog::level::info;
            case 2:
                return spdlog::level::trace;
            default:
                return spdlog::level::info;
            }
        }

        void WriteIniFile(std::int32_t a_logLevel)
        {
            const auto iniPath = GetPluginDirectoryPath() / kIniName;

            std::error_code ec;
            std::filesystem::create_directories(iniPath.parent_path(), ec);

            std::ofstream out(iniPath, std::ios::trunc);
            if (!out.is_open()) {
                return;
            }

            out << kSectionHeader << '\n';
            out << "; 0=None, 1=Info, 2=Debug" << '\n';
            out << kKeyName << '=' << ClampLogLevel(a_logLevel) << '\n';
        }

        std::int32_t ReadIniFile()
        {
            const auto iniPath = GetPluginDirectoryPath() / kIniName;

            std::ifstream in(iniPath);
            if (!in.is_open()) {
                WriteIniFile(kDefaultLogLevel);
                return kDefaultLogLevel;
            }

            bool inLoggingSection = false;
            std::string line{};

            while (std::getline(in, line)) {
                if (line.empty() || line.front() == ';') {
                    continue;
                }

                if (line == kSectionHeader) {
                    inLoggingSection = true;
                    continue;
                }

                if (!line.empty() && line.front() == '[') {
                    inLoggingSection = false;
                    continue;
                }

                if (!inLoggingSection) {
                    continue;
                }

                const auto pos = line.find('=');
                if (pos == std::string::npos) {
                    continue;
                }

                const auto key = line.substr(0, pos);
                const auto value = line.substr(pos + 1);

                if (key == kKeyName) {
                    try {
                        return ClampLogLevel(std::stoi(value));
                    } catch (...) {
                        WriteIniFile(kDefaultLogLevel);
                        return kDefaultLogLevel;
                    }
                }
            }

            WriteIniFile(kDefaultLogLevel);
            return kDefaultLogLevel;
        }
    }

    std::string GetIniPath()
    {
        return (GetPluginDirectoryPath() / kIniName).string();
    }

    std::int32_t LoadStartupLogLevel()
    {
        return ReadIniFile();
    }

    void ApplyLogLevel(std::int32_t a_logLevel)
    {
        const auto level = ToSpdlogLevel(a_logLevel);

        if (auto loggerPtr = spdlog::default_logger()) {
            loggerPtr->set_level(level);
            loggerPtr->flush_on(spdlog::level::trace);
        }
    }

    void SaveAndApplyLogLevel(std::int32_t a_logLevel)
    {
        const auto clamped = ClampLogLevel(a_logLevel);
        WriteIniFile(clamped);
        ApplyLogLevel(clamped);

        if (auto loggerPtr = spdlog::default_logger()) {
            loggerPtr->info("Updated log level to {} and saved to ini: {}", clamped, GetIniPath());
        }
    }
}