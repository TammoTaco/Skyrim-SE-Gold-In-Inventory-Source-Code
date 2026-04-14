#include "Gold.h"

#include "Forms.h"
#include "Hooks.h"
#include "Settings.h"
#include "util/LogUtil.h"

namespace DLLMAIN::GoldInInventory::Gold
{
    namespace
    {
        struct SpawnEntry
        {
            RE::TESBoundObject* form{ nullptr };
            std::int32_t value{ 0 };
            const char* name{ "" };
            bool enabled{ false };
        };

        bool g_handlingFakeGoldDrop = false;

        class ScopedFakeGoldDropGuard
        {
        public:
            explicit ScopedFakeGoldDropGuard(bool& a_flag) :
                _flag(a_flag),
                _entered(!a_flag)
            {
                if (_entered) {
                    _flag = true;
                }
            }

            ~ScopedFakeGoldDropGuard()
            {
                if (_entered) {
                    _flag = false;
                }
            }

            [[nodiscard]] bool Entered() const
            {
                return _entered;
            }

        private:
            bool& _flag;
            bool  _entered;
        };

        RE::PlayerCharacter* GetPlayer()
        {
            return RE::PlayerCharacter::GetSingleton();
        }

        bool GetPlayerAndRealGold(RE::PlayerCharacter*& a_player, RE::TESObjectMISC*& a_realGold)
        {
            a_player = GetPlayer();
            a_realGold = Forms::GetRealGold();

            if (!a_player || !a_realGold) {
                LOG_ERROR("Missing player or real gold form.");
                return false;
            }

            return true;
        }

        bool GetPlayerAndFakeGold(RE::PlayerCharacter*& a_player, RE::TESObjectMISC*& a_fakeGold)
        {
            a_player = GetPlayer();
            a_fakeGold = Forms::GetFakeGold();

            if (!a_player || !a_fakeGold) {
                LOG_ERROR("Missing player or fake gold form.");
                return false;
            }

            return true;
        }

        bool GetAllForms(RE::PlayerCharacter*& a_player, RE::TESObjectMISC*& a_realGold, RE::TESObjectMISC*& a_fakeGold)
        {
            a_player = GetPlayer();
            a_realGold = Forms::GetRealGold();
            a_fakeGold = Forms::GetFakeGold();

            if (!a_player || !a_realGold || !a_fakeGold) {
                LOG_ERROR("Missing player or gold forms.");
                return false;
            }

            return true;
        }

        bool IsPileObject(const char* a_name)
        {
            if (!a_name) {
                return false;
            }

            const std::string_view name(a_name);
            return name == "FakeGoldPileSmall" || name == "FakeGoldPileBig";
        }

        void SetSpawnedRefOwnerToPlayer(RE::TESObjectREFR* a_ref)
        {
            if (!a_ref) {
                return;
            }

            RE::PlayerCharacter* player = RE::PlayerCharacter::GetSingleton();
            if (!player) {
                return;
            }

            if (a_ref->extraList.HasType(RE::ExtraDataType::kOwnership)) {
                a_ref->extraList.RemoveByType(RE::ExtraDataType::kOwnership);
            }

            if (auto* playerBase = player->GetActorBase()) {
                a_ref->extraList.SetOwner(playerBase);
                LOG_TRACE("Set spawned replacement ref owner to player.");
            }
            else {
                LOG_WARN("Could not set spawned replacement ref owner: player base missing.");
            }
        }

        float GetModelLift(const char* a_name)
        {
            if (!a_name) {
                return 50.0f;
            }

            const std::string_view name(a_name);

            if (name == "RealGold") {
                return 50.0f;
            }
            if (name == "FakeGoldPouchSmall") {
                return 50.0f;
            }
            if (name == "FakeGoldPouchMedium") {
                return 50.0f;
            }
            if (name == "FakeGoldPouchLarge") {
                return 50.0f;
            }
            if (name == "FakeGoldPileSmall") {
                return 0.0f;
            }
            if (name == "FakeGoldPileBig") {
                return 0.0f;
            }

            return 50.0f;
        }

        RE::NiPoint3 GetScatterOffset(std::int32_t a_index)
        {
            RE::NiPoint3 offset{ 0.0f, 0.0f, 0.0f };

            constexpr float baseRadius = 28.0f;
            constexpr float radiusStep = 16.0f;

            std::int32_t remaining = a_index;
            std::int32_t ring = 0;
            std::int32_t ringSize = 6;

            while (remaining >= ringSize) {
                remaining -= ringSize;
                ++ring;
                ringSize = 6 + (ring * 4);
            }

            const std::int32_t indexInRing = remaining;
            const float angleStep = 6.2831853f / static_cast<float>(ringSize);
            const float angle = static_cast<float>(indexInRing) * angleStep;
            const float ringOffset = (ring % 2 == 0) ? 0.0f : (angleStep * 0.5f);
            const float finalAngle = angle + ringOffset;
            const float radius = baseRadius + (radiusStep * static_cast<float>(ring));

            offset.x = std::cos(finalAngle) * radius;
            offset.y = std::sin(finalAngle) * radius;
            return offset;
        }

        RE::NiPoint3 GetGroundedSpawnPosition(
            const RE::NiPoint3& a_basePos,
            std::int32_t a_index,
            const char* a_name)
        {
            RE::NiPoint3 pos = a_basePos;
            const RE::NiPoint3 offset = GetScatterOffset(a_index);

            pos.x += offset.x;
            pos.y += offset.y;
            pos.z = a_basePos.z + GetModelLift(a_name);

            if (a_index == 0) {
                pos.z += 1.5f;
            }

            return pos;
        }

        RE::NiPoint3 GetAnchoredSpawnPosition(
            const RE::NiPoint3& a_anchorPos,
            std::int32_t a_index,
            const char* a_name)
        {
            RE::NiPoint3 pos = a_anchorPos;
            const RE::NiPoint3 offset = GetScatterOffset(a_index);

            pos.x += offset.x;
            pos.y += offset.y;
            pos.z = a_anchorPos.z + GetModelLift(a_name);

            if (a_index == 0 && !IsPileObject(a_name)) {
                pos.z += 1.5f;
            }

            return pos;
        }

        RE::NiPoint3 GetAnchoredSpawnRotation(const RE::NiPoint3& a_anchorRot, const char* a_name)
        {
            RE::NiPoint3 rot = a_anchorRot;

            rot.x = 0.0f;
            rot.y = 0.0f;

            return rot;
        }

        bool SpawnWorldObjectCount(
            RE::PlayerCharacter* a_player,
            RE::TESBoundObject* a_form,
            std::int32_t a_count,
            const char* a_name)
        {
            if (!a_player || !a_form) {
                LOG_ERROR("SpawnWorldObjectCount failed for {}.", a_name ? a_name : "<unknown>");
                return false;
            }

            if (a_count <= 0) {
                return true;
            }

            const RE::NiPoint3 basePos = a_player->GetPosition();

            for (std::int32_t i = 0; i < a_count; ++i) {
                RE::NiPointer<RE::TESObjectREFR> placed = a_player->PlaceObjectAtMe(a_form, false);
                if (!placed) {
                    LOG_ERROR("Failed to spawn {} at index {}.", a_name ? a_name : "<unknown>", i);
                    return false;
                }

                RE::TESObjectREFR* ref = placed.get();
                if (!ref) {
                    continue;
                }

                SetSpawnedRefOwnerToPlayer(ref);

                const RE::NiPoint3 pos = GetGroundedSpawnPosition(basePos, i, a_name);
                ref->SetPosition(pos);

                RE::NiPoint3 angleRot = ref->GetAngle();
                angleRot.x = 0.0f;
                angleRot.y = 0.0f;
                ref->SetAngle(angleRot);
            }

            return true;
        }

        bool SpawnWorldObjectCountAtLocation(
            RE::PlayerCharacter* a_player,
            RE::TESBoundObject* a_form,
            std::int32_t a_count,
            const char* a_name,
            const RE::NiPoint3& a_anchorPos,
            const RE::NiPoint3& a_anchorRot)
        {
            if (!a_player || !a_form) {
                LOG_ERROR("SpawnWorldObjectCountAtLocation failed for {}.", a_name ? a_name : "<unknown>");
                return false;
            }

            if (a_count <= 0) {
                return true;
            }

            for (std::int32_t i = 0; i < a_count; ++i) {
                RE::NiPointer<RE::TESObjectREFR> placed = a_player->PlaceObjectAtMe(a_form, false);
                if (!placed) {
                    LOG_ERROR("Failed to spawn {} at index {}.", a_name ? a_name : "<unknown>", i);
                    return false;
                }

                RE::TESObjectREFR* ref = placed.get();
                if (!ref) {
                    continue;
                }

                SetSpawnedRefOwnerToPlayer(ref);

                const RE::NiPoint3 pos = GetAnchoredSpawnPosition(a_anchorPos, i, a_name);
                const RE::NiPoint3 rot = GetAnchoredSpawnRotation(a_anchorRot, a_name);

                ref->SetPosition(pos);
                ref->SetAngle(rot);
            }

            return true;
        }

        bool SpawnWorldObjectCount(RE::PlayerCharacter* a_player, const SpawnEntry& a_entry, std::int32_t a_count)
        {
            return SpawnWorldObjectCount(a_player, a_entry.form, a_count, a_entry.name);
        }

        bool SpawnWorldObjectCountAtLocation(
            RE::PlayerCharacter* a_player,
            const SpawnEntry& a_entry,
            std::int32_t a_count,
            const RE::NiPoint3& a_anchorPos,
            const RE::NiPoint3& a_anchorRot)
        {
            return SpawnWorldObjectCountAtLocation(a_player, a_entry.form, a_count, a_entry.name, a_anchorPos, a_anchorRot);
        }

        bool SpawnRealGoldWorldCount(RE::PlayerCharacter* a_player, std::int32_t a_count)
        {
            RE::TESObjectMISC* realGold = Forms::GetRealGold();
            if (!a_player || !realGold) {
                LOG_ERROR("SpawnRealGoldWorldCount failed: missing player or real gold form.");
                return false;
            }

            return SpawnWorldObjectCount(a_player, realGold, a_count, "RealGold");
        }

        bool SpawnRealGoldWorldCountAtLocation(
            RE::PlayerCharacter* a_player,
            std::int32_t a_count,
            const RE::NiPoint3& a_anchorPos,
            const RE::NiPoint3& a_anchorRot)
        {
            RE::TESObjectMISC* realGold = Forms::GetRealGold();
            if (!a_player || !realGold) {
                LOG_ERROR("SpawnRealGoldWorldCountAtLocation failed: missing player or real gold form.");
                return false;
            }

            return SpawnWorldObjectCountAtLocation(a_player, realGold, a_count, "RealGold", a_anchorPos, a_anchorRot);
        }

        std::vector<SpawnEntry> BuildSpawnTable()
        {
            const Settings::Data& settings = Settings::Get();

            std::vector<SpawnEntry> result{
                { Forms::GetFakeGoldPileBig(),     settings.goldPileBigValue,     "FakeGoldPileBig",     settings.enableFakeGoldPileBig },
                { Forms::GetFakeGoldPileSmall(),   settings.goldPileSmallValue,   "FakeGoldPileSmall",   settings.enableFakeGoldPileSmall },
                { Forms::GetFakeGoldPouchLarge(),  settings.goldPouchLargeValue,  "FakeGoldPouchLarge",  settings.enableFakeGoldPouchLarge },
                { Forms::GetFakeGoldPouchMedium(), settings.goldPouchMediumValue, "FakeGoldPouchMedium", settings.enableFakeGoldPouchMedium },
                { Forms::GetFakeGoldPouchSmall(),  settings.goldPouchSmallValue,  "FakeGoldPouchSmall",  settings.enableFakeGoldPouchSmall }
            };

            result.erase(
                std::remove_if(
                    result.begin(),
                    result.end(),
                    [](const SpawnEntry& a_entry) {
                        return !a_entry.enabled || !a_entry.form || a_entry.value <= 0;
                    }),
                result.end());

            std::sort(
                result.begin(),
                result.end(),
                [](const SpawnEntry& a_lhs, const SpawnEntry& a_rhs) {
                    return a_lhs.value > a_rhs.value;
                });

            return result;
        }

        bool SpawnConfiguredGoldDrop_NoInventoryRemoval(std::int32_t a_amount)
        {
            RE::PlayerCharacter* player = GetPlayer();
            if (!player || a_amount <= 0) {
                LOG_ERROR("SpawnConfiguredGoldDrop_NoInventoryRemoval failed. amount={}", a_amount);
                return false;
            }

            const std::vector<SpawnEntry> spawnTable = BuildSpawnTable();
            if (spawnTable.empty()) {
                LOG_ERROR("SpawnConfiguredGoldDrop_NoInventoryRemoval called with no enabled fake gold drop types.");
                return false;
            }

            std::int32_t remaining = a_amount;

            for (const SpawnEntry& entry : spawnTable) {
                const std::int32_t count = remaining / entry.value;
                if (count <= 0) {
                    continue;
                }

                if (!SpawnWorldObjectCount(player, entry, count)) {
                    return false;
                }

                remaining -= count * entry.value;
            }

            if (remaining > 0) {
                if (!SpawnRealGoldWorldCount(player, remaining)) {
                    LOG_ERROR("Failed to spawn real gold remainder={}.", remaining);
                    return false;
                }
            }

            return true;
        }

        bool SpawnConfiguredGoldDrop_NoInventoryRemovalAtLocation(
            std::int32_t a_amount,
            const RE::NiPoint3& a_anchorPos,
            const RE::NiPoint3& a_anchorRot)
        {
            RE::PlayerCharacter* player = GetPlayer();
            if (!player || a_amount <= 0) {
                LOG_ERROR("SpawnConfiguredGoldDrop_NoInventoryRemovalAtLocation failed. amount={}", a_amount);
                return false;
            }

            const std::vector<SpawnEntry> spawnTable = BuildSpawnTable();
            if (spawnTable.empty()) {
                LOG_ERROR("SpawnConfiguredGoldDrop_NoInventoryRemovalAtLocation called with no enabled fake gold drop types.");
                return false;
            }

            std::int32_t remaining = a_amount;

            for (const SpawnEntry& entry : spawnTable) {
                const std::int32_t count = remaining / entry.value;
                if (count <= 0) {
                    continue;
                }

                if (!SpawnWorldObjectCountAtLocation(player, entry, count, a_anchorPos, a_anchorRot)) {
                    return false;
                }

                remaining -= count * entry.value;
            }

            if (remaining > 0) {
                if (!SpawnRealGoldWorldCountAtLocation(player, remaining, a_anchorPos, a_anchorRot)) {
                    LOG_ERROR("Failed to spawn real gold remainder at anchor={}.", remaining);
                    return false;
                }
            }

            return true;
        }

        bool SpawnCoinDrop_NoInventoryRemoval(std::int32_t a_amount)
        {
            RE::PlayerCharacter* player = GetPlayer();
            if (!player || a_amount <= 0) {
                LOG_ERROR("SpawnCoinDrop_NoInventoryRemoval failed. amount={}", a_amount);
                return false;
            }

            return SpawnRealGoldWorldCount(player, a_amount);
        }

        bool SpawnCoinDrop_NoInventoryRemovalAtLocation(
            std::int32_t a_amount,
            const RE::NiPoint3& a_anchorPos,
            const RE::NiPoint3& a_anchorRot)
        {
            RE::PlayerCharacter* player = GetPlayer();
            if (!player || a_amount <= 0) {
                LOG_ERROR("SpawnCoinDrop_NoInventoryRemovalAtLocation failed. amount={}", a_amount);
                return false;
            }

            return SpawnRealGoldWorldCountAtLocation(player, a_amount, a_anchorPos, a_anchorRot);
        }

        bool HandleFakeGoldDropImpl(
            std::int32_t a_amount,
            bool a_useAnchor,
            const RE::NiPoint3& a_anchorPos,
            const RE::NiPoint3& a_anchorRot)
        {
            ScopedFakeGoldDropGuard dropGuard(g_handlingFakeGoldDrop);
            if (!dropGuard.Entered()) {
                LOG_WARN("HandleFakeGoldDropImpl ignored due to re-entry.");
                return false;
            }

            RE::PlayerCharacter* player = nullptr;
            RE::TESObjectMISC* realGold = nullptr;
            if (!GetPlayerAndRealGold(player, realGold)) {
                return false;
            }

            const auto available = player->GetItemCount(realGold);
            a_amount = std::clamp(a_amount, 0, available);

            if (a_amount <= 0) {
                LOG_WARN("HandleFakeGoldDropImpl ignored invalid amount={}", a_amount);
                return false;
            }

            const Settings::Data& settings = Settings::Get();
            const auto coinThreshold = settings.goldPouchSmallValue;

            LOG_WARN(
                "HandleFakeGoldDropImpl: amount={} available={} threshold={} useAnchor={}",
                a_amount,
                available,
                coinThreshold,
                a_useAnchor);

            player->RemoveItem(realGold, a_amount, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);

            bool ok = false;

            if (a_amount < coinThreshold) {
                ok = a_useAnchor ?
                    SpawnCoinDrop_NoInventoryRemovalAtLocation(a_amount, a_anchorPos, a_anchorRot) :
                    SpawnCoinDrop_NoInventoryRemoval(a_amount);
            }
            else {
                ok = a_useAnchor ?
                    SpawnConfiguredGoldDrop_NoInventoryRemovalAtLocation(a_amount, a_anchorPos, a_anchorRot) :
                    SpawnConfiguredGoldDrop_NoInventoryRemoval(a_amount);
            }

            if (!ok) {
                player->AddObjectToContainer(realGold, nullptr, a_amount, nullptr);
                SyncFakeGoldToRealGold();
                return false;
            }

            SyncFakeGoldToRealGold();
            return true;
        }
    }

    std::int32_t GetRealGoldCount()
    {
        RE::PlayerCharacter* player = nullptr;
        RE::TESObjectMISC* realGold = nullptr;
        if (!GetPlayerAndRealGold(player, realGold)) {
            return 0;
        }

        return player->GetItemCount(realGold);
    }

    std::int32_t GetFakeGoldCount()
    {
        RE::PlayerCharacter* player = nullptr;
        RE::TESObjectMISC* fakeGold = nullptr;
        if (!GetPlayerAndFakeGold(player, fakeGold)) {
            return 0;
        }

        return player->GetItemCount(fakeGold);
    }

    bool SyncFakeGoldToRealGold()
    {
        RE::PlayerCharacter* player = nullptr;
        RE::TESObjectMISC* realGold = nullptr;
        RE::TESObjectMISC* fakeGold = nullptr;

        if (!GetAllForms(player, realGold, fakeGold)) {
            return false;
        }

        const auto realCount = player->GetItemCount(realGold);
        const auto fakeCount = player->GetItemCount(fakeGold);
        const Settings::Data& settings = Settings::Get();

        Hooks::FakeGoldSyncGuard syncGuard;

        if (!settings.showGoldInInventory) {
            if (fakeCount > 0) {
                player->RemoveItem(fakeGold, fakeCount, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
                LOG_INFO("ShowGoldInInventory disabled: removed {} FakeGold from player.", fakeCount);
            }
            return true;
        }

        if (fakeCount == realCount) {
            LOG_DEBUG("FakeGold already synced. real={} fake={}", realCount, fakeCount);
            return true;
        }

        if (fakeCount > 0) {
            player->RemoveItem(fakeGold, fakeCount, RE::ITEM_REMOVE_REASON::kRemove, nullptr, nullptr);
        }

        if (realCount > 0) {
            player->AddObjectToContainer(fakeGold, nullptr, realCount, nullptr);
        }

        LOG_TRACE("Exact FakeGold sync complete. real={} fake={}", realCount, player->GetItemCount(fakeGold));
        return true;
    }

    bool ApplyGoldWeight()
    {
        RE::TESObjectMISC* realGold = Forms::GetRealGold();
        if (!realGold) {
            LOG_ERROR("ApplyGoldWeight failed: real Gold001 not found.");
            return false;
        }

        const Settings::Data& settings = Settings::Get();

        if (settings.goldHasWeight) {
            realGold->weight = settings.goldWeight;
        }
        else {
            realGold->weight = 0.0f;
        }

        return true;
    }

    bool SyncFakeGoldNameToRealGold()
    {
        RE::TESObjectMISC* realGold = Forms::GetRealGold();
        RE::TESObjectMISC* fakeGold = Forms::GetFakeGold();

        if (!realGold || !fakeGold) {
            LOG_ERROR("SyncFakeGoldNameToRealGold failed: missing real or fake gold form.");
            return false;
        }

        if (realGold->fullName.empty()) {
            LOG_WARN("SyncFakeGoldNameToRealGold: real gold has empty name.");
            return false;
        }

        fakeGold->fullName = realGold->fullName;

        LOG_INFO("Synced FakeGold name to real gold: {}", fakeGold->fullName.c_str());
        return true;
    }

    bool DropRealGold(std::int32_t a_amount)
    {
        RE::PlayerCharacter* player = nullptr;
        RE::TESObjectMISC* realGold = nullptr;
        if (!GetPlayerAndRealGold(player, realGold)) {
            return false;
        }

        if (a_amount <= 0) {
            return false;
        }

        const auto available = player->GetItemCount(realGold);
        if (available < a_amount) {
            LOG_ERROR("DropRealGold failed: player only has {} real gold, tried to drop {}.", available, a_amount);
            return false;
        }

        for (std::int32_t i = 0; i < a_amount; ++i) {
            player->DropObject(realGold, nullptr, 1);
        }

        return true;
    }

    bool SpawnConfiguredGoldDrop(std::int32_t a_amount)
    {
        return SpawnConfiguredGoldDrop_NoInventoryRemoval(a_amount);
    }

    bool HandleFakeGoldDrop(std::int32_t a_amount)
    {
        return HandleFakeGoldDropImpl(
            a_amount,
            false,
            RE::NiPoint3{ 0.0f, 0.0f, 0.0f },
            RE::NiPoint3{ 0.0f, 0.0f, 0.0f });
    }

    bool HandleFakeGoldDropAtLocation(std::int32_t a_amount, const RE::NiPoint3& a_pos, const RE::NiPoint3& a_rot)
    {
        return HandleFakeGoldDropImpl(a_amount, true, a_pos, a_rot);
    }
}