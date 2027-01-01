#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <format>
#include <future>
#include <mutex>
#include <string>

#include <Windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include "Replayer.h"

namespace
{
    std::future<void> opening; // searching the logs takes a moment

    /* the PATH of the game is the one of the program that started it, which can be older than the saved one */
    std::wstring saved_path(const HKEY root, const wchar_t *key)
    {
        auto value = std::wstring(32767, L'\0');
        auto bytes = static_cast<DWORD>(value.size() * sizeof(wchar_t));
        if (RegGetValueW(root, key, L"Path", RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, nullptr, value.data(), &bytes) != ERROR_SUCCESS)
            return {};
        value.resize(wcslen(value.c_str()));
        return value;
    }

    std::wstring find_replayer()
    {
        auto folders = std::wstring(32767, L'\0');
        folders.resize(GetEnvironmentVariableW(L"PATH", folders.data(), static_cast<DWORD>(folders.size())));
        folders += L";" + saved_path(HKEY_LOCAL_MACHINE, LR"(SYSTEM\CurrentControlSet\Control\Session Manager\Environment)");
        folders += L";" + saved_path(HKEY_CURRENT_USER, L"Environment");
        wchar_t found[MAX_PATH] = {};
        const auto length = SearchPathW(folders.c_str(), L"GW2-Combat-Replayer-Portable.exe", nullptr, MAX_PATH, found, nullptr);
        return length > 0 && length < MAX_PATH ? std::wstring{found, length} : std::wstring{};
    }

    /* looks again after some seconds, the exe can appear while the game runs */
    std::wstring replayer_path()
    {
        static std::mutex mutex; // also used by the thread that opens a log
        static std::wstring path;
        static auto next_search = std::chrono::steady_clock::time_point{};
        const auto lock = std::scoped_lock{mutex};
        if (const auto now = std::chrono::steady_clock::now(); now >= next_search)
        {
            path = find_replayer();
            next_search = now + std::chrono::seconds(10);
        }
        return path;
    }

    std::filesystem::path log_folder()
    {
        PWSTR documents = nullptr;
        std::filesystem::path folder;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &documents)))
            folder = std::filesystem::path{documents} / L"Guild Wars 2" / L"addons" / L"arcdps" / L"arcdps.cbtlogs";
        CoTaskMemFree(documents);
        return folder;
    }

    /* arcdps saves a log when the fight ends, in a folder like "Deimos (17154)". Empty if there is none. */
    std::filesystem::path local_log(const std::time_t end, const int boss_id)
    {
        constexpr auto MAX_SECONDS_APART = std::time_t{60}; // the end on Wingman can be from the clock of another player
        const auto boss = std::format(L"({})", boss_id);
        std::filesystem::path closest;
        auto closest_apart = MAX_SECONDS_APART + 1;

        std::error_code error;
        const auto folder = log_folder();
        for (auto entry = std::filesystem::recursive_directory_iterator{folder, error};
             !error && entry != std::filesystem::recursive_directory_iterator{}; entry.increment(error))
        {
            const auto extension = entry->path().extension();
            if (extension != L".zevtc" && extension != L".evtc")
                continue;
            const auto written = entry->last_write_time(error);
            if (error)
                break;
            const auto saved = std::chrono::system_clock::to_time_t(std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                std::chrono::clock_cast<std::chrono::system_clock>(written)));
            const auto apart = saved < end ? end - saved : saved - end;
            if (apart >= closest_apart)
                continue;
            /* not the own log of another boss at the same time */
            const auto folders = entry->path().parent_path().lexically_relative(folder).wstring();
            if (folders.contains(L'(') && !folders.contains(boss))
                continue;
            closest = entry->path();
            closest_apart = apart;
        }
        return closest;
    }

    void start(const std::wstring &argument)
    {
        const auto quoted = L"\"" + argument + L"\"";
        ShellExecuteW(nullptr, L"open", replayer_path().c_str(), quoted.c_str(), nullptr, SW_SHOWNORMAL);
    }
}

bool Replayer::IsInstalled()
{
    return !replayer_path().empty();
}

void Replayer::Open(const Wingman::PlayerLog &log)
{
    if (opening.valid() && opening.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        return;
    opening = std::async(std::launch::async, [id = log.id, end = log.end, boss_id = log.boss.id]
                         {
                             if (const auto file = local_log(end, boss_id); !file.empty())
                                 start(file.wstring());
                             /* the name is from a website and becomes an argument */
                             else if (std::ranges::all_of(id, [](const char c)
                                                          { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-'; }))
                             {
                                 const auto url = Wingman::LogUrl(id);
                                 start(std::wstring(url.begin(), url.end()));
                             } });
}

void Replayer::Unload()
{
    if (opening.valid())
        opening.wait();
}
