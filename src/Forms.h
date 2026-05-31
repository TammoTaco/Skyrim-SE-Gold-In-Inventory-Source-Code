#pragma once
#include <RE/Skyrim.h>
#include <string_view>

namespace DLLMAIN::GoldInInventory::Forms
{
    inline constexpr std::string_view kPluginName = "GoldInInventory.esp";

    inline constexpr RE::FormID kRealGold = 0x0000000F;
    inline constexpr RE::FormID kFakeGold = 0x807;
    inline constexpr RE::FormID kShowGoldInInventory = 0x805;
    inline constexpr RE::FormID kLogLevel = 0x804;
    inline constexpr RE::FormID kGoldWeight = 0x808;
    inline constexpr RE::FormID kGoldHasWeight = 0x809;

    inline constexpr RE::FormID kFakeGoldPouchSmall = 0x828;
    inline constexpr RE::FormID kFakeGoldPouchMedium = 0x827;
    inline constexpr RE::FormID kFakeGoldPouchLarge = 0x826;
    inline constexpr RE::FormID kFakeGoldPileSmall = 0x82A;
    inline constexpr RE::FormID kFakeGoldPileBig = 0x829;

    inline constexpr RE::FormID kGoldPouchSmallValue = 0x815;
    inline constexpr RE::FormID kGoldPouchMediumValue = 0x816;
    inline constexpr RE::FormID kGoldPouchLargeValue = 0x817;
    inline constexpr RE::FormID kGoldPileSmallValue = 0x818;
    inline constexpr RE::FormID kGoldPileBigValue = 0x819;

    inline constexpr RE::FormID kEnableFakeGoldPouchSmall = 0x81A;
    inline constexpr RE::FormID kEnableFakeGoldPouchMedium = 0x81B;
    inline constexpr RE::FormID kEnableFakeGoldPouchLarge = 0x81C;
    inline constexpr RE::FormID kEnableFakeGoldPileSmall = 0x81D;
    inline constexpr RE::FormID kEnableFakeGoldPileBig = 0x81E;

    inline constexpr RE::FormID kGlobalCanExplode = 0x832;
    inline constexpr RE::FormID kPlayerOnlyExplode = 0x833;
    inline constexpr RE::FormID kExplosionHasFX = 0x834;
    inline constexpr RE::FormID kLargePileCanExplode = 0x82D;
    inline constexpr RE::FormID kSmallPileCanExplode = 0x82E;
    inline constexpr RE::FormID kLargePouchCanExplode = 0x82F;
    inline constexpr RE::FormID kMediumPouchCanExplode = 0x830;
    inline constexpr RE::FormID kSmallPouchCanExplode = 0x831;
    inline constexpr RE::FormID kDustExplosion = 0x835;

    inline constexpr RE::FormID kPickupNotification = 0x839;
    inline constexpr RE::FormID kPickupSound = 0x83A;

    inline constexpr RE::FormID kExplosionPhysics = 0x83B;

    template <class T>
    T* Lookup(RE::FormID a_formID, std::string_view a_pluginName);

    RE::TESObjectMISC* GetRealGold();
    RE::TESObjectMISC* GetFakeGold();
    RE::TESFlora* GetFakeGoldPouchSmall();
    RE::TESFlora* GetFakeGoldPouchMedium();
    RE::TESFlora* GetFakeGoldPouchLarge();
    RE::TESFlora* GetFakeGoldPileSmall();
    RE::TESFlora* GetFakeGoldPileBig();
    RE::BGSExplosion* GetDustExplosion();
    RE::TESGlobal* GetGlobal(RE::FormID a_formID);
}