#pragma once

#include <cstdint>

namespace DLLMAIN::GoldInInventory::Settings
{
    struct Data
    {
        bool showGoldInInventory{ true };
        bool goldHasWeight{ false };
        float goldWeight{ 0.0f };

        std::int32_t logLevel{ 1 };

        bool enableFakeGoldPouchSmall{ true };
        bool enableFakeGoldPouchMedium{ true };
        bool enableFakeGoldPouchLarge{ true };
        bool enableFakeGoldPileSmall{ true };
        bool enableFakeGoldPileBig{ true };

        std::int32_t goldPouchSmallValue{ 10 };
        std::int32_t goldPouchMediumValue{ 25 };
        std::int32_t goldPouchLargeValue{ 50 };
        std::int32_t goldPileSmallValue{ 500 };
        std::int32_t goldPileBigValue{ 1000 };
    };

    bool Load();
    bool ReloadIfChanged();
    const Data& Get();
}