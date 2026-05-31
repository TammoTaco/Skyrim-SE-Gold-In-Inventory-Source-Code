#pragma once

#include <RE/Skyrim.h>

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

    bool HandleFakeGoldPickup(RE::TESObjectREFR* a_ref, RE::FormID a_baseObj, RE::Actor* a_receiver);


    bool HandleFakeGoldHit(RE::TESObjectREFR* a_ref, RE::TESObjectREFR* a_aggressor);
}