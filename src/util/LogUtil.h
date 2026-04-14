#pragma once

#include <SKSE/Logger.h>

namespace logger = SKSE::log;

#define LOG_TRACE(...) logger::trace(__VA_ARGS__)
#define LOG_DEBUG(...) logger::debug(__VA_ARGS__)
#define LOG_INFO(...) logger::info(__VA_ARGS__)
#define LOG_WARN(...) logger::warn(__VA_ARGS__)
#define LOG_ERROR(...) logger::error(__VA_ARGS__)
#define LOG_CRITICAL(...) logger::critical(__VA_ARGS__)