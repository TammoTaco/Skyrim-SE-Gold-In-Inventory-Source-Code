#pragma once

#include <cstdint>

namespace RE
{
    struct NiPoint3;
}

namespace DLLMAIN::GoldInInventory::Gold
{
    std::int32_t GetRealGoldCount();
    std::int32_t GetFakeGoldCount();

    bool SyncFakeGoldToRealGold();
    bool ApplyGoldWeight();
    bool SyncFakeGoldNameToRealGold();

    bool DropRealGold(std::int32_t a_amount);
    bool SpawnConfiguredGoldDrop(std::int32_t a_amount);
    bool HandleFakeGoldDrop(std::int32_t a_amount);
    bool HandleFakeGoldDropAtLocation(std::int32_t a_amount, const RE::NiPoint3& a_pos, const RE::NiPoint3& a_rot);
}