#pragma once

#include <cstdint>

namespace DLLMAIN::GoldInInventory::Runtime
{
    bool Initialize();
    bool Refresh();

    bool TryHandleFakeGoldDrop(std::int32_t a_amount);

    std::int32_t GetAuthoritativeGoldCount();
    std::int32_t GetDisplayedFakeGoldCount();

    bool IsSE();
    bool IsAE();
    bool IsVR();

    const char* GetRuntimeName();
}