#include "Forms.h"

namespace DLLMAIN::GoldInInventory::Forms
{
    template <class T>
    T* Lookup(RE::FormID a_formID, std::string_view a_pluginName)
    {
        RE::TESDataHandler* dataHandler = RE::TESDataHandler::GetSingleton();
        if (!dataHandler) {
            return nullptr;
        }

        return dataHandler->LookupForm<T>(a_formID, a_pluginName);
    }

    RE::TESObjectMISC* GetRealGold()
    {
        return Lookup<RE::TESObjectMISC>(kRealGold, "Skyrim.esm");
    }

    RE::TESObjectMISC* GetFakeGold()
    {
        return Lookup<RE::TESObjectMISC>(kFakeGold, kPluginName);
    }

    RE::TESFlora* GetFakeGoldPouchSmall()
    {
        return Lookup<RE::TESFlora>(kFakeGoldPouchSmall, kPluginName);
    }

    RE::TESFlora* GetFakeGoldPouchMedium()
    {
        return Lookup<RE::TESFlora>(kFakeGoldPouchMedium, kPluginName);
    }

    RE::TESFlora* GetFakeGoldPouchLarge()
    {
        return Lookup<RE::TESFlora>(kFakeGoldPouchLarge, kPluginName);
    }

    RE::TESFlora* GetFakeGoldPileSmall()
    {
        return Lookup<RE::TESFlora>(kFakeGoldPileSmall, kPluginName);
    }

    RE::TESFlora* GetFakeGoldPileBig()
    {
        return Lookup<RE::TESFlora>(kFakeGoldPileBig, kPluginName);
    }

    RE::TESGlobal* GetGlobal(RE::FormID a_formID)
    {
        return Lookup<RE::TESGlobal>(a_formID, kPluginName);
    }

    RE::BGSExplosion* GetDustExplosion()
    {
        return Lookup<RE::BGSExplosion>(kDustExplosion, kPluginName);
    }

    template RE::BGSExplosion* Lookup<RE::BGSExplosion>(RE::FormID, std::string_view);
    template RE::TESObjectMISC* Lookup<RE::TESObjectMISC>(RE::FormID, std::string_view);
    template RE::TESFlora* Lookup<RE::TESFlora>(RE::FormID, std::string_view);
    template RE::TESObjectACTI* Lookup<RE::TESObjectACTI>(RE::FormID, std::string_view);
    template RE::TESGlobal* Lookup<RE::TESGlobal>(RE::FormID, std::string_view);
}