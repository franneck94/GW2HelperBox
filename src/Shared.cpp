#include "Shared.h"

namespace Globals
{
    AddonAPI_t *APIDefs = nullptr;
    NexusLinkData_t *NexusLink = nullptr;
    RTAPI::RealTimeData *RTAPIData = nullptr;
    Mumble::Identity *MumbleIdentity = nullptr;

#ifdef PUBLIC_COMPILE
    /* not the ones of the private version, so both can be loaded at the same time */
    const char *KB_TOGGLE_GW2HB = "KB_TOGGLE_GW2HB_PUBLIC";
    const char *ADDON_NAME = "GW2HelperBoxPublic";
#else
    const char *KB_TOGGLE_GW2HB = "KB_TOGGLE_GW2HB";
    const char *ADDON_NAME = "GW2HB";
#endif

    std::filesystem::path AddonPath = {};
    std::filesystem::path SettingsPath = {};
    std::filesystem::path SquadNotesPath = {};

    std::vector<uint32_t> CurrentlyPressedKeys;
    PROCESS_INFORMATION ForgeProcessInfo = {};
    bool ForgeProcessActive = false;
    PROCESS_INFORMATION AutoClickerProcessInfo = {};
    bool AutoClickerProcessActive = false;
    PROCESS_INFORMATION GW2TPServerProcessInfo = {};
    bool GW2TPServerProcessActive = false;

    bool IsInCombat()
    {
        if (RTAPIData == nullptr || RTAPIData->GameBuild == 0)
            return false;

        return (static_cast<uint32_t>(RTAPIData->CharacterState) & static_cast<uint32_t>(RTAPI::ECharacterState::IsInCombat)) != 0;
    }
}
