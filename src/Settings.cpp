#include "Settings.h"

#include "Forms.h"
#include "LogSettings.h"
#include "util/LogUtil.h"

namespace DLLMAIN::GoldInInventory::Settings
{
    namespace
    {
        Data g_settings{};
        bool g_loaded = false;

        bool ReadBoolGlobal(RE::FormID a_formID, bool a_default)
        {
            RE::TESGlobal* global = Forms::GetGlobal(a_formID);
            if (!global) {
                return a_default;
            }

            return global->value != 0.0f;
        }

        std::int32_t ReadIntGlobal(RE::FormID a_formID, std::int32_t a_default)
        {
            RE::TESGlobal* global = Forms::GetGlobal(a_formID);
            if (!global) {
                return a_default;
            }

            return static_cast<std::int32_t>(global->value);
        }

        float ReadFloatGlobal(RE::FormID a_formID, float a_default)
        {
            RE::TESGlobal* global = Forms::GetGlobal(a_formID);
            if (!global) {
                return a_default;
            }

            return global->value;
        }

        Data ReadAll()
        {
            Data result{};

            result.showGoldInInventory = ReadBoolGlobal(Forms::kShowGoldInInventory, true);
            result.goldHasWeight = ReadBoolGlobal(Forms::kGoldHasWeight, false);
            result.goldWeight = (std::max)(0.0f, ReadFloatGlobal(Forms::kGoldWeight, 0.0f));
            result.logLevel = ReadIntGlobal(Forms::kLogLevel, 1);

            result.enableFakeGoldPouchSmall = ReadBoolGlobal(Forms::kEnableFakeGoldPouchSmall, true);
            result.enableFakeGoldPouchMedium = ReadBoolGlobal(Forms::kEnableFakeGoldPouchMedium, true);
            result.enableFakeGoldPouchLarge = ReadBoolGlobal(Forms::kEnableFakeGoldPouchLarge, true);
            result.enableFakeGoldPileSmall = ReadBoolGlobal(Forms::kEnableFakeGoldPileSmall, true);
            result.enableFakeGoldPileBig = ReadBoolGlobal(Forms::kEnableFakeGoldPileBig, true);

            result.goldPouchSmallValue = (std::max)(1, ReadIntGlobal(Forms::kGoldPouchSmallValue, 25));
            result.goldPouchMediumValue = (std::max)(1, ReadIntGlobal(Forms::kGoldPouchMediumValue, 50));
            result.goldPouchLargeValue = (std::max)(1, ReadIntGlobal(Forms::kGoldPouchLargeValue, 100));
            result.goldPileSmallValue = (std::max)(1, ReadIntGlobal(Forms::kGoldPileSmallValue, 250));
            result.goldPileBigValue = (std::max)(1, ReadIntGlobal(Forms::kGoldPileBigValue, 1000));

            return result;
        }

        bool AreEqual(const Data& a_lhs, const Data& a_rhs)
        {
            return
                a_lhs.showGoldInInventory == a_rhs.showGoldInInventory &&
                a_lhs.goldHasWeight == a_rhs.goldHasWeight &&
                a_lhs.goldWeight == a_rhs.goldWeight &&
                a_lhs.logLevel == a_rhs.logLevel &&
                a_lhs.enableFakeGoldPouchSmall == a_rhs.enableFakeGoldPouchSmall &&
                a_lhs.enableFakeGoldPouchMedium == a_rhs.enableFakeGoldPouchMedium &&
                a_lhs.enableFakeGoldPouchLarge == a_rhs.enableFakeGoldPouchLarge &&
                a_lhs.enableFakeGoldPileSmall == a_rhs.enableFakeGoldPileSmall &&
                a_lhs.enableFakeGoldPileBig == a_rhs.enableFakeGoldPileBig &&
                a_lhs.goldPouchSmallValue == a_rhs.goldPouchSmallValue &&
                a_lhs.goldPouchMediumValue == a_rhs.goldPouchMediumValue &&
                a_lhs.goldPouchLargeValue == a_rhs.goldPouchLargeValue &&
                a_lhs.goldPileSmallValue == a_rhs.goldPileSmallValue &&
                a_lhs.goldPileBigValue == a_rhs.goldPileBigValue;
        }
    }

    bool Load()
    {
        const Data oldSettings = g_settings;
        g_settings = ReadAll();

        if (!g_loaded || oldSettings.logLevel != g_settings.logLevel) {
            LogSettings::SaveAndApplyLogLevel(g_settings.logLevel);
        }

        g_loaded = true;
        return true;
    }

    bool ReloadIfChanged()
    {
        const Data newSettings = ReadAll();
        const bool changed = !g_loaded || !AreEqual(g_settings, newSettings);

        if (!changed) {
            return false;
        }

        const std::int32_t oldLogLevel = g_settings.logLevel;
        g_settings = newSettings;
        g_loaded = true;

        if (oldLogLevel != g_settings.logLevel) {
            LogSettings::SaveAndApplyLogLevel(g_settings.logLevel);
        }

        return true;
    }

    const Data& Get()
    {
        return g_settings;
    }
}