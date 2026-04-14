#include "Hooks.h"

#include "Forms.h"
#include "Gold.h"
#include "Runtime.h"
#include "Settings.h"
#include "util/LogUtil.h"

namespace DLLMAIN::GoldInInventory::Hooks
{
    namespace
    {
        bool g_ignoreFakeGoldEvents = false;
        constexpr std::uint32_t kNonPlayableFlag = 1u << 2;

        struct PendingNearbyFakeGoldCleanup
        {
            RE::NiPoint3 origin{};
            std::int32_t amount{ 0 };
        };

        std::vector<PendingNearbyFakeGoldCleanup> g_pendingNearbyFakeGoldCleanup;

        bool IsVRRuntime()
        {
            return REL::Module::IsVR();
        }

        void QueueRuntimeRefresh()
        {
            auto* taskInterface = SKSE::GetTaskInterface();
            if (!taskInterface) {
                LOG_ERROR("QueueRuntimeRefresh failed: no SKSE task interface.");
                return;
            }

            taskInterface->AddTask([]() {
                LOG_TRACE("Running deferred Runtime::Refresh().");
                Runtime::Refresh();
                });
        }

        bool IsRelevantMenu(const RE::BSFixedString& a_menuName)
        {
            return a_menuName == RE::TweenMenu::MENU_NAME ||
                a_menuName == RE::InventoryMenu::MENU_NAME ||
                a_menuName == RE::ContainerMenu::MENU_NAME ||
                a_menuName == RE::BarterMenu::MENU_NAME ||
                a_menuName == RE::Console::MENU_NAME ||
                a_menuName == RE::JournalMenu::MENU_NAME;
        }

        bool ShouldCheckSettingsOnClose(const RE::BSFixedString& a_menuName)
        {
            return a_menuName == RE::Console::MENU_NAME ||
                a_menuName == RE::JournalMenu::MENU_NAME ||
                a_menuName == RE::TweenMenu::MENU_NAME ||
                a_menuName == RE::InventoryMenu::MENU_NAME;
        }

        bool IsBlockedMenu(const RE::BSFixedString& a_menuName)
        {
            return a_menuName == RE::ContainerMenu::MENU_NAME ||
                a_menuName == RE::BarterMenu::MENU_NAME;
        }

        bool IsInventoryStyleMenu(const RE::BSFixedString& a_menuName)
        {
            return a_menuName == RE::TweenMenu::MENU_NAME ||
                a_menuName == RE::InventoryMenu::MENU_NAME;
        }

        void SetFakeGoldPlayable(bool a_playable)
        {
            RE::TESObjectMISC* fakeGold = Forms::GetFakeGold();
            RE::TESObjectMISC* realGold = Forms::GetRealGold();
            const Settings::Data& settings = Settings::Get();
            if (!fakeGold) {
                LOG_ERROR("SetFakeGoldPlayable failed: FakeGold form not found.");
                return;
            }

            if (a_playable) {
                fakeGold->formFlags &= ~kNonPlayableFlag;
                if (settings.goldHasWeight) {
                    fakeGold->weight = settings.goldWeight;
                    realGold->weight = 0.0f;
                }
                else {
                    fakeGold->weight = 0.0f;
                    realGold->weight = 0.0f;
                }
            }
            else {
                fakeGold->formFlags |= kNonPlayableFlag;
                if (settings.goldHasWeight) {
                    fakeGold->weight = 0.0f;
                    realGold->weight = settings.goldWeight;
                }
                else {
                    fakeGold->weight = 0.0f;
                    realGold->weight = 0.0f;
                }
            }
        }

        void RestoreFakeGoldPlayableStateFromMenus()
        {
            RE::UI* ui = RE::UI::GetSingleton();
            if (!ui) {
                SetFakeGoldPlayable(true);
                return;
            }

            const bool blockedMenuOpen =
                ui->IsMenuOpen(RE::ContainerMenu::MENU_NAME) ||
                ui->IsMenuOpen(RE::BarterMenu::MENU_NAME);

            SetFakeGoldPlayable(!blockedMenuOpen);
        }

        void RefreshWithFakeGoldHidden()
        {
            SetFakeGoldPlayable(false);
            Runtime::Refresh();
            RestoreFakeGoldPlayableStateFromMenus();
        }

        bool IsRealGoldBase(RE::FormID a_baseObj)
        {
            auto realGold = Forms::GetRealGold();
            return realGold && a_baseObj == realGold->GetFormID();
        }

        bool IsFakeGoldBase(RE::FormID a_baseObj)
        {
            auto fakeGold = Forms::GetFakeGold();
            return fakeGold && a_baseObj == fakeGold->GetFormID();
        }

        float DistanceSquared(const RE::NiPoint3& a, const RE::NiPoint3& b)
        {
            const float dx = a.x - b.x;
            const float dy = a.y - b.y;
            const float dz = a.z - b.z;
            return dx * dx + dy * dy + dz * dz;
        }

        bool HasWorldReference(const RE::TESContainerChangedEvent& a_event)
        {
            return static_cast<bool>(a_event.reference.get());
        }

        std::int32_t ResolveDroppedGoldAmount(const RE::TESContainerChangedEvent& a_event)
        {
            const auto fallback = (std::max)(1, a_event.itemCount);

            if (!HasWorldReference(a_event)) {
                return fallback;
            }

            RE::TESObjectREFR* ref = a_event.reference.get().get();
            if (!ref) {
                return fallback;
            }

            return (std::max)(1, static_cast<std::int32_t>(ref->extraList.GetCount()));
        }

        void DeleteDroppedFakeGoldRef(RE::TESObjectREFR* a_ref)
        {
            if (!a_ref) {
                return;
            }

            a_ref->Disable();
            a_ref->SetDelete(true);
        }

        void QueuePendingNearbyFakeGoldCleanup(const RE::NiPoint3& a_origin, std::int32_t a_amount)
        {
            g_pendingNearbyFakeGoldCleanup.push_back({
                a_origin,
                (std::max)(1, a_amount)
                });
        }

        void ProcessPendingNearbyFakeGoldCleanup()
        {
            if (g_pendingNearbyFakeGoldCleanup.empty()) {
                return;
            }

            RE::PlayerCharacter* player = RE::PlayerCharacter::GetSingleton();
            RE::TESObjectMISC* fakeGold = Forms::GetFakeGold();

            if (!player || !fakeGold) {
                g_pendingNearbyFakeGoldCleanup.clear();
                return;
            }

            RE::TESObjectCELL* cell = player->GetParentCell();
            if (!cell) {
                g_pendingNearbyFakeGoldCleanup.clear();
                return;
            }

            constexpr float kMaxDistSq = 300.0f * 300.0f;

            for (const auto& req : g_pendingNearbyFakeGoldCleanup) {
                std::vector<RE::TESObjectREFR*> refsToDelete;

                cell->ForEachReference([&](RE::TESObjectREFR* ref) {
                    if (!ref) {
                        return RE::BSContainer::ForEachResult::kContinue;
                    }

                    if (ref->GetBaseObject() == fakeGold &&
                        DistanceSquared(ref->GetPosition(), req.origin) <= kMaxDistSq) {
                        refsToDelete.push_back(ref);
                    }

                    return RE::BSContainer::ForEachResult::kContinue;
                    });

                for (RE::TESObjectREFR* ref : refsToDelete) {
                    DeleteDroppedFakeGoldRef(ref);
                }
            }

            g_pendingNearbyFakeGoldCleanup.clear();
        }

        void QueueProcessPendingNearbyFakeGoldCleanup()
        {
            auto* taskInterface = SKSE::GetTaskInterface();
            if (!taskInterface) {
                LOG_ERROR("QueueProcessPendingNearbyFakeGoldCleanup failed: no SKSE task interface.");
                return;
            }

            taskInterface->AddTask([]() {
                ProcessPendingNearbyFakeGoldCleanup();
                });
        }

        void QueueAggressiveNearbyFakeGoldCleanup(const RE::NiPoint3& a_origin, std::int32_t a_amount)
        {
            QueuePendingNearbyFakeGoldCleanup(a_origin, a_amount);
            ProcessPendingNearbyFakeGoldCleanup();

            QueuePendingNearbyFakeGoldCleanup(a_origin, a_amount);
            QueueProcessPendingNearbyFakeGoldCleanup();

            QueuePendingNearbyFakeGoldCleanup(a_origin, a_amount);
            QueueProcessPendingNearbyFakeGoldCleanup();
        }

        void RemoveFakeGoldFromContainer(RE::FormID a_containerID, std::int32_t a_amount)
        {
            RE::TESObjectMISC* fakeGold = Forms::GetFakeGold();
            if (!fakeGold || a_containerID == 0) {
                return;
            }

            RE::TESObjectREFR* containerRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_containerID);
            if (!containerRef) {
                return;
            }

            FakeGoldSyncGuard guard;
            containerRef->RemoveItem(
                fakeGold,
                a_amount,
                RE::ITEM_REMOVE_REASON::kRemove,
                nullptr,
                nullptr);
        }

        void RefreshOpenMenuItemListsNow()
        {
            if (IsVRRuntime()) {
                LOG_TRACE("RefreshOpenMenuItemListsNow skipped on VR runtime.");
                return;
            }

            RE::UI* ui = RE::UI::GetSingleton();
            if (!ui) {
                LOG_ERROR("RefreshOpenMenuItemListsNow failed: UI singleton not found.");
                return;
            }

            if (auto inventoryMenu = ui->GetMenu<RE::InventoryMenu>()) {
                if (auto* itemList = inventoryMenu->GetRuntimeData().itemList) {
                    itemList->Update();
                }
            }

            if (auto containerMenu = ui->GetMenu<RE::ContainerMenu>()) {
                if (auto* itemList = containerMenu->GetRuntimeData().itemList) {
                    itemList->Update();
                }
            }

            if (auto barterMenu = ui->GetMenu<RE::BarterMenu>()) {
                if (auto* itemList = barterMenu->GetRuntimeData().itemList) {
                    itemList->Update();
                }
            }
        }

        void QueueRefreshOpenMenuItemLists()
        {
            if (IsVRRuntime()) {
                LOG_TRACE("QueueRefreshOpenMenuItemLists skipped on VR runtime.");
                return;
            }

            auto* taskInterface = SKSE::GetTaskInterface();
            if (!taskInterface) {
                LOG_ERROR("QueueRefreshOpenMenuItemLists failed: no SKSE task interface.");
                return;
            }

            taskInterface->AddTask([]() {
                RefreshOpenMenuItemListsNow();
                });
        }

        class EventSink final :
            public RE::BSTEventSink<RE::MenuOpenCloseEvent>,
            public RE::BSTEventSink<RE::TESContainerChangedEvent>
        {
        public:
            static EventSink* GetSingleton()
            {
                static EventSink singleton;
                return &singleton;
            }

            void InitializeNow()
            {
                SetFakeGoldPlayable(true);
                Runtime::Refresh();
            }

            RE::BSEventNotifyControl ProcessEvent(
                const RE::MenuOpenCloseEvent* a_event,
                RE::BSTEventSource<RE::MenuOpenCloseEvent>*)
            {
                if (!a_event || !IsRelevantMenu(a_event->menuName)) {
                    return RE::BSEventNotifyControl::kContinue;
                }

                if (IsInventoryStyleMenu(a_event->menuName)) {
                    if (a_event->opening) {
                        SetFakeGoldPlayable(true);

                        if (IsVRRuntime()) {
                            QueueRuntimeRefresh();
                        }
                        else {
                            QueueRefreshOpenMenuItemLists();
                        }
                    }
                    else if (a_event->menuName == RE::InventoryMenu::MENU_NAME) {
                        ProcessPendingNearbyFakeGoldCleanup();
                        Runtime::Refresh();
                    }

                    return RE::BSEventNotifyControl::kContinue;
                }

                if (IsBlockedMenu(a_event->menuName)) {
                    SetFakeGoldPlayable(!a_event->opening);

                    if (IsVRRuntime()) {
                        QueueRuntimeRefresh();
                    }
                    else {
                        QueueRefreshOpenMenuItemLists();
                    }

                    if (!a_event->opening) {
                        Runtime::Refresh();
                    }

                    return RE::BSEventNotifyControl::kContinue;
                }

                if (!a_event->opening && ShouldCheckSettingsOnClose(a_event->menuName)) {
                    if (Settings::ReloadIfChanged()) {
                        Runtime::Refresh();
                    }
                }

                return RE::BSEventNotifyControl::kContinue;
            }

            RE::BSEventNotifyControl ProcessEvent(
                const RE::TESContainerChangedEvent* a_event,
                RE::BSTEventSource<RE::TESContainerChangedEvent>*)
            {
                if (!a_event || m_handlingContainerChange) {
                    return RE::BSEventNotifyControl::kContinue;
                }

                RE::PlayerCharacter* player = RE::PlayerCharacter::GetSingleton();
                if (!player) {
                    return RE::BSEventNotifyControl::kContinue;
                }

                const auto playerID = player->GetFormID();

                if (IsRealGoldBase(a_event->baseObj)) {
                    if (a_event->oldContainer == playerID || a_event->newContainer == playerID) {
                        RefreshWithFakeGoldHidden();
                    }

                    return RE::BSEventNotifyControl::kContinue;
                }

                if (!IsFakeGoldBase(a_event->baseObj) || g_ignoreFakeGoldEvents) {
                    return RE::BSEventNotifyControl::kContinue;
                }

                m_handlingContainerChange = true;

                if (a_event->newContainer == playerID) {
                    RE::TESObjectMISC* fakeGold = Forms::GetFakeGold();
                    if (fakeGold) {
                        FakeGoldSyncGuard guard;
                        player->RemoveItem(
                            fakeGold,
                            a_event->itemCount,
                            RE::ITEM_REMOVE_REASON::kRemove,
                            nullptr,
                            nullptr);
                    }

                    Runtime::Refresh();
                    m_handlingContainerChange = false;
                    return RE::BSEventNotifyControl::kContinue;
                }

                if (a_event->oldContainer == playerID) {
                    const auto amount = ResolveDroppedGoldAmount(*a_event);

                    SetFakeGoldPlayable(false);

                    if (HasWorldReference(*a_event)) {
                        RE::TESObjectREFR* droppedRef = a_event->reference.get().get();

                        RE::NiPoint3 droppedPos = player->GetPosition();
                        RE::NiPoint3 droppedRot = player->GetAngle();

                        if (droppedRef) {
                            droppedPos = droppedRef->GetPosition();
                            droppedRot = droppedRef->GetAngle();
                            DeleteDroppedFakeGoldRef(droppedRef);
                        }

                        Gold::HandleFakeGoldDropAtLocation(amount, droppedPos, droppedRot);
                        QueueAggressiveNearbyFakeGoldCleanup(droppedPos, amount);

                        Runtime::Refresh();
                        RestoreFakeGoldPlayableStateFromMenus();
                    }
                    else if (a_event->newContainer != 0) {
                        RemoveFakeGoldFromContainer(a_event->newContainer, amount);
                        Runtime::Refresh();
                        RestoreFakeGoldPlayableStateFromMenus();
                    }
                    else if (a_event->newContainer == 0) {
                        Gold::HandleFakeGoldDrop(amount);
                        QueueAggressiveNearbyFakeGoldCleanup(player->GetPosition(), amount);

                        Runtime::Refresh();
                        RestoreFakeGoldPlayableStateFromMenus();
                    }
                    else {
                        Runtime::Refresh();
                        RestoreFakeGoldPlayableStateFromMenus();
                    }
                }

                m_handlingContainerChange = false;
                return RE::BSEventNotifyControl::kContinue;
            }

        private:
            bool m_handlingContainerChange{ false };
        };

        bool RegisterMenuSink()
        {
            RE::UI* ui = RE::UI::GetSingleton();
            if (!ui) {
                return false;
            }

            ui->AddEventSink<RE::MenuOpenCloseEvent>(EventSink::GetSingleton());
            return true;
        }

        bool RegisterContainerChangedSink()
        {
            RE::ScriptEventSourceHolder* source = RE::ScriptEventSourceHolder::GetSingleton();
            if (!source) {
                return false;
            }

            source->AddEventSink<RE::TESContainerChangedEvent>(EventSink::GetSingleton());
            return true;
        }
    }

    FakeGoldSyncGuard::FakeGoldSyncGuard()
    {
        BeginFakeGoldSync();
    }

    FakeGoldSyncGuard::~FakeGoldSyncGuard()
    {
        EndFakeGoldSync();
    }

    void BeginFakeGoldSync()
    {
        g_ignoreFakeGoldEvents = true;
    }

    void EndFakeGoldSync()
    {
        g_ignoreFakeGoldEvents = false;
    }

    bool IsIgnoringFakeGoldEvents()
    {
        return g_ignoreFakeGoldEvents;
    }

    bool Install()
    {
        const bool menuOK = RegisterMenuSink();
        const bool containerOK = RegisterContainerChangedSink();

        EventSink::GetSingleton()->InitializeNow();

        return menuOK && containerOK;
    }
}