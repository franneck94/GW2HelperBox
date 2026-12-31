#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <format>
#include <future>
#include <string>

#include <Windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include "Replayer.h"

namespace
{
    std::future<void> opening; // searching the logs takes a moment

    const std::wstring &replayer_path()
    {
        static const auto path = []
        {
            auto folders = std::wstring(32767, L'\0');
            folders.resize(GetEnvironmentVariableW(L"PATH", folders.data(), static_cast<DWORD>(folders.size())));
            wchar_t found[MAX_PATH] = {};
            const auto length = SearchPathW(folders.c_str(), L"GW2-Combat-Replayer-Portable.exe", nullptr, MAX_PATH, found, nullptr);
            return length > 0 && length < MAX_PATH ? std::wstring{found, length} : std::wstring{};
        }();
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
