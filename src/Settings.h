#pragma once
#include <cstdint>

namespace DLLMAIN::GoldInInventory::Settings
{
    struct Data
    {
        // General
        bool         showGoldInInventory{ true };
        std::int32_t logLevel{ 1 };

        // Gold weight
        bool  goldHasWeight{ false };
        float goldWeight{ 0.01f };

        // Pouches
        bool         enableFakeGoldPouchSmall{ true };
        bool         enableFakeGoldPouchMedium{ true };
        bool         enableFakeGoldPouchLarge{ true };
        std::int32_t goldPouchSmallValue{ 10 };
        std::int32_t goldPouchMediumValue{ 25 };
        std::int32_t goldPouchLargeValue{ 50 };

        // Piles
        bool         enableFakeGoldPileSmall{ true };
        bool         enableFakeGoldPileBig{ true };
        std::int32_t goldPileSmallValue{ 500 };
        std::int32_t goldPileBigValue{ 1000 };

        // Explosions
        bool explosionEnabled{ false };
        bool playerOnlyExplode{ false };
        bool explosionHasFX{ true };
        bool explosionPhysics{ false };  // true = physics impulse burst,   false = more performant radius spawn
        bool smallPouchCanExplode{ true };
        bool mediumPouchCanExplode{ true };
        bool largePouchCanExplode{ true };
        bool smallPileCanExplode{ false };
        bool largePileCanExplode{ false };

        // Pickup
        bool pickupSound{ true };
        bool pickupNotification{ false };
    };

    bool        Load();
    bool        ReloadIfChanged();
    const Data& Get();
}