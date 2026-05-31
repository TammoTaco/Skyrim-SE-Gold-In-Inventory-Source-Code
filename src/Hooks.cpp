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
        bool g_initializing = true;
        bool g_ignoreFakeGoldEvents = false;

        constexpr std::uint32_t kNonPlayableFlag = 1u << 2;

        bool IsVRRuntime() { return REL::Module::IsVR(); }

        float DistanceSquared(const RE::NiPoint3& a, const RE::NiPoint3& b)
        {
            const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
            return dx * dx + dy * dy + dz * dz;
        }

        void QueueRuntimeRefresh()
        {
            auto* task = SKSE::GetTaskInterface();
            if (!task) { LOG_ERROR("QueueRuntimeRefresh: no task interface."); return; }
            task->AddTask([]() { Runtime::Refresh(); });
        }

        // Menu helpers
        // excluded barter since it causes issues

        bool IsRelevantMenu(const RE::BSFixedString& a)
        {
            return a == RE::TweenMenu::MENU_NAME || a == RE::InventoryMenu::MENU_NAME ||
                a == RE::ContainerMenu::MENU_NAME || a == RE::BarterMenu::MENU_NAME ||
                a == RE::Console::MENU_NAME || a == RE::JournalMenu::MENU_NAME;
        }

        bool IsMCMMenu(const RE::BSFixedString& a)
        {
            return a == "Mod Configuration Menu"
                || a == "MCM"
                || a == "SKI_ConfigMenu";
        }

        bool ShouldCheckSettingsOnClose(const RE::BSFixedString& a)
        {
            return a == RE::Console::MENU_NAME
                || a == RE::JournalMenu::MENU_NAME
                || a == RE::TweenMenu::MENU_NAME
                || a == RE::InventoryMenu::MENU_NAME
                || IsMCMMenu(a);
        }

        bool IsBlockedMenu(const RE::BSFixedString& a)
        {
            return a == RE::ContainerMenu::MENU_NAME || a == RE::BarterMenu::MENU_NAME;
        }

        bool IsInventoryStyleMenu(const RE::BSFixedString& a)
        {
            return a == RE::TweenMenu::MENU_NAME || a == RE::InventoryMenu::MENU_NAME;
        }

        // FakeGold playable state
        //annoying but needed for the fakegold to not show up in certain menus.

        void SetFakeGoldPlayable(bool a_playable)
        {
            RE::TESObjectMISC* fakeGold = Forms::GetFakeGold();
            RE::TESObjectMISC* realGold = Forms::GetRealGold();
            if (!fakeGold || !realGold) { LOG_ERROR("SetFakeGoldPlayable: missing forms."); return; }
            const Settings::Data& s = Settings::Get();
            if (a_playable) {
                fakeGold->formFlags &= ~kNonPlayableFlag;
                fakeGold->weight = s.goldHasWeight ? s.goldWeight : 0.0f;
                realGold->weight = 0.0f;
            }
            else {
                fakeGold->formFlags |= kNonPlayableFlag;
                fakeGold->weight = 0.0f;
                realGold->weight = s.goldHasWeight ? s.goldWeight : 0.0f;
            }
        }

        void RestoreFakeGoldPlayableStateFromMenus()
        {
            RE::UI* ui = RE::UI::GetSingleton();
            if (!ui) { SetFakeGoldPlayable(true); return; }
            SetFakeGoldPlayable(!ui->IsMenuOpen(RE::ContainerMenu::MENU_NAME) &&
                !ui->IsMenuOpen(RE::BarterMenu::MENU_NAME));
        }

        void RefreshWithFakeGoldHidden()
        {
            SetFakeGoldPlayable(false);
            Runtime::Refresh();
            RestoreFakeGoldPlayableStateFromMenus();
        }

        // FormID helpers

        bool IsRealGoldBase(RE::FormID id) { auto* f = Forms::GetRealGold(); return f && id == f->GetFormID(); }
        bool IsFakeGoldBase(RE::FormID id) { auto* f = Forms::GetFakeGold(); return f && id == f->GetFormID(); }

        bool IsFakeGoldPickupBase(RE::FormID id)
        {
            if (auto* f = Forms::GetFakeGoldPileBig())     if (id == f->GetFormID()) return true;
            if (auto* f = Forms::GetFakeGoldPileSmall())   if (id == f->GetFormID()) return true;
            if (auto* f = Forms::GetFakeGoldPouchLarge())  if (id == f->GetFormID()) return true;
            if (auto* f = Forms::GetFakeGoldPouchMedium()) if (id == f->GetFormID()) return true;
            if (auto* f = Forms::GetFakeGoldPouchSmall())  if (id == f->GetFormID()) return true;
            return false;
        }

        //drop helpers

        bool HasWorldReference(const RE::TESContainerChangedEvent& e) { return static_cast<bool>(e.reference.get()); }

        std::int32_t ResolveDroppedGoldAmount(const RE::TESContainerChangedEvent& e)
        {
            const auto fallback = (std::max)(1, e.itemCount);
            if (!HasWorldReference(e)) return fallback;
            RE::TESObjectREFR* ref = e.reference.get().get();
            return ref ? (std::max)(1, static_cast<std::int32_t>(ref->extraList.GetCount())) : fallback;
        }

        void DeleteDroppedFakeGoldRef(RE::TESObjectREFR* a_ref)
        {
            if (!a_ref) return;
            a_ref->Disable();
            a_ref->SetDelete(true);
        }

        // Stray FakeGold cleanup 
        // cleanup spread over 1 second 

        void QueueRepeatedNearbyFakeGoldCleanup(RE::NiPoint3 a_origin, int a_frames)
        {
            auto* task = SKSE::GetTaskInterface();
            if (!task || a_frames <= 0) return;

            task->AddTask([a_origin, a_frames]() {
                RE::PlayerCharacter* player = RE::PlayerCharacter::GetSingleton();
                RE::TESObjectMISC* fakeGold = Forms::GetFakeGold();

                if (player && fakeGold) {
                    RE::TESObjectCELL* cell = player->GetParentCell();
                    if (cell) {
                        constexpr float kMaxDistSq = 400.0f * 400.0f;
                        std::vector<RE::TESObjectREFR*> toDelete;

                        cell->ForEachReference([&](RE::TESObjectREFR* ref) {
                            if (ref && !ref->IsDisabled() &&
                                ref->GetBaseObject() == fakeGold &&
                                DistanceSquared(ref->GetPosition(), a_origin) <= kMaxDistSq)
                                toDelete.push_back(ref);
                            return RE::BSContainer::ForEachResult::kContinue;
                            });

                        for (auto* ref : toDelete) {
                            LOG_TRACE("RepeatedCleanup: deleting stray FakeGold ref {:08X} ({} frames left).",
                                ref->GetFormID(), a_frames);
                            ref->Disable();
                            ref->SetDelete(true);
                        }
                    }
                }

                // Schedule the next pass
                QueueRepeatedNearbyFakeGoldCleanup(a_origin, a_frames - 1);
                });
        }

        // Container helpers

        void RemoveFakeGoldFromContainer(RE::FormID a_containerID, std::int32_t a_amount)
        {
            RE::TESObjectMISC* fakeGold = Forms::GetFakeGold();
            if (!fakeGold || a_containerID == 0) return;
            RE::TESObjectREFR* containerRef = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_containerID);
            if (!containerRef) return;
            FakeGoldSyncGuard guard;
            containerRef->RemoveItem(fakeGold, a_amount, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
        }

        // Menu list refresh
        void RefreshOpenMenuItemListsNow()
        {
            if (IsVRRuntime()) return;
            RE::UI* ui = RE::UI::GetSingleton();
            if (!ui) return;
            auto refreshList = [](auto menu) { if (menu) { if (auto* list = menu->GetRuntimeData().itemList) list->Update(); } };
            refreshList(ui->GetMenu<RE::InventoryMenu>());
            refreshList(ui->GetMenu<RE::ContainerMenu>());
            refreshList(ui->GetMenu<RE::BarterMenu>());
        }

        void QueueRefreshOpenMenuItemLists()
        {
            if (IsVRRuntime()) return;
            auto* task = SKSE::GetTaskInterface();
            if (!task) return;
            task->AddTask([]() { RefreshOpenMenuItemListsNow(); });
        }

        // Event sink

        class EventSink final :
            public RE::BSTEventSink<RE::MenuOpenCloseEvent>,
            public RE::BSTEventSink<RE::TESContainerChangedEvent>,
            public RE::BSTEventSink<RE::TESHarvestedEvent::ItemHarvested>,
            public RE::BSTEventSink<RE::TESActivateEvent>,
            public RE::BSTEventSink<RE::TESHitEvent>
        {
        public:
            static EventSink* GetSingleton() { static EventSink s; return &s; }

            void InitializeNow()
            {
                SetFakeGoldPlayable(true);
                Runtime::Refresh();
                g_initializing = false;
            }

            // Menu open/Menu close 

            RE::BSEventNotifyControl ProcessEvent(
                const RE::MenuOpenCloseEvent* a_event,
                RE::BSTEventSource<RE::MenuOpenCloseEvent>*)
            {
                if (!a_event || !IsRelevantMenu(a_event->menuName))
                    return RE::BSEventNotifyControl::kContinue;

                if (IsInventoryStyleMenu(a_event->menuName)) {
                    if (a_event->opening) {
                        SetFakeGoldPlayable(true);
                        IsVRRuntime() ? QueueRuntimeRefresh() : QueueRefreshOpenMenuItemLists();
                    }
                    else if (a_event->menuName == RE::InventoryMenu::MENU_NAME) {
                        Runtime::Refresh();
                    }
                    return RE::BSEventNotifyControl::kContinue;
                }

                if (IsBlockedMenu(a_event->menuName)) {
                    SetFakeGoldPlayable(!a_event->opening);
                    IsVRRuntime() ? QueueRuntimeRefresh() : QueueRefreshOpenMenuItemLists();
                    if (!a_event->opening) Runtime::Refresh();
                    return RE::BSEventNotifyControl::kContinue;
                }

                if (!a_event->opening && ShouldCheckSettingsOnClose(a_event->menuName)) {
                    const bool changed = Settings::ReloadIfChanged();
                    if (changed) {
                        LOG_TRACE("Settings reloaded from menu close: {}", a_event->menuName.c_str());
                        Runtime::Refresh();
                        Gold::SyncFakeGoldToRealGold();
                        Gold::ApplyGoldWeight();
                    }
                }

                return RE::BSEventNotifyControl::kContinue;
            }

            //Harvest/Pickup

            RE::BSEventNotifyControl ProcessEvent(
                const RE::TESHarvestedEvent::ItemHarvested* a_event,
                RE::BSTEventSource<RE::TESHarvestedEvent::ItemHarvested>*)
            {
                if (a_event && a_event->produceItem && IsFakeGoldPickupBase(a_event->produceItem->GetFormID()))
                    LOG_TRACE("ItemHarvested fired for {:08X} — should have been caught by TESActivateEvent.",
                        a_event->produceItem->GetFormID());
                return RE::BSEventNotifyControl::kContinue;
            }

            //Activate/Pickup

            RE::BSEventNotifyControl ProcessEvent(
                const RE::TESActivateEvent* a_event,
                RE::BSTEventSource<RE::TESActivateEvent>*)
            {
                if (!a_event)
                    return RE::BSEventNotifyControl::kContinue;

                RE::TESObjectREFR* activated = a_event->objectActivated.get();
                if (!activated)
                    return RE::BSEventNotifyControl::kContinue;

                RE::TESForm* baseObj = activated->GetBaseObject();
                if (!baseObj || !IsFakeGoldPickupBase(baseObj->GetFormID()))
                    return RE::BSEventNotifyControl::kContinue;

                RE::TESObjectREFR* actionRef = a_event->actionRef.get();
                RE::Actor* receiver = actionRef ? actionRef->As<RE::Actor>() : nullptr;

                LOG_TRACE("TESActivateEvent: ref {:08X} (base {:08X}) activated by {:08X}.",
                    activated->GetFormID(), baseObj->GetFormID(),
                    actionRef ? actionRef->GetFormID() : 0);

                if (Gold::HandleFakeGoldPickup(activated, baseObj->GetFormID(), receiver)) {
                    activated->Disable();
                    activated->SetDelete(true);
                }

                return RE::BSEventNotifyControl::kContinue;
            }

            // Hit/Explosion

            RE::BSEventNotifyControl ProcessEvent(
                const RE::TESHitEvent* a_event,
                RE::BSTEventSource<RE::TESHitEvent>*)
            {
                if (!a_event) return RE::BSEventNotifyControl::kContinue;

                RE::TESObjectREFR* target = a_event->target.get();
                if (!target) return RE::BSEventNotifyControl::kContinue;

                RE::TESForm* baseObj = target->GetBaseObject();
                if (!baseObj || !IsFakeGoldPickupBase(baseObj->GetFormID()))
                    return RE::BSEventNotifyControl::kContinue;

                if (!target->extraList.HasType(RE::ExtraDataType::kOwnership))
                    return RE::BSEventNotifyControl::kContinue;

                RE::TESObjectREFR* aggressor = a_event->cause.get();
                LOG_TRACE("TESHitEvent: ref {:08X} (base {:08X}) hit by {:08X}.",
                    target->GetFormID(), baseObj->GetFormID(),
                    aggressor ? aggressor->GetFormID() : 0);

                Gold::HandleFakeGoldHit(target, aggressor);
                return RE::BSEventNotifyControl::kContinue;
            }

            //Drop/Pickup

            RE::BSEventNotifyControl ProcessEvent(
                const RE::TESContainerChangedEvent* a_event,
                RE::BSTEventSource<RE::TESContainerChangedEvent>*)
            {
                if (!a_event || m_handlingContainerChange || g_initializing)
                    return RE::BSEventNotifyControl::kContinue;
                if (a_event->itemCount <= 0)
                    return RE::BSEventNotifyControl::kContinue;

                RE::PlayerCharacter* player = RE::PlayerCharacter::GetSingleton();
                if (!player) return RE::BSEventNotifyControl::kContinue;

                const RE::FormID playerID = player->GetFormID();

                //Resync after gold change
                if (IsRealGoldBase(a_event->baseObj)) {
                    if (a_event->oldContainer == playerID || a_event->newContainer == playerID)
                        RefreshWithFakeGoldHidden();
                    return RE::BSEventNotifyControl::kContinue;
                }

                if (!IsFakeGoldBase(a_event->baseObj) || g_ignoreFakeGoldEvents)
                    return RE::BSEventNotifyControl::kContinue;

                m_handlingContainerChange = true;

                // Remove fakegold if it gets mistakenly picked up
                if (a_event->newContainer == playerID) {
                    RE::TESObjectMISC* fakeGold = Forms::GetFakeGold();
                    if (fakeGold) {
                        FakeGoldSyncGuard guard;
                        player->RemoveItem(fakeGold, a_event->itemCount,
                            RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                    }
                    Runtime::Refresh();
                    m_handlingContainerChange = false;
                    return RE::BSEventNotifyControl::kContinue;
                }

                // FakeGold dropped from player inventory
                if (a_event->oldContainer == playerID) {
                    const std::int32_t amount = ResolveDroppedGoldAmount(*a_event);
                    SetFakeGoldPlayable(false);

                    if (HasWorldReference(*a_event)) {
                        RE::TESObjectREFR* droppedRef = a_event->reference.get().get();
                        if (!droppedRef || droppedRef->GetBaseObject() != Forms::GetFakeGold()) {
                            m_handlingContainerChange = false;
                            return RE::BSEventNotifyControl::kContinue;
                        }

                        const RE::NiPoint3 pos = droppedRef->GetPosition();
                        const RE::NiPoint3 rot = droppedRef->GetAngle();

                        // Attempt immediate delete, then keep scanning for
                        // 60 frames should do it
                        DeleteDroppedFakeGoldRef(droppedRef);
                        Gold::HandleFakeGoldDropAtLocation(amount, pos, rot);
                        QueueRepeatedNearbyFakeGoldCleanup(pos, 60);
                    }
                    else if (a_event->newContainer != 0) {
                        RemoveFakeGoldFromContainer(a_event->newContainer, amount);
                    }
                    else {
                        Gold::HandleFakeGoldDrop(amount);
                        QueueRepeatedNearbyFakeGoldCleanup(player->GetPosition(), 60);
                    }

                    Runtime::Refresh();
                    RestoreFakeGoldPlayableStateFromMenus();
                }

                m_handlingContainerChange = false;
                return RE::BSEventNotifyControl::kContinue;
            }

        private:
            bool m_handlingContainerChange{ false };
        };

        // Sink registration

        bool RegisterMenuSink()
        {
            RE::UI* ui = RE::UI::GetSingleton();
            if (!ui) return false;
            ui->AddEventSink<RE::MenuOpenCloseEvent>(EventSink::GetSingleton());
            return true;
        }

        bool RegisterContainerChangedSink()
        {
            RE::ScriptEventSourceHolder* source = RE::ScriptEventSourceHolder::GetSingleton();
            if (!source) return false;
            source->AddEventSink<RE::TESContainerChangedEvent>(EventSink::GetSingleton());
            source->AddEventSink<RE::TESActivateEvent>(EventSink::GetSingleton());
            source->AddEventSink<RE::TESHitEvent>(EventSink::GetSingleton());
            return true;
        }
    }


    // Public
    
    // god i love my safeguards, skyrim is a mess and the plugin would shid its pants otherwise
    FakeGoldSyncGuard::FakeGoldSyncGuard() { BeginFakeGoldSync(); }
    FakeGoldSyncGuard::~FakeGoldSyncGuard() { EndFakeGoldSync(); }

    void BeginFakeGoldSync() { g_ignoreFakeGoldEvents = true; }
    void EndFakeGoldSync() { g_ignoreFakeGoldEvents = false; }
    bool IsIgnoringFakeGoldEvents() { return g_ignoreFakeGoldEvents; }

    bool Install()
    {
        const bool menuOK = RegisterMenuSink();
        const bool containerOK = RegisterContainerChangedSink();
        EventSink::GetSingleton()->InitializeNow();
        return menuOK && containerOK;
    }

    bool RegisterHarvestSink()
    {
        static bool s_registered = false;
        if (s_registered) { LOG_INFO("RegisterHarvestSink: already registered."); return true; }
        auto* source = RE::TESHarvestedEvent::GetEventSource();
        if (!source) { LOG_ERROR("RegisterHarvestSink: source not found."); return false; }
        source->AddEventSink<RE::TESHarvestedEvent::ItemHarvested>(EventSink::GetSingleton());
        s_registered = true;
        LOG_INFO("RegisterHarvestSink: registered sucessfully.");
        return true;
    }
}