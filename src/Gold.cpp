#include "Gold.h"

#include "Forms.h"
#include "Hooks.h"
#include "Settings.h"
#include "util/LogUtil.h"

#include <RE/Skyrim.h>
#include <random>

namespace DLLMAIN::GoldInInventory::Gold
{
    namespace
    {
        struct SpawnEntry
        {
            RE::TESBoundObject* form{ nullptr };
            std::int32_t        value{ 0 };
            const char* name{ "" };
            bool                enabled{ false };
        };

        bool g_handlingFakeGoldDrop = false;

        class ScopedFakeGoldDropGuard
        {
        public:
            explicit ScopedFakeGoldDropGuard(bool& a_flag) :
                _flag(a_flag), _entered(!a_flag)
            {
                if (_entered) _flag = true;
            }
            ~ScopedFakeGoldDropGuard() { if (_entered) _flag = false; }
            [[nodiscard]] bool Entered() const { return _entered; }
        private:
            bool& _flag;
            bool  _entered;
        };

        RE::PlayerCharacter* GetPlayer() { return RE::PlayerCharacter::GetSingleton(); }

        bool GetPlayerAndRealGold(RE::PlayerCharacter*& a_player, RE::TESObjectMISC*& a_realGold)
        {
            a_player = GetPlayer();
            a_realGold = Forms::GetRealGold();
            if (!a_player || !a_realGold) { LOG_ERROR("GetPlayerAndRealGold: missing forms."); return false; }
            return true;
        }

        bool GetPlayerAndFakeGold(RE::PlayerCharacter*& a_player, RE::TESObjectMISC*& a_fakeGold)
        {
            a_player = GetPlayer();
            a_fakeGold = Forms::GetFakeGold();
            if (!a_player || !a_fakeGold) { LOG_ERROR("GetPlayerAndFakeGold: missing forms."); return false; }
            return true;
        }

        bool GetAllForms(RE::PlayerCharacter*& a_player, RE::TESObjectMISC*& a_realGold, RE::TESObjectMISC*& a_fakeGold)
        {
            a_player = GetPlayer();
            a_realGold = Forms::GetRealGold();
            a_fakeGold = Forms::GetFakeGold();
            if (!a_player || !a_realGold || !a_fakeGold) { LOG_ERROR("GetAllForms: missing forms."); return false; }
            return true;
        }

        bool IsPileObject(const char* a_name)
        {
            if (!a_name) return false;
            const std::string_view n(a_name);
            return n == "FakeGoldPileSmall" || n == "FakeGoldPileBig";
        }

        float GetModelLift(const char* a_name)
        {
            if (!a_name) return 50.0f;
            const std::string_view n(a_name);
            return (n == "FakeGoldPileSmall" || n == "FakeGoldPileBig") ? 0.0f : 50.0f;
        }

        RE::NiPoint3 GetScatterOffset(std::int32_t a_index)
        {
            constexpr float kBaseRadius = 28.0f;
            constexpr float kRadiusStep = 16.0f;
            constexpr float kTwoPi = 6.2831853f;

            std::int32_t remaining = a_index;
            std::int32_t ring = 0;
            std::int32_t ringSize = 6;

            while (remaining >= ringSize) { remaining -= ringSize; ++ring; ringSize = 6 + (ring * 4); }

            const float angleStep = kTwoPi / static_cast<float>(ringSize);
            const float ringOffset = (ring % 2 == 0) ? 0.0f : (angleStep * 0.5f);
            const float angle = static_cast<float>(remaining) * angleStep + ringOffset;
            const float radius = kBaseRadius + kRadiusStep * static_cast<float>(ring);

            return { std::cos(angle) * radius, std::sin(angle) * radius, 0.0f };
        }

        void SetSpawnedRefOwnerToPlayer(RE::TESObjectREFR* a_ref)
        {
            if (!a_ref) return;
            RE::PlayerCharacter* player = RE::PlayerCharacter::GetSingleton();
            if (!player) return;
            if (a_ref->extraList.HasType(RE::ExtraDataType::kOwnership))
                a_ref->extraList.RemoveByType(RE::ExtraDataType::kOwnership);
            if (auto* base = player->GetActorBase()) {
                a_ref->extraList.SetOwner(base);
                LOG_TRACE("Set spawned ref owner to player.");
            }
        }

        void ConfigureSpawnedRef(RE::TESObjectREFR* a_ref, const RE::NiPoint3& a_pos, const RE::NiPoint3& a_rot, std::int32_t a_goldValue)
        {
            SetSpawnedRefOwnerToPlayer(a_ref);
            if (a_goldValue > 0) {
                a_ref->extraList.SetCount(static_cast<std::uint16_t>(a_goldValue));
                LOG_TRACE("Stamped ExtraCount={} on spawned ref.", a_goldValue);
            }
            RE::NiPoint3 rot = a_rot; rot.x = 0.0f; rot.y = 0.0f;
            a_ref->SetPosition(a_pos);
            a_ref->SetAngle(rot);
        }

        //Physics impulse

        constexpr float kImpulseLateralMin = 1.8f;
        constexpr float kImpulseLateralMax = 3.2f;
        constexpr float kImpulseVertical = 2.5f;

        // RNG for the impulse.
        std::mt19937                          g_impulseRng{ std::random_device{}() };
        std::uniform_real_distribution<float> g_impulseAngle(0.0f, 6.2831853f);
        std::uniform_real_distribution<float> g_impulseLateral(kImpulseLateralMin, kImpulseLateralMax);

        void ApplyPhysicsImpulseToRef(RE::TESObjectREFR* a_ref)
        {
            if (!a_ref) return;

            RE::NiAVObject* node = a_ref->Get3D();
            if (!node) {
                LOG_TRACE("ApplyPhysicsImpulseToRef: no 3D node for {:08X}, skipping.", a_ref->GetFormID());
                return;
            }

            auto* colObj = node->collisionObject.get();
            if (!colObj) {
                LOG_TRACE("ApplyPhysicsImpulseToRef: no collision object for {:08X}, skipping.", a_ref->GetFormID());
                return;
            }

            auto* bhkCol = static_cast<RE::bhkNiCollisionObject*>(colObj);
            if (!bhkCol || !bhkCol->body) {
                LOG_TRACE("ApplyPhysicsImpulseToRef: no bhk body for {:08X}, skipping.", a_ref->GetFormID());
                return;
            }

            RE::bhkRigidBody* rigidBody = bhkCol->body->AsBhkRigidBody();
            if (!rigidBody) {
                LOG_TRACE("ApplyPhysicsImpulseToRef: not a bhkRigidBody for {:08X}, skipping.", a_ref->GetFormID());
                return;
            }

            const float angle = g_impulseAngle(g_impulseRng);
            const float lateral = g_impulseLateral(g_impulseRng);

            RE::hkVector4 vel{
                std::cos(angle) * lateral,
                std::sin(angle) * lateral,
                kImpulseVertical,
                0.0f
            };

            rigidBody->SetLinearVelocity(vel);

            LOG_TRACE("ApplyPhysicsImpulseToRef: set velocity ({:.2f}, {:.2f}, {:.2f}) on {:08X}.",
                vel.quad.m128_f32[0],
                vel.quad.m128_f32[1],
                vel.quad.m128_f32[2],
                a_ref->GetFormID());
        }

        // Frame chaining tasks is good good
        void RunAfterFrames(std::uint32_t a_frames, std::function<void()> a_action)
        {
            auto* task = SKSE::GetTaskInterface();
            if (!task) return;

            if (a_frames == 0) {
                task->AddTask(std::move(a_action));
                return;
            }

            task->AddTask([a_frames, a_action = std::move(a_action)]() mutable {
                RunAfterFrames(a_frames - 1, std::move(a_action));
                });
        }

        bool SpawnPhysicsBurst(RE::PlayerCharacter* a_player, std::int32_t a_amount,
            const RE::NiPoint3& a_pos, const RE::NiPoint3& a_rot)
        {
            RE::TESObjectMISC* realGold = Forms::GetRealGold();
            if (!a_player || !realGold || a_amount <= 0) return false;

            std::vector<RE::FormID> spawnedIDs;
            spawnedIDs.reserve(a_amount);

            for (std::int32_t i = 0; i < a_amount; ++i) {
                RE::NiPointer<RE::TESObjectREFR> placed = a_player->PlaceObjectAtMe(realGold, false);
                if (!placed) {
                    LOG_ERROR("SpawnPhysicsBurst: PlaceObjectAtMe returned null at index [{}].", i);
                    continue;
                }

                RE::TESObjectREFR* ref = placed.get();
                if (!ref) {
                    LOG_ERROR("SpawnPhysicsBurst: placed ref was null at index [{}].", i);
                    continue;
                }

                RE::NiPoint3 spawnPos = a_pos;
                spawnPos.z += 4.0f;
                ConfigureSpawnedRef(ref, spawnPos, a_rot, 0);
                spawnedIDs.push_back(ref->GetFormID());
            }

            if (spawnedIDs.empty()) {
                a_player->AddObjectToContainer(realGold, nullptr, a_amount, nullptr);
                LOG_ERROR("SpawnPhysicsBurst: all spawns failed, gold returned.");
                return false;
            }

            LOG_TRACE("SpawnPhysicsBurst: spawned {}/{} coins, queueing impulse task.",
                static_cast<int>(spawnedIDs.size()+1), a_amount+1);

            // Wait 3 frames before applying impulses, 3 is a good number, i like 3
            RunAfterFrames(3, [ids = std::move(spawnedIDs)]() {
                for (const RE::FormID id : ids) {
                    RE::TESObjectREFR* ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(id);
                    if (ref) ApplyPhysicsImpulseToRef(ref);
                }
                });

            return true;
        }

        // Radius scatter

        bool SpawnWorldObjectCount(
            RE::PlayerCharacter* a_player, RE::TESBoundObject* a_form,
            std::int32_t a_count, const char* a_name, std::int32_t a_goldValue = 0)
        {
            if (!a_player || !a_form || a_count <= 0) { if (a_count > 0) LOG_ERROR("SpawnWorldObjectCount: invalid args."); return true; }
            const RE::NiPoint3 basePos = a_player->GetPosition();
            const RE::NiPoint3 baseRot = a_player->GetAngle();
            for (std::int32_t i = 0; i < a_count; ++i) {
                RE::NiPointer<RE::TESObjectREFR> placed = a_player->PlaceObjectAtMe(a_form, false);
                if (!placed) { LOG_ERROR("SpawnWorldObjectCount: PlaceObjectAtMe failed [{}].", i); return false; }
                RE::TESObjectREFR* ref = placed.get();
                if (!ref) continue;
                const RE::NiPoint3 scatter = GetScatterOffset(i);
                RE::NiPoint3 pos = basePos;
                pos.x += scatter.x; pos.y += scatter.y; pos.z += GetModelLift(a_name);
                if (i == 0 && !IsPileObject(a_name)) pos.z += 1.5f;
                ConfigureSpawnedRef(ref, pos, baseRot, a_goldValue);
            }
            return true;
        }

        bool SpawnWorldObjectCountAtLocation(
            RE::PlayerCharacter* a_player, RE::TESBoundObject* a_form,
            std::int32_t a_count, const char* a_name,
            const RE::NiPoint3& a_anchorPos, const RE::NiPoint3& a_anchorRot,
            std::int32_t a_goldValue = 0)
        {
            if (!a_player || !a_form || a_count <= 0) { if (a_count > 0) LOG_ERROR("SpawnWorldObjectCountAtLocation: invalid args."); return true; }
            for (std::int32_t i = 0; i < a_count; ++i) {
                RE::NiPointer<RE::TESObjectREFR> placed = a_player->PlaceObjectAtMe(a_form, false);
                if (!placed) { LOG_ERROR("SpawnWorldObjectCountAtLocation: PlaceObjectAtMe failed [{}].", i); return false; }
                RE::TESObjectREFR* ref = placed.get();
                if (!ref) continue;
                const RE::NiPoint3 scatter = GetScatterOffset(i);
                RE::NiPoint3 pos = a_anchorPos;
                pos.x += scatter.x; pos.y += scatter.y; pos.z += GetModelLift(a_name);
                if (i == 0 && !IsPileObject(a_name)) pos.z += 1.5f;
                ConfigureSpawnedRef(ref, pos, a_anchorRot, a_goldValue);
            }
            return true;
        }

        bool SpawnWorldObjectCount(RE::PlayerCharacter* a_player, const SpawnEntry& a_entry, std::int32_t a_count)
        {
            return SpawnWorldObjectCount(a_player, a_entry.form, a_count, a_entry.name, a_entry.value);
        }

        bool SpawnWorldObjectCountAtLocation(RE::PlayerCharacter* a_player, const SpawnEntry& a_entry, std::int32_t a_count, const RE::NiPoint3& a_pos, const RE::NiPoint3& a_rot)
        {
            return SpawnWorldObjectCountAtLocation(a_player, a_entry.form, a_count, a_entry.name, a_pos, a_rot, a_entry.value);
        }

        bool SpawnRealGoldWorldCount(RE::PlayerCharacter* a_player, std::int32_t a_count)
        {
            RE::TESObjectMISC* rg = Forms::GetRealGold();
            if (!a_player || !rg) { LOG_ERROR("SpawnRealGoldWorldCount: missing forms."); return false; }
            return SpawnWorldObjectCount(a_player, rg, a_count, "RealGold");
        }

        bool SpawnRealGoldWorldCountAtLocation(RE::PlayerCharacter* a_player, std::int32_t a_count, const RE::NiPoint3& a_pos, const RE::NiPoint3& a_rot)
        {
            RE::TESObjectMISC* rg = Forms::GetRealGold();
            if (!a_player || !rg) { LOG_ERROR("SpawnRealGoldWorldCountAtLocation: missing forms."); return false; }
            return SpawnWorldObjectCountAtLocation(a_player, rg, a_count, "RealGold", a_pos, a_rot);
        }

        std::vector<SpawnEntry> BuildSpawnTable()
        {
            const Settings::Data& s = Settings::Get();
            std::vector<SpawnEntry> table{
                { Forms::GetFakeGoldPileBig(),     s.goldPileBigValue,     "FakeGoldPileBig",     s.enableFakeGoldPileBig     },
                { Forms::GetFakeGoldPileSmall(),   s.goldPileSmallValue,   "FakeGoldPileSmall",   s.enableFakeGoldPileSmall   },
                { Forms::GetFakeGoldPouchLarge(),  s.goldPouchLargeValue,  "FakeGoldPouchLarge",  s.enableFakeGoldPouchLarge  },
                { Forms::GetFakeGoldPouchMedium(), s.goldPouchMediumValue, "FakeGoldPouchMedium", s.enableFakeGoldPouchMedium },
                { Forms::GetFakeGoldPouchSmall(),  s.goldPouchSmallValue,  "FakeGoldPouchSmall",  s.enableFakeGoldPouchSmall  },
            };
            table.erase(std::remove_if(table.begin(), table.end(), [](const SpawnEntry& e) { return !e.enabled || !e.form || e.value <= 0; }), table.end());
            std::sort(table.begin(), table.end(), [](const SpawnEntry& a, const SpawnEntry& b) { return a.value > b.value; });
            return table;
        }

        bool SpawnConfiguredGoldDrop_NoInventoryRemoval(std::int32_t a_amount)
        {
            RE::PlayerCharacter* player = GetPlayer();
            if (!player || a_amount <= 0) { LOG_ERROR("SpawnConfiguredGoldDrop_NoInventoryRemoval: invalid."); return false; }
            const auto table = BuildSpawnTable();
            if (table.empty()) {
                LOG_TRACE("SpawnConfiguredGoldDrop_NoInventoryRemoval: no enabled types, spawning {} individual coins.", a_amount);
                return SpawnRealGoldWorldCount(player, a_amount);
            }
            std::int32_t remaining = a_amount;
            for (const auto& entry : table) {
                const std::int32_t count = remaining / entry.value;
                if (count <= 0) continue;
                if (!SpawnWorldObjectCount(player, entry, count)) return false;
                remaining -= count * entry.value;
            }
            if (remaining > 0 && !SpawnRealGoldWorldCount(player, remaining)) {
                LOG_ERROR("SpawnConfiguredGoldDrop_NoInventoryRemoval: remainder spawn failed ({}).", remaining);
                return false;
            }
            return true;
        }

        bool SpawnConfiguredGoldDrop_NoInventoryRemovalAtLocation(std::int32_t a_amount, const RE::NiPoint3& a_pos, const RE::NiPoint3& a_rot)
        {
            RE::PlayerCharacter* player = GetPlayer();
            if (!player || a_amount <= 0) { LOG_ERROR("SpawnConfiguredGoldDrop_NoInventoryRemovalAtLocation: invalid."); return false; }
            const auto table = BuildSpawnTable();
            if (table.empty()) {
                LOG_TRACE("SpawnConfiguredGoldDrop_NoInventoryRemovalAtLocation: no enabled types, spawning {} individual coins.", a_amount);
                return SpawnRealGoldWorldCountAtLocation(player, a_amount, a_pos, a_rot);
            }
            std::int32_t remaining = a_amount;
            for (const auto& entry : table) {
                const std::int32_t count = remaining / entry.value;
                if (count <= 0) continue;
                if (!SpawnWorldObjectCountAtLocation(player, entry, count, a_pos, a_rot)) return false;
                remaining -= count * entry.value;
            }
            if (remaining > 0 && !SpawnRealGoldWorldCountAtLocation(player, remaining, a_pos, a_rot)) {
                LOG_ERROR("SpawnConfiguredGoldDrop_NoInventoryRemovalAtLocation: remainder failed ({}).", remaining);
                return false;
            }
            return true;
        }

        bool HandleFakeGoldDropImpl(std::int32_t a_amount, bool a_useAnchor, const RE::NiPoint3& a_anchorPos, const RE::NiPoint3& a_anchorRot)
        {
            ScopedFakeGoldDropGuard dropGuard(g_handlingFakeGoldDrop);
            if (!dropGuard.Entered()) { LOG_WARN("HandleFakeGoldDropImpl: re-entry ignored."); return false; }

            RE::PlayerCharacter* player = nullptr;
            RE::TESObjectMISC* realGold = nullptr;
            if (!GetPlayerAndRealGold(player, realGold)) return false;

            a_amount = std::clamp(a_amount, 0, player->GetItemCount(realGold));
            if (a_amount <= 0) { LOG_WARN("HandleFakeGoldDropImpl: nothing to drop."); return false; }

            const std::int32_t coinThreshold = Settings::Get().goldPouchSmallValue;
            LOG_TRACE("HandleFakeGoldDropImpl: amount={} threshold={} useAnchor={}", a_amount, coinThreshold, a_useAnchor);

            bool ok = false;

            if (a_amount < coinThreshold) {
                LOG_TRACE("HandleFakeGoldDropImpl: below threshold, dropping {} coins via DropObject.", a_amount);
                for (std::int32_t i = 0; i < a_amount; ++i)
                    player->DropObject(realGold, nullptr, 1);
                ok = true;
            }
            else {
                player->RemoveItem(realGold, a_amount, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                ok = a_useAnchor
                    ? SpawnConfiguredGoldDrop_NoInventoryRemovalAtLocation(a_amount, a_anchorPos, a_anchorRot)
                    : SpawnConfiguredGoldDrop_NoInventoryRemoval(a_amount);
                if (!ok) {
                    player->AddObjectToContainer(realGold, nullptr, a_amount, nullptr);
                    SyncFakeGoldToRealGold();
                    return false;
                }
            }

            SyncFakeGoldToRealGold();
            return ok;
        }

        std::int32_t GetConfiguredValueForForm(RE::FormID a_formID)
        {
            const Settings::Data& s = Settings::Get();
            if (auto* f = Forms::GetFakeGoldPileBig())     if (a_formID == f->GetFormID()) return s.goldPileBigValue;
            if (auto* f = Forms::GetFakeGoldPileSmall())   if (a_formID == f->GetFormID()) return s.goldPileSmallValue;
            if (auto* f = Forms::GetFakeGoldPouchLarge())  if (a_formID == f->GetFormID()) return s.goldPouchLargeValue;
            if (auto* f = Forms::GetFakeGoldPouchMedium()) if (a_formID == f->GetFormID()) return s.goldPouchMediumValue;
            if (auto* f = Forms::GetFakeGoldPouchSmall())  if (a_formID == f->GetFormID()) return s.goldPouchSmallValue;
            return 0;
        }

        bool GetCanExplodeForForm(RE::FormID a_formID)
        {
            const Settings::Data& s = Settings::Get();
            if (auto* f = Forms::GetFakeGoldPileBig())     if (a_formID == f->GetFormID()) return s.largePileCanExplode;
            if (auto* f = Forms::GetFakeGoldPileSmall())   if (a_formID == f->GetFormID()) return s.smallPileCanExplode;
            if (auto* f = Forms::GetFakeGoldPouchLarge())  if (a_formID == f->GetFormID()) return s.largePouchCanExplode;
            if (auto* f = Forms::GetFakeGoldPouchMedium()) if (a_formID == f->GetFormID()) return s.mediumPouchCanExplode;
            if (auto* f = Forms::GetFakeGoldPouchSmall())  if (a_formID == f->GetFormID()) return s.smallPouchCanExplode;
            return false;
        }
    }


    //Public

    std::int32_t GetRealGoldCount()
    {
        RE::PlayerCharacter* p = nullptr; RE::TESObjectMISC* rg = nullptr;
        return GetPlayerAndRealGold(p, rg) ? p->GetItemCount(rg) : 0;
    }

    std::int32_t GetFakeGoldCount()
    {
        RE::PlayerCharacter* p = nullptr; RE::TESObjectMISC* fg = nullptr;
        return GetPlayerAndFakeGold(p, fg) ? p->GetItemCount(fg) : 0;
    }

    bool SyncFakeGoldToRealGold()
    {
        RE::PlayerCharacter* player = nullptr;
        RE::TESObjectMISC* realGold = nullptr;
        RE::TESObjectMISC* fakeGold = nullptr;
        if (!GetAllForms(player, realGold, fakeGold)) return false;

        const std::int32_t    realCount = player->GetItemCount(realGold);
        const std::int32_t    fakeCount = player->GetItemCount(fakeGold);
        const Settings::Data& settings = Settings::Get();

        Hooks::FakeGoldSyncGuard syncGuard;

        if (!settings.showGoldInInventory) {
            if (fakeCount > 0) {
                player->RemoveItem(fakeGold, fakeCount, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                LOG_TRACE("SyncFakeGoldToRealGold: showGoldInInventory=false, removed {} FakeGold.", fakeCount);
            }
            return true;
        }

        if (fakeCount == realCount) {
            LOG_DEBUG("SyncFakeGoldToRealGold: already in sync (real={} fake={}).", realCount, fakeCount);
            return true;
        }

        if (fakeCount > 0) player->RemoveItem(fakeGold, fakeCount, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
        if (realCount > 0) player->AddObjectToContainer(fakeGold, nullptr, realCount, nullptr);

        LOG_TRACE("SyncFakeGoldToRealGold: synced (real={} fake={}).", realCount, player->GetItemCount(fakeGold));
        return true;
    }

    bool ApplyGoldWeight()
    {
        RE::TESObjectMISC* realGold = Forms::GetRealGold();
        RE::TESObjectMISC* fakeGold = Forms::GetFakeGold();

        if (!realGold || !fakeGold) {
            LOG_ERROR("ApplyGoldWeight: missing gold forms.");
            return false;
        }

        const Settings::Data& s = Settings::Get();

        realGold->weight = s.goldHasWeight ? s.goldWeight : 0.0f;
        fakeGold->weight = 0.0f;

        if (s.goldHasWeight) {
            LOG_TRACE("ApplyGoldWeight: real={} fake={}", realGold->weight, fakeGold->weight);
        }

        return true;
    }

    bool SyncFakeGoldNameToRealGold()
    {
        RE::TESObjectMISC* realGold = Forms::GetRealGold();
        RE::TESObjectMISC* fakeGold = Forms::GetFakeGold();
        if (!realGold || !fakeGold) { LOG_ERROR("SyncFakeGoldNameToRealGold: missing forms."); return false; }
        if (realGold->fullName.empty()) { LOG_WARN("SyncFakeGoldNameToRealGold: real gold has empty name."); return false; }
        fakeGold->fullName = realGold->fullName;
        LOG_TRACE("SyncFakeGoldNameToRealGold: synced name to '{}'.", fakeGold->fullName.c_str());
        return true;
    }

    bool DropRealGold(std::int32_t a_amount)
    {
        RE::PlayerCharacter* player = nullptr;
        RE::TESObjectMISC* realGold = nullptr;
        if (!GetPlayerAndRealGold(player, realGold)) return false;
        if (a_amount <= 0) return false;
        const auto available = player->GetItemCount(realGold);
        if (available < a_amount) { LOG_ERROR("DropRealGold: have {} need {}.", available, a_amount); return false; }
        for (std::int32_t i = 0; i < a_amount; ++i) player->DropObject(realGold, nullptr, 1);
        return true;
    }

    bool SpawnConfiguredGoldDrop(std::int32_t a_amount)
    {
        return SpawnConfiguredGoldDrop_NoInventoryRemoval(a_amount);
    }

    bool HandleFakeGoldDrop(std::int32_t a_amount)
    {
        return HandleFakeGoldDropImpl(a_amount, false, {}, {});
    }

    bool HandleFakeGoldDropAtLocation(std::int32_t a_amount, const RE::NiPoint3& a_pos, const RE::NiPoint3& a_rot)
    {
        return HandleFakeGoldDropImpl(a_amount, true, a_pos, a_rot);
    }

    bool HandleFakeGoldPickup(
        RE::TESObjectREFR* a_ref,
        RE::FormID         a_baseObj,
        RE::Actor* a_receiver)
    {
        RE::TESObjectMISC* realGold = Forms::GetRealGold();

        if (!a_receiver || !realGold) {
            LOG_ERROR("HandleFakeGoldPickup: missing receiver or real gold.");
            return false;
        }

        std::int32_t amount = 0;

        if (a_ref) {
            const auto extraCount = static_cast<std::int32_t>(a_ref->extraList.GetCount());
            amount = (extraCount > 0) ? extraCount : GetConfiguredValueForForm(a_baseObj);
        }
        else {
            amount = GetConfiguredValueForForm(a_baseObj);
        }

        if (amount <= 0) {
            LOG_WARN("HandleFakeGoldPickup: amount=0 for {:08X}.", a_baseObj);
            return false;
        }

        LOG_TRACE("HandleFakeGoldPickup: +{} real gold for actor {:08X}.", amount, a_receiver->GetFormID());

        a_receiver->AddObjectToContainer(realGold, nullptr, amount, nullptr);

        RE::PlayerCharacter* player = RE::PlayerCharacter::GetSingleton();

        if (a_receiver == player) {
            const Settings::Data& s = Settings::Get();

            if (s.pickupSound)
                RE::PlaySound("ITMGoldUpSD");

            if (s.pickupNotification)
                RE::DebugNotification(std::format("Gold ({}) Added", amount).c_str());

            SyncFakeGoldToRealGold();
        }

        return true;
    }

    bool HandleFakeGoldHit(RE::TESObjectREFR* a_ref, RE::TESObjectREFR* a_aggressor)
    {
        if (!a_ref) return false;

        RE::TESForm* baseObj = a_ref->GetBaseObject();
        if (!baseObj) return false;

        const RE::FormID      baseFormID = baseObj->GetFormID();
        const Settings::Data& s = Settings::Get();

        if (!s.explosionEnabled) {
            LOG_TRACE("HandleFakeGoldHit: explosionEnabled=false.");
            return false;
        }

        if (!GetCanExplodeForForm(baseFormID)) {
            LOG_TRACE("HandleFakeGoldHit: per-form explosion off for {:08X}.", baseFormID);
            return false;
        }

        if (s.playerOnlyExplode) {
            RE::PlayerCharacter* player = RE::PlayerCharacter::GetSingleton();
            if (!player || a_aggressor != player) {
                LOG_TRACE("HandleFakeGoldHit: playerOnlyExplode=true, aggressor is not player.");
                return false;
            }
        }

        const auto         extraCount = static_cast<std::int32_t>(a_ref->extraList.GetCount());
        const std::int32_t amount = (extraCount > 0) ? extraCount : GetConfiguredValueForForm(baseFormID);
        if (amount <= 0) { LOG_WARN("HandleFakeGoldHit: amount=0 for {:08X}.", baseFormID); return false; }

        LOG_TRACE("HandleFakeGoldHit: exploding {:08X}, scattering {} coins (physics={}).",
            a_ref->GetFormID(), amount, s.explosionPhysics);

        RE::PlayerCharacter* player = RE::PlayerCharacter::GetSingleton();
        RE::TESObjectMISC* realGold = Forms::GetRealGold();
        if (!player || !realGold) return false;

        const RE::NiPoint3 origin = a_ref->GetPosition();
        const RE::NiPoint3 rot = a_ref->GetAngle();

        bool ok = false;

        if (s.explosionPhysics) {
            ok = SpawnPhysicsBurst(player, amount - 1, origin, rot);
            if (!ok) {
                LOG_ERROR("HandleFakeGoldHit: physics burst failed.");
                SyncFakeGoldToRealGold();
                return false;
            }
        }
        else {
            ok = SpawnRealGoldWorldCountAtLocation(player, amount - 1, origin, rot);
            if (!ok) {
                player->AddObjectToContainer(realGold, nullptr, amount, nullptr);
                LOG_ERROR("HandleFakeGoldHit: scatter failed, gold returned.");
                SyncFakeGoldToRealGold();
                return false;
            }
        }

        if (s.explosionHasFX) {
            RE::BGSExplosion* explosion = Forms::GetDustExplosion();
            if (explosion)
                a_ref->PlaceObjectAtMe(explosion, false);
            else
                LOG_WARN("HandleFakeGoldHit: explosionHasFX=true but explosion form not found.");
        }

        a_ref->Disable();
        a_ref->SetDelete(true);
        SyncFakeGoldToRealGold();
        return true;
    }
}