#pragma once

#include <string_view>
#include <REL/Relocation.h>

namespace Plugin
{
    using namespace std::literals;

    inline constexpr auto NAME = "GoldInInventory"sv;
    inline constexpr REL::Version VERSION{ 1, 0, 0, 0 };

    inline constexpr auto AUTHOR = "TammoTaco"sv;
    inline constexpr auto DESCRIPTION = "Allows you to see and drop gold from the inventory"sv;
}