#include <cmath>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#include <DirectXMath.h>
#include <Windows.h>

#include "imgui.h"
#include "httpclient/httpclient.h"
#include "mumble/Mumble.h"
#include "nexus/Nexus.h"
#include "rtapi/RTAPI.hpp"

#include "FileDialog.h"
#include "GW2HB_Hover_data.h"
#include "GW2HB_Normal_data.h"
#include "KeyboardCapture.h"
#include "Render.h"
#include "RenderUI.h"
#include "Settings.h"
#include "Shared.h"
#include "SquadNotes.h"
#include "SquadNotesSync.h"
#include "Version.h"
#include "WingmanDeck.h"

namespace dx = DirectX;

void AddonLoad(AddonAPI_t *aApi);
void AddonUnload();
void AddonRender();
void AddonOptions();
void OnRTAPIGroupMemberJoined(void *aEventArgs);
void OnRTAPIGroupMemberLeft(void *aEventArgs);
void OnRTAPIGroupMemberUpdated(void *aEventArgs);

HMODULE hSelf;
AddonDefinition_t AddonDef{};
Render render{Settings::ShowWindow};
bool RTAPIGroupEventSubscribed = false;

void SubscribeRTAPIGroupEvent()
{
    if (!RTAPIGroupEventSubscribed && Globals::APIDefs != nullptr)
    {
        Globals::APIDefs->Events_Subscribe(EV_RTAPI_GROUP_MEMBER_JOINED, static_cast<EVENT_CONSUME>(OnRTAPIGroupMemberJoined));
        Globals::APIDefs->Events_Subscribe(EV_RTAPI_GROUP_MEMBER_LEFT, static_cast<EVENT_CONSUME>(OnRTAPIGroupMemberLeft));
        Globals::APIDefs->Events_Subscribe(EV_RTAPI_GROUP_MEMBER_UPDATED, static_cast<EVENT_CONSUME>(OnRTAPIGroupMemberUpdated));
        RTAPIGroupEventSubscribed = true;
        Globals::APIDefs->Log(LOGL_DEBUG, Globals::ADDON_NAME, "Subscribed to RTAPI group member events.");
    }
}

void UnsubscribeRTAPIGroupEvent()
{
    if (RTAPIGroupEventSubscribed && Globals::APIDefs != nullptr)
    {
        Globals::APIDefs->Events_Unsubscribe(EV_RTAPI_GROUP_MEMBER_JOINED, static_cast<EVENT_CONSUME>(OnRTAPIGroupMemberJoined));
        Globals::APIDefs->Events_Unsubscribe(EV_RTAPI_GROUP_MEMBER_LEFT, static_cast<EVENT_CONSUME>(OnRTAPIGroupMemberLeft));
        Globals::APIDefs->Events_Unsubscribe(EV_RTAPI_GROUP_MEMBER_UPDATED, static_cast<EVENT_CONSUME>(OnRTAPIGroupMemberUpdated));
        RTAPIGroupEventSubscribed = false;
    }
}

void ToggleShowWindowGW2HB(const char *, const bool is_release)
{
    if (!is_release)
        Settings::ToggleShowWindow(Globals::SettingsPath);
}

void RegisterQuickAccessShortcut()
{
    Globals::APIDefs->Log(LOGL_DEBUG, Globals::ADDON_NAME, "Registering GW2HB quick access shortcut");
    Globals::APIDefs->QuickAccess_Add("SHORTCUT_GW2HB", "TEX_GW2HB_NORMAL", "TEX_GW2HB_HOVER", Globals::KB_TOGGLE_GW2HB, "Toggle GW2 HelperBox++ Window");
}

void DeregisterQuickAccessShortcut()
{
    Globals::APIDefs->Log(LOGL_DEBUG, Globals::ADDON_NAME, "Deregistering GW2HB quick access shortcut");
    Globals::APIDefs->QuickAccess_Remove("SHORTCUT_GW2HB");
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
        hSelf = hModule;
        break;
    case DLL_PROCESS_DETACH:
        break;
    case DLL_THREAD_ATTACH:
        break;
    case DLL_THREAD_DETACH:
        break;
    }
    return TRUE;
}

extern "C" __declspec(dllexport) AddonDefinition_t *GetAddonDef()
{
    AddonDef.Signature = -1245534;
    AddonDef.APIVersion = NEXUS_API_VERSION;
    AddonDef.Name = "GW2HB";
    AddonDef.Version.Major = MAJOR;
    AddonDef.Version.Minor = MINOR;
    AddonDef.Version.Build = BUILD;
    AddonDef.Version.Revision = REVISION;
    AddonDef.Author = "Franneck.1274";
    AddonDef.Description = "GW2 HelperBox++ - Guild Wars 2 information tools.";
    AddonDef.Load = AddonLoad;
    AddonDef.Unload = AddonUnload;
    AddonDef.Flags = AF_None;
    AddonDef.Provider = UP_GitHub;
    AddonDef.UpdateLink = "https://github.com/franneck94/GW2HelperBox/releases/latest";

    return &AddonDef;
}

void OnRTAPILoadedEvent(void *aEventArgs)
{
    const auto *signature = static_cast<const int *>(aEventArgs);
    if (!signature || *signature != RTAPI_SIG)
        return;

    Globals::RTAPIData = (RTAPI::RealTimeData *)Globals::APIDefs->DataLink_Get(DL_RTAPI);
    SubscribeRTAPIGroupEvent();
    Globals::APIDefs->Log(LOGL_INFO, Globals::ADDON_NAME, "RTAPI loaded after GW2HB; group member join events should now be delivered.");
}
void OnRTAPIUnloadedEvent(void *aEventArgs)
{
    const auto *signature = static_cast<const int *>(aEventArgs);
    if (!signature || *signature != RTAPI_SIG)
        return;

    UnsubscribeRTAPIGroupEvent();
    Globals::RTAPIData = nullptr;
}

namespace
{
    SquadMember ToSquadMember(const RTAPI::GroupMember *member)
    {
        const auto read_name = [](const char *name, size_t capacity)
        {
            return std::string(name, strnlen_s(name, capacity));
        };

        return SquadMember{
            read_name(member->AccountName, sizeof(member->AccountName)),
            read_name(member->CharacterName, sizeof(member->CharacterName)),
            static_cast<int>(member->Subgroup),
            member->IsSelf != 0,
            member->IsCommander != 0,
            member->IsLieutenant != 0,
            member->IsInInstance != 0,
        };
    }

    const char *CurrentGroupLabel()
    {
        if (Globals::RTAPIData == nullptr)
            return "group";

        switch (Globals::RTAPIData->GroupType)
        {
        case RTAPI::EGroupType::Party:
            return "party";
        case RTAPI::EGroupType::RaidSquad:
        case RTAPI::EGroupType::Squad:
            return "squad";
        default:
            return "group";
        }
    }
}

void OnRTAPIGroupMemberJoined(void *aEventArgs)
{
    if (aEventArgs == nullptr || Globals::APIDefs == nullptr)
        return;

    const auto member = ToSquadMember(static_cast<RTAPI::GroupMember *>(aEventArgs));
    SquadNotes::MemberJoined(member);

    std::string message = std::string("Joined ") + CurrentGroupLabel() + ": " +
                          (member.account_name.empty() ? "<unknown>" : member.account_name);
    if (!member.character_name.empty())
        message += " (" + member.character_name + ")";
    Globals::APIDefs->Log(LOGL_INFO, Globals::ADDON_NAME, message.c_str());
}

void OnRTAPIGroupMemberLeft(void *aEventArgs)
{
    if (aEventArgs == nullptr || Globals::APIDefs == nullptr)
        return;

    const auto member = ToSquadMember(static_cast<RTAPI::GroupMember *>(aEventArgs));
    SquadNotes::MemberLeft(member.account_name);
}

void OnRTAPIGroupMemberUpdated(void *aEventArgs)
{
    if (aEventArgs == nullptr || Globals::APIDefs == nullptr)
        return;

    SquadNotes::MemberUpdated(ToSquadMember(static_cast<RTAPI::GroupMember *>(aEventArgs)));
}

void AddonLoad(AddonAPI_t *aApi)
{
    Globals::APIDefs = aApi;
    ImGui::SetCurrentContext((ImGuiContext *)Globals::APIDefs->ImguiContext);
    ImGui::SetAllocatorFunctions((void *(*)(size_t, void *))Globals::APIDefs->ImguiMalloc, (void (*)(void *, void *))Globals::APIDefs->ImguiFree); // on imgui 1.80+

    Globals::NexusLink = (NexusLinkData_t *)Globals::APIDefs->DataLink_Get("DL_NEXUS_LINK");
    Globals::MumbleIdentity = (Mumble::Identity *)Globals::APIDefs->DataLink_Get(DL_MUMBLE_LINK_IDENTITY);
    Globals::RTAPIData = (RTAPI::RealTimeData *)Globals::APIDefs->DataLink_Get(DL_RTAPI);
    if (Globals::RTAPIData != nullptr)
        Globals::APIDefs->Log(LOGL_INFO, Globals::ADDON_NAME, "RTAPI already loaded at GW2HB startup; group member join events will be received.");
    else
        Globals::APIDefs->Log(LOGL_INFO, Globals::ADDON_NAME, "RTAPI not loaded yet at GW2HB startup; group member join events arrive only if RTAPI is (re)loaded after GW2HB.");
    Globals::APIDefs->Events_Subscribe("EV_ADDON_LOADED", OnRTAPILoadedEvent);
    Globals::APIDefs->Events_Subscribe("EV_ADDON_UNLOADED", OnRTAPIUnloadedEvent);
    SubscribeRTAPIGroupEvent();
    Globals::APIDefs->GUI_Register(RT_Render, AddonRender);
    Globals::APIDefs->GUI_Register(RT_OptionsRender, AddonOptions);
    Globals::AddonPath = Globals::APIDefs->Paths_GetAddonDirectory(Globals::ADDON_NAME);
    Globals::SettingsPath = Globals::APIDefs->Paths_GetAddonDirectory("GW2HB/settings.json");
    Globals::SquadNotesPath = Globals::APIDefs->Paths_GetAddonDirectory("GW2HB/squad_notes.json");
    std::filesystem::create_directory(Globals::AddonPath);
    Settings::Load(Globals::SettingsPath);
#ifndef PUBLIC_COMPILE
    SquadNotes::Load(Globals::SquadNotesPath);
#endif
    render.initialize_memory_reader();
#ifndef PUBLIC_COMPILE
    /* friend notes should be known before the first squad member is announced */
    SquadNotesSync::Configure(Settings::SquadNotesSyncFolder, Settings::SquadNotesName, Settings::SquadNotesId);
#endif
    Settings::ShowWindow = false;

    // Initialize KeyboardCapture
    KeyboardCapture::GetInstance().Initialize(
        Globals::APIDefs->WndProc_Register,
        Globals::APIDefs->WndProc_Deregister);

    Globals::APIDefs->Textures_LoadFromMemory("TEX_GW2HB_NORMAL",
                                            (void *)GW2HB_NORMAL,
                                            GW2HB_NORMAL_size,
                                            nullptr);
    Globals::APIDefs->Textures_LoadFromMemory("TEX_GW2HB_HOVER",
                                            (void *)GW2HB_HOVER,
                                            GW2HB_HOVER_size,
                                            nullptr);
    Globals::APIDefs->InputBinds_RegisterWithString(Globals::KB_TOGGLE_GW2HB, ToggleShowWindowGW2HB, "(null)");
    RegisterQuickAccessShortcut();
}

void AddonUnload()
{
    Globals::APIDefs->GUI_Deregister(AddonOptions);
    Globals::APIDefs->GUI_Deregister(AddonRender);
    render.shutdown_memory_reader();

    FileDialog::Shutdown();
    SquadNotesSync::Shutdown();
    WingmanDeck::Shutdown();
    RenderUI::shutdown_download_threads();
    render.data.shutdown();
    HTTPClient::Shutdown();

    UnsubscribeRTAPIGroupEvent();
    Globals::APIDefs->Events_Unsubscribe("EV_ADDON_LOADED", OnRTAPILoadedEvent);
    Globals::APIDefs->Events_Unsubscribe("EV_ADDON_UNLOADED", OnRTAPIUnloadedEvent);

    Globals::NexusLink = nullptr;
    Globals::RTAPIData = nullptr;
    Globals::MumbleIdentity = nullptr;

    KeyboardCapture::GetInstance().Shutdown();

    if (Globals::ForgeProcessActive && Globals::ForgeProcessInfo.hProcess)
    {
        TerminateProcess(Globals::ForgeProcessInfo.hProcess, 0);
        CloseHandle(Globals::ForgeProcessInfo.hProcess);
        CloseHandle(Globals::ForgeProcessInfo.hThread);
        Globals::ForgeProcessActive = false;
        Globals::ForgeProcessInfo = {};
    }

    if (Globals::AutoClickerProcessActive && Globals::AutoClickerProcessInfo.hProcess)
    {
        TerminateProcess(Globals::AutoClickerProcessInfo.hProcess, 0);
        CloseHandle(Globals::AutoClickerProcessInfo.hProcess);
        CloseHandle(Globals::AutoClickerProcessInfo.hThread);
        Globals::AutoClickerProcessActive = false;
        Globals::AutoClickerProcessInfo = {};
    }

    if (Globals::GW2TPServerProcessActive && Globals::GW2TPServerProcessInfo.hProcess)
    {
        TerminateProcess(Globals::GW2TPServerProcessInfo.hProcess, 0);
        CloseHandle(Globals::GW2TPServerProcessInfo.hProcess);
        CloseHandle(Globals::GW2TPServerProcessInfo.hThread);
        Globals::GW2TPServerProcessActive = false;
        Globals::GW2TPServerProcessInfo = {};
    }

    Settings::Save(Globals::SettingsPath);
#ifndef PUBLIC_COMPILE
    SquadNotes::Save(Globals::SquadNotesPath);
#endif

    DeregisterQuickAccessShortcut();
    Globals::APIDefs->InputBinds_Deregister(Globals::KB_TOGGLE_GW2HB);
}

void AddonRender()
{
    if (!Globals::NexusLink)
        return;

    const auto &io = ImGui::GetIO();
    /* IsGameplay drops out on map open, chat focus and alt-tab. Skipping a frame means our widgets
       are never submitted, which makes ImGui clear the active ID and kicks the caret out of input
       fields, so keep drawing while the user is interacting. */
    const auto interacting = io.WantTextInput || ImGui::IsAnyItemActive();
    if (!Globals::NexusLink->IsGameplay && !interacting)
        return;

#ifdef PUBLIC_COMPILE
    SquadNotes::Tick({}); // only knows who is in the squad right now, nothing is saved without the Squad Notes tab
#else
    SquadNotes::Tick(Globals::SquadNotesPath);
#endif

    if (Settings::ShowWindow)
    {
        auto &keyboard = KeyboardCapture::GetInstance();

        /* always drain the latches, but ignore the hotkeys while an ImGui field owns the keyboard:
           ESC has to cancel the edit and CTRL+C has to copy instead of killing the scripts */
        const auto escape_pressed = keyboard.WasKeyPressed(VK_ESCAPE);
        const auto interrupt_pressed = keyboard.IsKeyDown(VK_CONTROL) && keyboard.WasKeyPressed('C');

        if (escape_pressed && !interacting)
        {
            Settings::ShowWindow = false;
            Settings::Save(Globals::SettingsPath);
            return;
        }

        if (interrupt_pressed && !interacting)
        {
            if (Globals::ForgeProcessInfo.hProcess)
            {
                Globals::APIDefs->Log(LOGL_INFO, Globals::ADDON_NAME, "Interrupting forge python script...");
                GenerateConsoleCtrlEvent(CTRL_C_EVENT, Globals::ForgeProcessInfo.dwProcessId);
                Sleep(500); // Give it a moment to gracefully exit
                TerminateProcess(Globals::ForgeProcessInfo.hProcess, 0);
                CloseHandle(Globals::ForgeProcessInfo.hProcess);
                CloseHandle(Globals::ForgeProcessInfo.hThread);
                Globals::ForgeProcessActive = false;
                Globals::ForgeProcessInfo = {};
            }

            if (Globals::AutoClickerProcessInfo.hProcess)
            {
                Globals::APIDefs->Log(LOGL_INFO, Globals::ADDON_NAME, "Interrupting auto-clicker process...");
                GenerateConsoleCtrlEvent(CTRL_C_EVENT, Globals::AutoClickerProcessInfo.dwProcessId);
                Sleep(500);
                TerminateProcess(Globals::AutoClickerProcessInfo.hProcess, 0);
                CloseHandle(Globals::AutoClickerProcessInfo.hProcess);
                CloseHandle(Globals::AutoClickerProcessInfo.hThread);
                Globals::AutoClickerProcessActive = false;
                Globals::AutoClickerProcessInfo = {};
            }
        }

#ifndef PUBLIC_COMPILE
        render.data.requesting();
        render.data.storing();
#endif
    }

    /* runs even while the main window is hidden, so outdated order popups keep working */
    render.render();
}

void AddonOptions()
{
}
