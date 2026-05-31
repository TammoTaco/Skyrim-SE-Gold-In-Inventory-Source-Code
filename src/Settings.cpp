#include "Settings.h"

#include "Forms.h"
#include "util/LogUtil.h"

#include <util/SimpleIni.h>
#include <filesystem>
#include <windows.h>

namespace DLLMAIN::GoldInInventory::Settings
{
    namespace
    {
        Data g_settings{};
        bool g_loaded = false;
        bool g_useMCM = false;

        // -------------------------------------------------------------------------
        // Logging helpers
        // -------------------------------------------------------------------------

        spdlog::level::level_enum ToSpdlogLevel(std::int32_t a_logLevel)
        {
            switch (std::clamp(a_logLevel, 0, 2)) {
            case 0:  return spdlog::level::off;
            case 1:  return spdlog::level::info;
            case 2:  return spdlog::level::trace;
            default: return spdlog::level::info;
            }
        }

        void ApplyLogLevel(std::int32_t a_logLevel)
        {
            if (auto loggerPtr = spdlog::default_logger()) {
                const auto level = ToSpdlogLevel(a_logLevel);
                loggerPtr->set_level(level);
                loggerPtr->flush_on(level);
            }
        }

        // -------------------------------------------------------------------------
        // MCM detection
        // -------------------------------------------------------------------------

        bool IsMCMHelperLoaded()
        {
            static bool checked = false;
            static bool result = false;

            if (!checked)
            {
                checked = true;
                HMODULE mod = GetModuleHandleA("MCMHelper.dll");
                result = (mod != nullptr);
                LOG_TRACE("MCM Helper detected: {}", result);
            }

            return result;
        }

        std::filesystem::path GetINIPath()
        {
            return "Data\\MCM\\Settings\\GoldInInventory.ini";
        }

        // -------------------------------------------------------------------------
        // Global (TESGlobal) readers
        // -------------------------------------------------------------------------

        bool ReadBoolGlobal(RE::FormID a_formID, bool a_default)
        {
            RE::TESGlobal* global = Forms::GetGlobal(a_formID);
            return global ? global->value != 0.0f : a_default;
        }

        std::int32_t ReadIntGlobal(RE::FormID a_formID, std::int32_t a_default)
        {
            RE::TESGlobal* global = Forms::GetGlobal(a_formID);
            return global ? static_cast<std::int32_t>(global->value) : a_default;
        }

        float ReadFloatGlobal(RE::FormID a_formID, float a_default)
        {
            RE::TESGlobal* global = Forms::GetGlobal(a_formID);
            return global ? global->value : a_default;
        }

        // -------------------------------------------------------------------------
        // INI readers
        // -------------------------------------------------------------------------

        bool ReadBool(CSimpleIniA& ini, const char* key, bool def)
        {
            return ini.GetBoolValue("Main", key, def);
        }

        int ReadInt(CSimpleIniA& ini, const char* key, int def)
        {
            return static_cast<int>(ini.GetLongValue("Main", key, def));
        }

        float ReadFloat(CSimpleIniA& ini, const char* key, float def)
        {
            return static_cast<float>(ini.GetDoubleValue("Main", key, def));
        }

        // -------------------------------------------------------------------------
        // Read from an already-loaded INI (does NOT call LoadFile itself)
        // -------------------------------------------------------------------------

        Data ReadFromINI(CSimpleIniA& ini)
        {
            Data result{};

            // General
            result.showGoldInInventory = ReadBool(ini, "bEnabled", true);
            result.logLevel = ReadInt(ini, "iLogLevel", 1);

            // Gold weight
            result.goldHasWeight = ReadBool(ini, "bGoldWeightEnabled", false);
            result.goldWeight = std::max(0.0f, ReadFloat(ini, "fGoldWeight", 0.01f));

            // Pouches
            result.enableFakeGoldPouchSmall = ReadBool(ini, "bSmallPouchEnabled", true);
            result.enableFakeGoldPouchMedium = ReadBool(ini, "bMediumPouchEnabled", true);
            result.enableFakeGoldPouchLarge = ReadBool(ini, "bLargePouchEnabled", true);
            result.goldPouchSmallValue = std::max(1, ReadInt(ini, "iSmallPouchValue", 10));
            result.goldPouchMediumValue = std::max(1, ReadInt(ini, "iMediumPouchValue", 25));
            result.goldPouchLargeValue = std::max(1, ReadInt(ini, "iLargePouchValue", 50));

            // Piles
            result.enableFakeGoldPileSmall = ReadBool(ini, "bSmallPileEnabled", true);
            result.enableFakeGoldPileBig = ReadBool(ini, "bLargePileEnabled", true);
            result.goldPileSmallValue = std::max(1, ReadInt(ini, "iSmallPileValue", 500));
            result.goldPileBigValue = std::max(1, ReadInt(ini, "iLargePileValue", 1000));

            // Explosions
            result.explosionEnabled = ReadBool(ini, "bExplosionEnabled", false);
            result.playerOnlyExplode = ReadBool(ini, "bPlayerOnlyExplode", false);
            result.explosionHasFX = ReadBool(ini, "bExplosionFX", true);
            result.explosionPhysics = ReadBool(ini, "bExplosionPhysics", false);
            result.smallPouchCanExplode = ReadBool(ini, "bSmallPouchExplode", true);
            result.mediumPouchCanExplode = ReadBool(ini, "bMediumPouchExplode", true);
            result.largePouchCanExplode = ReadBool(ini, "bLargePouchExplode", true);
            result.smallPileCanExplode = ReadBool(ini, "bSmallPileExplode", false);
            result.largePileCanExplode = ReadBool(ini, "bLargePileExplode", false);

            // Pickup
            result.pickupSound = ReadBool(ini, "bPickupSound", true);
            result.pickupNotification = ReadBool(ini, "bPickupNotification", false);

            return result;
        }

        // Read from Ingame Globals

        Data ReadFromGlobals()
        {
            Data result{};

            // General
            result.showGoldInInventory = ReadBoolGlobal(Forms::kShowGoldInInventory, true);
            result.logLevel = ReadIntGlobal(Forms::kLogLevel, 1);

            // Gold weight
            result.goldHasWeight = ReadBoolGlobal(Forms::kGoldHasWeight, false);
            result.goldWeight = std::max(0.0f, ReadFloatGlobal(Forms::kGoldWeight, 0.01f));

            // Pouches
            result.enableFakeGoldPouchSmall = ReadBoolGlobal(Forms::kEnableFakeGoldPouchSmall, true);
            result.enableFakeGoldPouchMedium = ReadBoolGlobal(Forms::kEnableFakeGoldPouchMedium, true);
            result.enableFakeGoldPouchLarge = ReadBoolGlobal(Forms::kEnableFakeGoldPouchLarge, true);
            result.goldPouchSmallValue = std::max(1, ReadIntGlobal(Forms::kGoldPouchSmallValue, 10));
            result.goldPouchMediumValue = std::max(1, ReadIntGlobal(Forms::kGoldPouchMediumValue, 25));
            result.goldPouchLargeValue = std::max(1, ReadIntGlobal(Forms::kGoldPouchLargeValue, 50));

            // Piles
            result.enableFakeGoldPileSmall = ReadBoolGlobal(Forms::kEnableFakeGoldPileSmall, true);
            result.enableFakeGoldPileBig = ReadBoolGlobal(Forms::kEnableFakeGoldPileBig, true);
            result.goldPileSmallValue = std::max(1, ReadIntGlobal(Forms::kGoldPileSmallValue, 500));
            result.goldPileBigValue = std::max(1, ReadIntGlobal(Forms::kGoldPileBigValue, 1000));

            // Explosions
            result.explosionEnabled = ReadBoolGlobal(Forms::kGlobalCanExplode, false);
            result.playerOnlyExplode = ReadBoolGlobal(Forms::kPlayerOnlyExplode, false);
            result.explosionHasFX = ReadBoolGlobal(Forms::kExplosionHasFX, true);
            result.explosionPhysics = ReadBoolGlobal(Forms::kExplosionPhysics, false);
            result.smallPouchCanExplode = ReadBoolGlobal(Forms::kSmallPouchCanExplode, true);
            result.mediumPouchCanExplode = ReadBoolGlobal(Forms::kMediumPouchCanExplode, true);
            result.largePouchCanExplode = ReadBoolGlobal(Forms::kLargePouchCanExplode, true);
            result.smallPileCanExplode = ReadBoolGlobal(Forms::kSmallPileCanExplode, false);
            result.largePileCanExplode = ReadBoolGlobal(Forms::kLargePileCanExplode, false);

            // Pickup
            result.pickupSound = ReadBoolGlobal(Forms::kPickupSound, true);
            result.pickupNotification = ReadBoolGlobal(Forms::kPickupNotification, false);

            return result;
        }

        // Change detect
        bool AreEqual(const Data& a, const Data& b)
        {
            return
                a.showGoldInInventory == b.showGoldInInventory &&
                a.logLevel == b.logLevel &&
                a.goldHasWeight == b.goldHasWeight &&
                a.goldWeight == b.goldWeight &&
                a.enableFakeGoldPouchSmall == b.enableFakeGoldPouchSmall &&
                a.enableFakeGoldPouchMedium == b.enableFakeGoldPouchMedium &&
                a.enableFakeGoldPouchLarge == b.enableFakeGoldPouchLarge &&
                a.goldPouchSmallValue == b.goldPouchSmallValue &&
                a.goldPouchMediumValue == b.goldPouchMediumValue &&
                a.goldPouchLargeValue == b.goldPouchLargeValue &&
                a.enableFakeGoldPileSmall == b.enableFakeGoldPileSmall &&
                a.enableFakeGoldPileBig == b.enableFakeGoldPileBig &&
                a.goldPileSmallValue == b.goldPileSmallValue &&
                a.goldPileBigValue == b.goldPileBigValue &&
                a.explosionEnabled == b.explosionEnabled &&
                a.playerOnlyExplode == b.playerOnlyExplode &&
                a.explosionHasFX == b.explosionHasFX &&
                a.explosionPhysics == b.explosionPhysics &&
                a.smallPouchCanExplode == b.smallPouchCanExplode &&
                a.mediumPouchCanExplode == b.mediumPouchCanExplode &&
                a.largePouchCanExplode == b.largePouchCanExplode &&
                a.smallPileCanExplode == b.smallPileCanExplode &&
                a.largePileCanExplode == b.largePileCanExplode &&
                a.pickupSound == b.pickupSound &&
                a.pickupNotification == b.pickupNotification;
        }

        // Main read .ini first, globals as fallback

        Data ReadAll()
        {
            g_useMCM = IsMCMHelperLoaded();

            if (g_useMCM)
            {
                CSimpleIniA ini;
                ini.SetUnicode();

                if (ini.LoadFile(GetINIPath().string().c_str()) >= 0)
                {
                    LOG_TRACE("Loading settings from MCM INI");
                    return ReadFromINI(ini);
                }

                LOG_WARN("MCM Helper loaded but INI not found at '{}', falling back to globals.",
                    GetINIPath().string());
            }

            LOG_TRACE("Loading settings from TESGlobals");
            return ReadFromGlobals();
        }
    }

    // Public


    bool Load()
    {
        const Data oldSettings = g_settings;
        g_settings = ReadAll();

        if (!g_loaded || oldSettings.logLevel != g_settings.logLevel)
        {
            ApplyLogLevel(g_settings.logLevel);
        }

        g_loaded = true;
        return true;
    }

    bool ReloadIfChanged()
    {
        const Data newSettings = ReadAll();
        const bool changed = !g_loaded || !AreEqual(g_settings, newSettings);

        if (!changed)
            return false;

        const auto oldLog = g_settings.logLevel;
        g_settings = newSettings;
        g_loaded = true;

        if (oldLog != g_settings.logLevel)
        {
            ApplyLogLevel(g_settings.logLevel);
        }

        return true;
    }

    const Data& Get()
    {
        return g_settings;
    }
}