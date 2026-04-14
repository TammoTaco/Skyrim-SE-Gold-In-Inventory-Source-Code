#include "Runtime.h"

#include "Gold.h"
#include "Hooks.h"
#include "Settings.h"
#include "util/LogUtil.h"

namespace DLLMAIN::GoldInInventory::Runtime
{
    namespace
    {
        bool g_dataReady = false;

        void RefreshState()
        {
            if (!g_dataReady) {
                LOG_WARN("RefreshState called before data was ready.");
                return;
            }

            LOG_INFO("RefreshState: applying gold weight...");
            Gold::ApplyGoldWeight();

            LOG_INFO("RefreshState: syncing fake gold name to real gold...");
            Gold::SyncFakeGoldNameToRealGold();

            LOG_INFO("RefreshState: syncing FakeGold to real gold...");
            Gold::SyncFakeGoldToRealGold();

            LOG_INFO("RefreshState completed successfully.");
        }

        void OnSKSEMessage(SKSE::MessagingInterface::Message* a_msg)
        {
            if (!a_msg) {
                return;
            }

            switch (a_msg->type) {
            case SKSE::MessagingInterface::kDataLoaded:
                LOG_INFO("Received SKSE kDataLoaded.");
                g_dataReady = true;

                LOG_INFO("Calling Settings::Load from kDataLoaded...");
                Settings::Load();

                LOG_INFO("Calling RefreshState from kDataLoaded...");
                RefreshState();
                LOG_INFO("RefreshState returned from kDataLoaded.");

                LOG_INFO("Installing hooks...");
                {
                    const bool installed = Hooks::Install();
                    LOG_INFO("Hooks::Install returned: {}", installed);
                }
                break;

            case SKSE::MessagingInterface::kPostLoadGame:
                LOG_INFO("Received SKSE kPostLoadGame.");
                if (g_dataReady) {
                    Settings::Load();
                    RefreshState();
                }
                break;

            case SKSE::MessagingInterface::kNewGame:
                LOG_INFO("Received SKSE kNewGame.");
                if (g_dataReady) {
                    Settings::Load();
                    RefreshState();
                }
                break;

            default:
                break;
            }
        }
    }

    bool IsSE()
    {
        return REL::Module::IsSE();
    }

    bool IsAE()
    {
        return REL::Module::IsAE();
    }

    bool IsVR()
    {
        return REL::Module::IsVR();
    }

    const char* GetRuntimeName()
    {
        if (IsVR()) {
            return "VR";
        }
        if (IsAE()) {
            return "AE";
        }
        return "SE";
    }

    bool Initialize()
    {
        auto* messaging = SKSE::GetMessagingInterface();
        if (!messaging) {
            LOG_CRITICAL("Failed to get SKSE messaging interface.");
            return false;
        }

        if (!messaging->RegisterListener(OnSKSEMessage)) {
            LOG_CRITICAL("Failed to register SKSE message listener.");
            return false;
        }

        LOG_INFO("Registered SKSE messaging listener.");
        LOG_INFO("Detected runtime: {}", GetRuntimeName());
        return true;
    }

    bool Refresh()
    {
        if (!g_dataReady) {
            LOG_WARN("Refresh called before data ready.");
            return false;
        }

        RefreshState();
        return true;
    }

    bool TryHandleFakeGoldDrop(std::int32_t a_amount)
    {
        if (!g_dataReady) {
            LOG_WARN("TryHandleFakeGoldDrop called before data ready.");
            return false;
        }

        return Gold::HandleFakeGoldDrop(a_amount);
    }

    std::int32_t GetAuthoritativeGoldCount()
    {
        return Gold::GetRealGoldCount();
    }

    std::int32_t GetDisplayedFakeGoldCount()
    {
        return Gold::GetFakeGoldCount();
    }
}