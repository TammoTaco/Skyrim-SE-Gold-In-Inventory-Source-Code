#include "plugin.h"


#include "Runtime.h"

static void SKSEMessageHandler(SKSE::MessagingInterface::Message* message)
{
    if (!message) {
        return;
    }

    logger::info("Received SKSE message type {}", message->type);

    switch (message->type) {
    case SKSE::MessagingInterface::kDataLoaded:
    {
        logger::info("kDataLoaded received");
        break;
    }

    default:
        break;
    }
}

extern "C" DLLEXPORT bool SKSEAPI SKSEPlugin_Load(const SKSE::LoadInterface* a_skse)
{
    REL::Module::reset();

    SKSE::Init(a_skse);
    SKSE::AllocTrampoline(1 << 10);

    logger::info("{} v{} initializing...", Plugin::NAME, Plugin::VERSION.string());
    logger::info("  Skyrim\tv{}", a_skse->RuntimeVersion().string("."));
    logger::info("  SKSE\t\tv{}", REL::Version::unpack(a_skse->SKSEVersion()).string("."));

    auto* messaging = SKSE::GetMessagingInterface();
    if (!messaging) {
        logger::critical("Failed to get messaging interface!");
        return false;
    }

    if (!DLLMAIN::GoldInInventory::Runtime::Initialize()) {
        logger::critical("Failed to initialize GoldInInventory runtime.");
        return false;
    }

    if (!messaging->RegisterListener(SKSEMessageHandler)) {
        logger::critical("Failed to register message listener.");
        return false;
    }

    logger::info("Plugin load complete, waiting for kDataLoaded...");
    return true;
}
// https://www.youtube.com/watch?v=3mjTdTsT9oY