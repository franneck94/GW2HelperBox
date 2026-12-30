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
#include <nlohmann/json.hpp>

#include "Picture.h"
#include "RaiderCard.h"
#include "Shared.h"
#include "Theme.h"
#include "Wingman.h"
#include "WingmanCards.h"
#include "WingmanDeck.h"

namespace
{
    using json = nlohmann::ordered_json;

    constexpr auto QUARTET = size_t{4};
    constexpr auto MAX_ATTEMPTS = 3;
    constexpr auto RETRY_INTERVAL = std::chrono::seconds(3);
    constexpr auto CARD_SCALE = 1.4f; // half the file size of Picture::COPY_SCALE

    struct Export
    {
        WingmanContent::Content type;
        std::vector<std::string> accounts;      // the best one first
        std::vector<std::string> boon_accounts; // exported after the others
        bool is_boon = false;
        std::filesystem::path root;
        std::filesystem::path folder; // of the players that are exported now
        size_t saved = 0;             // cards before these players
        size_t next = 0;              // player
        int attempts = 0;
        std::chrono::steady_clock::time_point retry_time;
        std::vector<std::string> missing_accounts;
        std::string drawn_account;
        json drawn_card;
        json cards = json::array();     // only the saved ones
        json dps_cards = json::array(); // while the boon DPS players are exported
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

    std::filesystem::path file_name(const size_t player, const std::string &account, const std::string &boss)
    {
        auto name = std::format("{} {}_{}.png", code_of(player, true), account, boss);
        std::ranges::replace_if(name, [](const char character)
                                { return static_cast<unsigned char>(character) < 32 || std::string_view{"<>:\"/\\|?*"}.contains(character); }, '_');
        return std::filesystem::path(std::u8string(name.begin(), name.end()));
    }

    bool save(const RaiderCard::Content &content, const std::filesystem::path &path)
    {
        const auto png = RaiderCard::Draw(content, CARD_SCALE);
        std::ofstream file(path, std::ios::binary);
        file.write(png.data(), static_cast<std::streamsize>(png.size()));
        file.close();
        return !png.empty() && file.good();
    }

    json metadata_of(const RaiderCard::Content &content, const std::filesystem::path &file)
    {
        const auto name = file.generic_u8string();
        json category_ranks = json::object();
        for (const auto &rank : content.category_ranks)
            category_ranks[rank.label] = rank.value;
        json groups = json::array();
        for (const auto &group : content.groups)
            groups.push_back({{"name", group.label}, {"kills", group.value}, {"killed_bosses", group.done}, {"bosses", group.count}});
        return {{"file", std::string(name.begin(), name.end())},
                {"code", content.code},
                {"account", content.account},
                {"place", content.place},
                {"boss", content.boss},
                {"spec", content.spec},
                {"spec_details", content.spec_details},
                {"rank", content.rank.value},
                {"category_ranks", category_ranks},
                {"groups", groups}};
    }

    /* The name of the boon DPS leaderboard on Wingman */
    const char *boon_board(const WingmanContent::Content &type)
    {
        if (type.type == WingmanContent::STRIKES.type)
            return "supportS";
        return type.type == WingmanContent::FRACTALS.type ? "supportF" : "support";
    }

    std::vector<std::string> accounts_of(const std::string &board)
    {
        const auto &by_type = Wingman::CurrentPatch().by_type;
        const auto players = by_type.find(board);
        std::vector<std::string> accounts;
        if (players != by_type.end())
        {
            for (const auto &player : players->second)
                accounts.push_back(player.account);
        }
        return accounts;
    }

    /* The DPS and the boon DPS players have a folder of their own each. */
    bool enter_folder(const bool is_boon)
    {
        running->is_boon = is_boon;
        running->folder = running->root / (is_boon ? "Boon DPS" : "DPS");
        std::error_code error;
        std::filesystem::create_directories(running->folder, error);
        return !error;
    }

    void start(const WingmanContent::Content &type)
    {
        message.clear();
        finished_folder.clear();
        running.emplace();
        running->type = type;
        running->root = Globals::AddonPath / "cards" / folder_name(type);
        running->accounts = accounts_of(std::string{type.type});
        running->boon_accounts = accounts_of(boon_board(type));
        if (!enter_folder(false))
        {
            message = "The folder for the cards could not be created.";
            running.reset();
        }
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
        if (is_saved)
            running->cards.push_back(std::move(running->drawn_card));
        else
            running->missing_accounts.push_back(running->drawn_account);
        return true;
    }

    void write_metadata()
    {
        const auto &dps = running->is_boon ? running->dps_cards : running->cards;
        const auto boon_dps = running->is_boon ? running->cards : json::array();
        const auto text = json{{"content", running->type.label}, {"dps", dps}, {"boon_dps", boon_dps}}
                              .dump(2, ' ', false, json::error_handler_t::replace);
        std::ofstream file(running->root / "cards.json", std::ios::binary);
        file << text;
        file.close();
        if (!file.good())
            message += " cards.json could not be saved.";
    }

    /* Writes the metadata of the cards and ends the export, also a canceled one. */
    void close()
    {
        if (running->is_saved.valid())
        {
            running->is_saved.wait();
            store_result();
        }
        write_metadata();
        finished_folder = running->root;
        running.reset();
    }

    void finish()
    {
        running->saved += running->cards.size();
        if (!running->is_boon && !running->boon_accounts.empty())
        {
            running->dps_cards = std::move(running->cards);
            running->cards = json::array();
            running->accounts = std::move(running->boon_accounts);
            running->next = 0;
            if (enter_folder(true))
                return;
            message = "The folder for the boon DPS cards could not be created. ";
        }
        message += std::format("{} cards were saved.", running->saved);
        if (!running->missing_accounts.empty())
        {
            message += " Missing:";
            for (const auto &account : running->missing_accounts)
                message += " " + account;
        }
        close();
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
    if (!WingmanCards::Collect(account, player, bosses, running->type, content, true))
        return;
    if (content.spec.empty())
    {
        skip_player();
        return;
    }
    if (running->is_boon)
        content.place = Wingman::PlaceOf(Wingman::CurrentPatch(), boon_board(running->type), account);
    content.code = code_of(running->next, false);
    const auto name = file_name(running->next, account, content.boss);
    running->drawn_card = metadata_of(content, running->folder.filename() / name);
    auto path = running->folder / name;
    auto task = std::packaged_task<bool()>([content = std::move(content), path = std::move(path)]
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
        const auto text = std::format("{}{}: {} / {}", running->type.label, running->is_boon ? " Boon DPS" : "", running->next, count);
        const auto cancel_width = ImGui::CalcTextSize("Cancel").x + ImGui::GetStyle().FramePadding.x * 2.0f + ImGui::GetStyle().ItemSpacing.x;
        ImGui::ProgressBar(static_cast<float>(running->next) / static_cast<float>((std::max)(count, size_t{1})), ImVec2(-cancel_width, 0.0f), text.c_str());
        ImGui::SameLine();
        if (Theme::Button("Cancel"))
        {
            message = "The export was canceled.";
            close();
        }
        return;
    }

    const auto &by_type = Wingman::CurrentPatch().by_type;
    const auto players = by_type.find(std::string{type.type});
    if (players != by_type.end() && !players->second.empty())
    {
        if (Theme::Button(std::format("Export Top 100 {}###ExportDeck", type.label).c_str()))
            start(type);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Saves the cards of the 100 best DPS and boon DPS players as pictures for a card game.\n"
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
