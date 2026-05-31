#include "Runtime.h"

#include "Gold.h"
#include "Forms.h"
#include "Hooks.h"
#include "Settings.h"
#include "util/LogUtil.h"

namespace DLLMAIN::GoldInInventory::Runtime
{
    namespace
    {
        bool g_dataReady = false;
        bool g_hooksInstalled = false;

        void RefreshState()
        {
            if (!g_dataReady) {
                LOG_WARN("RefreshState called before data was ready.");
                return;
            }

            LOG_INFO("RefreshState: applying gold weight...");
            Gold::ApplyGoldWeight();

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

                LOG_INFO("Syncing fake gold name to real gold (kDataLoaded)...");
                Gold::SyncFakeGoldNameToRealGold();

                LOG_INFO("Calling RefreshState from kDataLoaded...");
                RefreshState();
                LOG_INFO("RefreshState returned from kDataLoaded.");

                LOG_INFO("Installing hooks (kDataLoaded pass)...");
                {
                    const bool installed = Hooks::Install();
                    g_hooksInstalled = installed;
                    LOG_INFO("Hooks::Install returned: {}", installed);
                }
                break;

            case SKSE::MessagingInterface::kPostLoadGame:
                LOG_INFO("Received SKSE kPostLoadGame.");
                if (g_dataReady) {
                    if (g_hooksInstalled) {
                        LOG_INFO("Registering harvest sink (kPostLoadGame pass)...");
                        const bool harvestOK = Hooks::RegisterHarvestSink();
                        LOG_INFO("RegisterHarvestSink returned: {}", harvestOK);
                    }
                    Settings::Load();
                    Gold::SyncFakeGoldNameToRealGold();
                    RefreshState();
                    {
                        auto* task = SKSE::GetTaskInterface();
                        if (task) {
                            task->AddTask([]() {
                                RE::PlayerCharacter* player = RE::PlayerCharacter::GetSingleton();
                                RE::TESObjectMISC* fakeGold = Forms::GetFakeGold();
                                if (!player || !fakeGold) return;
                                RE::TESObjectCELL* cell = player->GetParentCell();
                                if (!cell) return;
                                const RE::NiPoint3 playerPos = player->GetPosition();
                                constexpr float kMaxDistSq = 512.0f * 512.0f;
                                std::vector<RE::TESObjectREFR*> toDelete;
                                cell->ForEachReference([&](RE::TESObjectREFR* ref) {
                                    if (ref && ref->GetBaseObject() == fakeGold) {
                                        const float dx = ref->GetPosition().x - playerPos.x;
                                        const float dy = ref->GetPosition().y - playerPos.y;
                                        const float dz = ref->GetPosition().z - playerPos.z;
                                        if (dx * dx + dy * dy + dz * dz <= kMaxDistSq)
                                            toDelete.push_back(ref);
                                    }
                                    return RE::BSContainer::ForEachResult::kContinue;
                                    });
                                for (auto* ref : toDelete) {
                                    LOG_INFO("kPostLoadGame sweep: deleting stray FakeGold ref {:08X}.", ref->GetFormID());
                                    ref->Disable();
                                    ref->SetDelete(true);
                                }
                                });
                        }
                    }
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

    bool IsSE() { return REL::Module::IsSE(); }
    bool IsAE() { return REL::Module::IsAE(); }
    bool IsVR() { return REL::Module::IsVR(); }

    const char* GetRuntimeName()
    {
        if (IsVR()) return "VR";
        if (IsAE()) return "AE";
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

    std::int32_t GetAuthoritativeGoldCount() { return Gold::GetRealGoldCount(); }
    std::int32_t GetDisplayedFakeGoldCount() { return Gold::GetFakeGoldCount(); }
}