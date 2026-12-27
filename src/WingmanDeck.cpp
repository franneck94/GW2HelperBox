#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>
#include <future>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <Windows.h>

#include <shellapi.h>

#include "imgui.h"

#include "Picture.h"
#include "RaiderCard.h"
#include "Shared.h"
#include "Theme.h"
#include "Wingman.h"
#include "WingmanCards.h"
#include "WingmanDeck.h"

namespace
{
    constexpr auto QUARTET = size_t{4};
    constexpr auto MAX_ATTEMPTS = 3;
    constexpr auto RETRY_INTERVAL = std::chrono::seconds(3);

    struct Export
    {
        WingmanContent::Content type;
        std::vector<std::string> accounts; // the best one first
        std::filesystem::path folder;
        size_t next = 0; // player
        int attempts = 0;
        std::chrono::steady_clock::time_point retry_time;
        std::vector<std::string> missing_accounts;
        std::string drawn_account;
        std::future<bool> is_saved;
        std::jthread worker; // draws one card at a time, as it would take too long for a frame
    };

    std::optional<Export> running;
    std::string message; // of the last export
    std::filesystem::path finished_folder;

    std::string folder_name(const WingmanContent::Content &type)
    {
        const auto now = std::time(nullptr);
        auto local = std::tm{};
        localtime_s(&local, &now);
        char time[32] = {};
        std::strftime(time, sizeof(time), "%Y-%m-%d %H-%M-%S", &local);
        return std::format("Top 100 {} {}", type.label, time);
    }

    /* Like "7B" for the second card of the seventh quartet, with two digits the files are in the right order. */
    std::string code_of(const size_t player, const bool is_file)
    {
        const auto quartet = player / QUARTET + 1;
        const auto card = static_cast<char>('A' + player % QUARTET);
        return is_file ? std::format("{:02}{}", quartet, card) : std::format("{}{}", quartet, card);
    }

    std::filesystem::path file_name(const size_t player, std::string account)
    {
        std::ranges::replace_if(account, [](const char character)
                                { return static_cast<unsigned char>(character) < 32 || std::string_view{"<>:\"/\\|?*"}.contains(character); }, '_');
        const auto name = std::format("{} {}.png", code_of(player, true), account);
        return std::filesystem::path(std::u8string(name.begin(), name.end()));
    }

    bool save(const RaiderCard::Content &content, const std::filesystem::path &path)
    {
        const auto png = RaiderCard::Draw(content, Picture::COPY_SCALE);
        std::ofstream file(path, std::ios::binary);
        file.write(png.data(), static_cast<std::streamsize>(png.size()));
        file.close();
        return !png.empty() && file.good();
    }

    void start(const WingmanContent::Content &type, const std::vector<Wingman::RankedPlayer> &players)
    {
        message.clear();
        finished_folder.clear();
        auto folder = Globals::AddonPath / "cards" / folder_name(type);
        std::error_code error;
        std::filesystem::create_directories(folder, error);
        if (error)
        {
            message = "The folder for the cards could not be created.";
            return;
        }

        running.emplace();
        running->type = type;
        running->folder = std::move(folder);
        for (const auto &player : players)
            running->accounts.push_back(player.account);
    }

    void finish()
    {
        const auto saved = running->accounts.size() - running->missing_accounts.size();
        message = std::format("{} cards were saved.", saved);
        if (!running->missing_accounts.empty())
        {
            message += " Missing:";
            for (const auto &account : running->missing_accounts)
                message += " " + account;
        }
        finished_folder = running->folder;
        running.reset();
    }

    void skip_player()
    {
        running->missing_accounts.push_back(running->accounts[running->next]);
        ++running->next;
        running->attempts = 0;
    }

    /* Returns false as long as the card is drawn. */
    bool store_result()
    {
        if (!running->is_saved.valid())
            return true;
        if (running->is_saved.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return false;
        auto is_saved = false;
        try
        {
            is_saved = running->is_saved.get();
        }
        catch (const std::exception &)
        {
            /* the card is missing */
        }
        if (!is_saved)
            running->missing_accounts.push_back(running->drawn_account);
        return true;
    }
}

void WingmanDeck::Update()
{
    if (!running.has_value() || std::chrono::steady_clock::now() < running->retry_time)
        return;

    /* Only this player and the next one are loaded at the same time, to go easy on the server of Wingman. */
    for (auto index = running->next; index < (std::min)(running->next + 2, running->accounts.size()); ++index)
    {
        Wingman::KillsOf(running->accounts[index]);
        Wingman::RanksOf(running->accounts[index]);
    }

    if (!store_result())
        return;
    if (running->next == running->accounts.size())
    {
        finish();
        return;
    }

    const auto account = running->accounts[running->next];
    const auto &bosses = Wingman::AllBosses();
    const auto &player = Wingman::KillsOf(account);
    const auto &ranks = Wingman::RanksOf(account);
    if (bosses.is_loading || player.is_loading || ranks.is_loading)
        return;
    /* without a rank there is still a card, otherwise the quartet would not be complete */
    if (!bosses.error.empty() || !player.error.empty() || (!ranks.error.empty() && !ranks.is_unranked))
    {
        Wingman::Forget(account); // the next call loads it again
        if (++running->attempts >= MAX_ATTEMPTS)
            skip_player();
        running->retry_time = std::chrono::steady_clock::now() + RETRY_INTERVAL;
        return;
    }

    RaiderCard::Content content;
    if (!WingmanCards::Collect(account, player, bosses, running->type, content))
        return;
    if (content.spec.empty())
    {
        skip_player();
        return;
    }
    content.code = code_of(running->next, false);
    auto task = std::packaged_task<bool()>([content = std::move(content), path = running->folder / file_name(running->next, account)]
                                           { return save(content, path); });
    running->drawn_account = account;
    running->is_saved = task.get_future();
    running->worker = std::jthread(std::move(task));
    ++running->next;
    running->attempts = 0;
}

void WingmanDeck::Render(const WingmanContent::Content &type)
{
    if (running.has_value())
    {
        const auto count = running->accounts.size();
        const auto text = std::format("{}: {} / {}", running->type.label, running->next, count);
        const auto cancel_width = ImGui::CalcTextSize("Cancel").x + ImGui::GetStyle().FramePadding.x * 2.0f + ImGui::GetStyle().ItemSpacing.x;
        ImGui::ProgressBar(static_cast<float>(running->next) / static_cast<float>((std::max)(count, size_t{1})), ImVec2(-cancel_width, 0.0f), text.c_str());
        ImGui::SameLine();
        if (Theme::Button("Cancel"))
        {
            message = "The export was canceled.";
            finished_folder = running->folder;
            running.reset();
        }
        return;
    }

    const auto &by_type = Wingman::CurrentPatch().by_type;
    const auto players = by_type.find(std::string{type.type});
    if (players != by_type.end() && !players->second.empty())
    {
        if (Theme::Button(std::format("Export Top 100 {}###ExportDeck", type.label).c_str()))
            start(type, players->second);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Saves the cards of the 100 best players as pictures for a card game.\n"
                              "There are 25 quartets with 4 cards each, like 7A, 7B, 7C, and 7D. It takes some minutes.");
    }
    if (!finished_folder.empty())
    {
        ImGui::SameLine();
        if (Theme::Button("Open Folder"))
            ShellExecuteW(nullptr, L"open", finished_folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    if (!message.empty())
        ImGui::TextWrapped("%s", message.c_str());
}

void WingmanDeck::Shutdown()
{
    running.reset();
}
