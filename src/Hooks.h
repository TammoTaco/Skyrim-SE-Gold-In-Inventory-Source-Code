#pragma once

namespace DLLMAIN::GoldInInventory::Hooks
{
    class FakeGoldSyncGuard
    {
    public:
        FakeGoldSyncGuard();
        ~FakeGoldSyncGuard();

        FakeGoldSyncGuard(const FakeGoldSyncGuard&) = delete;
        FakeGoldSyncGuard& operator=(const FakeGoldSyncGuard&) = delete;
    };

    void BeginFakeGoldSync();
    void EndFakeGoldSync();
    bool IsIgnoringFakeGoldEvents();

    bool Install();

    bool RegisterHarvestSink();
}