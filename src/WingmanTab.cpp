#include <algorithm>
#include <array>
#include <chrono>
#include <cfloat>
#include <cmath>
#include <format>
#include <filesystem>
#include <functional>
#include <future>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include <Windows.h>
#include <shellapi.h>

#include "httpclient/httpclient.h"
#include "imgui.h"
#include "nlohmann/json.hpp"

#include "Icons.h"
#include "KillProof.h"
#include "Professions.h"
#include "Settings.h"
#include "Shared.h"
#include "Theme.h"
#include "Wingman.h"
#include "WingmanCards.h"
#include "WingmanContent.h"
#include "WingmanLogs.h"
#include "WingmanTab.h"

/* Starts a row with a stripe at the left side, both in the color of the group. */
void WingmanTab::BeginGroupRow(const ImVec4 &color, const float background_alpha)
{
    ImGui::TableNextRow();
    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(ImVec4(color.x, color.y, color.z, background_alpha)));
    ImGui::TableNextColumn();

    const auto &padding = ImGui::GetStyle().CellPadding;
    const auto position = ImGui::GetCursorScreenPos();
    const auto start = ImVec2(position.x - padding.x, position.y - padding.y);
    const auto end = ImVec2(start.x + Theme::Scaled(3.0f), position.y + ImGui::GetTextLineHeight() + padding.y);
    ImGui::GetWindowDrawList()->AddRectFilled(start, end, ImGui::GetColorU32(color));
}

/* As many next to each other as there is space for. */
void WingmanTab::RenderTiles(const std::vector<Tile> &tiles)
{
    const auto spacing = Theme::Scaled(6.0f);
    const auto available_width = ImGui::GetContentRegionAvail().x;
    const auto columns = std::clamp(static_cast<int>((available_width + spacing) / (Theme::Scaled(84.0f) + spacing)), 1, static_cast<int>(tiles.size()));
    const auto font_size = ImGui::GetFontSize();
    const auto value_size = font_size * 1.45f;
    const auto padding = Theme::Scaled(5.0f);
    const auto size = ImVec2((available_width - spacing * static_cast<float>(columns - 1)) / static_cast<float>(columns), font_size + value_size + padding * 2.0f);

    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(spacing, spacing));
    for (auto index = 0; index < static_cast<int>(tiles.size()); ++index)
    {
        const auto &[label, value, color] = tiles[index];
        if (index % columns != 0)
            ImGui::SameLine();
        const auto position = ImGui::GetCursorScreenPos();
        const auto end = ImVec2(position.x + size.x, position.y + size.y);
        ImGui::Dummy(size);

        auto *draw_list = ImGui::GetWindowDrawList();
        draw_list->AddRectFilled(position, end, ImGui::GetColorU32(ImVec4(color.x, color.y, color.z, 0.12f)), Theme::Scaled(4.0f));
        const auto value_width = ImGui::GetFont()->CalcTextSizeA(value_size, FLT_MAX, 0.0f, value.c_str()).x;
        draw_list->AddText(ImGui::GetFont(), value_size, ImVec2(position.x + (size.x - value_width) * 0.5f, position.y + padding), ImGui::GetColorU32(color), value.c_str());
        draw_list->AddText(ImVec2(position.x + (size.x - ImGui::CalcTextSize(label.c_str()).x) * 0.5f, position.y + padding + value_size),
                           ImGui::GetColorU32(Theme::MUTED_TEXT_COLOR), label.c_str());
    }
    ImGui::PopStyleVar();
}

namespace
{
    using WingmanContent::ALL;
    using WingmanContent::Content;
    using WingmanContent::FRACTALS;
    using WingmanContent::GOLEMS;
    using WingmanContent::Group;
    using WingmanContent::ModeSuffix;
    using WingmanContent::RAIDS;
    using WingmanContent::RankColor;
    using WingmanContent::SpecsOf;
    using WingmanContent::STRIKES;
    using WingmanContent::TotalOf;
    using WingmanContent::WithSeparators;
    using WingmanTab::Tile;

    constexpr auto SHOWN_SPECS = 10;
    constexpr auto TOP_PLAYERS = 10;
    const auto ERROR_COLOR = ImVec4(1.0f, 0.6f, 0.2f, 1.0f);

    const auto CONTENTS = std::array{ALL, RAIDS, STRIKES, FRACTALS, GOLEMS};

    /* Raids and strikes belong together, fractals are something else. */
    struct Area
    {
        const char *title;             // can be empty
        std::vector<Content> contents; // each has its own table
    };
    const auto AREAS = std::array{
        Area{"", {RAIDS, STRIKES}},
        Area{"PARTY OF 5", {FRACTALS}},
        Area{"TRAINING", {GOLEMS}},
        Area{"OTHER", {Content{"Other Bosses", "", Theme::SILVER_COLOR}}}, // Wingman does not describe them
    };

    struct BossRow
    {
        Wingman::BossKey key;
        std::string name;
        std::string type; // as in Wingman::Boss
        std::string icon_url;
        Group group;
        int order = 0;
        std::vector<Wingman::SpecKills> specs; // most played first
        int kills = 0;
        std::vector<KillProof::Item> proofs;
        int proof_count = 0;
        Wingman::BossRecord record;
        std::string rank;
    };

    enum Column
    {
        COLUMN_BOSS,
        COLUMN_KILLS,
        COLUMN_PROOFS,
        COLUMN_SPEC,
        COLUMN_DPS,
        COLUMN_RANK,
        COLUMN_TIME
    };

    int content_index = 0;
    bool all_patches = false;
    bool show_boon_dps = false;                  // in the boss tables
    const Specialization *chosen_spec = nullptr; // for the best logs in the boss tables, nullptr for all specs

    const char *best_dps_name()
    {
        return show_boon_dps ? "Best bDPS" : "Best DPS";
    }

    /* The account of the API key */
    struct KeyOwner
    {
        std::string key;
        std::optional<std::future<std::string>> future;
        std::string account;
    } key_owner;

    const std::string &account_of_key()
    {
        auto &[key, future, account] = key_owner;
        if (key != Settings::APIKey)
        {
            key = Settings::APIKey;
            account.clear();
            future.reset();
            if (!key.empty())
                future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/account?access_token=" + std::wstring(key.begin(), key.end()));
        }
        if (future.has_value() && future->wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        {
            const auto response = nlohmann::json::parse(future->get(), nullptr, false);
            if (response.is_object() && response.contains("name") && response["name"].is_string())
                account = response["name"].get<std::string>();
            future.reset();
        }
        return account;
    }

    bool is_player_chosen = false; // until then the own account is shown

    void show_player(const std::string &account)
    {
        is_player_chosen = true;
        if (!Wingman::KillsOf(account).error.empty())
            Wingman::Forget(account);
        Settings::WingmanPlayer = account;
        Settings::Save(Globals::SettingsPath);
    }

    void open_url(const std::string &url)
    {
        ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    void render_spec(const Specialization &spec)
    {
        Professions::RenderIcon(spec, ImGui::GetTextLineHeight());
        ImGui::SameLine(0.0f, Theme::Scaled(4.0f));
        ImGui::TextColored(Professions::Find(spec.profession)->color, "%s", spec.name);
    }

    /* The ranks of the chosen content */
    void render_ranks(const Wingman::PlayerRanks &ranks, const Wingman::Bosses &bosses)
    {
        if (ranks.is_loading || bosses.is_loading)
        {
            ImGui::TextDisabled("Loading the ranks...");
            return;
        }
        if (!ranks.error.empty())
        {
            ImGui::TextDisabled("%s", ranks.error.c_str());
            return;
        }

        const auto &content = CONTENTS[content_index];
        const auto shown = content.type.empty() ? WingmanContent::Ranks{ranks.global, ranks.by_category} : WingmanContent::RanksIn(ranks, bosses, content);
        if (shown.overall.empty())
        {
            ImGui::TextDisabled("Not ranked in %s in the current patch", content.label);
            return;
        }
        std::vector<Tile> tiles{Tile{"Overall", shown.overall, RankColor(shown.overall)}};
        for (const auto &[category, rank] : shown.by_category)
        {
            if (!rank.empty())
                tiles.push_back(Tile{category, rank, RankColor(rank)});
        }
        if (content.type.empty())
            ImGui::TextDisabled("Ranks in the current patch");
        else
            ImGui::TextColored(content.color, "Ranks in %s", content.label);
        if (ImGui::IsItemHovered() && !content.type.empty())
            ImGui::SetTooltip("In the current patch, from the ten best bosses of each category");
        WingmanTab::RenderTiles(tiles);
    }

    void render_summary(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses)
    {
        if (!Theme::CollapsingHeader("Ranks and Kills", ImGuiTreeNodeFlags_DefaultOpen))
            return;
        render_ranks(Wingman::RanksOf(Settings::WingmanPlayer), bosses);
        ImGui::Spacing();

        std::vector<Tile> tiles;
        for (const auto &content : CONTENTS)
        {
            if (const auto kills = TotalOf(SpecsOf(player, bosses, content)); kills > 0)
                tiles.push_back(Tile{content.label, WithSeparators(kills), content.color});
        }
        if (!tiles.empty())
        {
            ImGui::TextDisabled("Kills of all time");
            WingmanTab::RenderTiles(tiles);
        }

        if (!player.groups.empty())
        {
            std::string groups;
            for (const auto &group : player.groups)
                groups += (groups.empty() ? "" : ", ") + group;
            ImGui::TextWrapped("Groups: %s", groups.c_str());
        }
        if (player.is_outdated)
            ImGui::TextColored(ERROR_COLOR, "Wingman says that these kills are outdated.");
    }

    /* Replaces the best logs of all specs with those of the chosen one */
    void use_chosen_spec(BossRow &row, const Wingman::PlayerStats &stats, const std::string &patch)
    {
        const auto &by_spec = show_boon_dps ? row.record.by_boon_spec : row.record.by_spec;
        const auto best = by_spec.find(chosen_spec);
        const auto record = best != by_spec.end() ? best->second : Wingman::SpecRecord{};
        row.record.dps = record.dps;
        row.record.spec = chosen_spec;
        row.record.character = record.character;
        row.record.dps_log = record.log;

        row.record.duration_ms = 0;
        row.record.duration_log.clear();
        const auto bosses = stats.times.find(patch);
        if (bosses == stats.times.end())
            return;
        const auto specs = bosses->second.find(row.key);
        if (specs == bosses->second.end())
            return;
        if (const auto time = specs->second.find(chosen_spec); time != specs->second.end())
        {
            row.record.duration_ms = time->second.duration_ms;
            row.record.duration_log = time->second.log;
        }
    }

    void render_spec_choice()
    {
        ImGui::SetNextItemWidth(Theme::Scaled(170.0f));
        if (Theme::BeginCombo("##BestSpec", chosen_spec != nullptr ? chosen_spec->name : "All Specs", ImGuiComboFlags_HeightLarge))
        {
            if (ImGui::Selectable("All Specs", chosen_spec == nullptr))
                chosen_spec = nullptr;
            for (const auto &spec : Professions::Specializations())
            {
                ImGui::PushID(spec.name);
                if (ImGui::Selectable("##Spec", chosen_spec == &spec))
                    chosen_spec = &spec;
                ImGui::SameLine();
                render_spec(spec);
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Shows the best and the fastest logs with this spec.");
    }

    std::vector<BossRow> boss_rows(const Wingman::KillsByBoss &kills_by_boss, const Wingman::PlayerRecords &records, const Wingman::PlayerStats &stats, const Wingman::PlayerRanks &ranks, const KillProof::Player &proofs, const Wingman::Bosses &bosses)
    {
        std::vector<BossRow> rows;
        for (const auto &[key, specs] : kills_by_boss)
        {
            if (!WingmanContent::Contains(CONTENTS[content_index], bosses, key.id))
                continue;

            BossRow row;
            row.key = key;
            if (const auto boss = bosses.by_id.find(key.id); boss != bosses.by_id.end())
            {
                row.type = boss->second.type;
                row.icon_url = boss->second.icon_url;
                row.group = WingmanContent::GroupOf(key.id, boss->second);
                row.order = boss->second.order;
            }
            else
                row.order = key.id;
            row.name = WingmanContent::NameOf(bosses, key.id) + ModeSuffix(key.mode);
            for (const auto &[spec, kills] : specs)
                row.specs.push_back(Wingman::SpecKills{spec, kills});
            std::ranges::stable_sort(row.specs, std::greater{}, &Wingman::SpecKills::kills);
            row.kills = TotalOf(row.specs);
            row.proofs = KillProof::ItemsAt(proofs, key);
            for (const auto &item : row.proofs)
                row.proof_count += item.amount;
            if (const auto record = records.by_boss.find(key); record != records.by_boss.end())
                row.record = record->second;
            if (chosen_spec != nullptr)
                use_chosen_spec(row, stats, records.patch);
            else if (show_boon_dps) // shown and sorted as the DPS
            {
                row.record.dps = row.record.boon_dps;
                row.record.spec = row.record.boon_spec;
                row.record.character = row.record.boon_character;
                row.record.dps_log = row.record.boon_log;
            }
            if (const auto boss_ranks = ranks.by_boss.find(key); boss_ranks != ranks.by_boss.end())
            {
                if (const auto damage = boss_ranks->second.find("Damage"); damage != boss_ranks->second.end())
                    row.rank = damage->second;
            }
            rows.push_back(std::move(row));
        }
        std::ranges::sort(rows, {}, [](const BossRow &row)
                          { return std::tuple{row.group.order, row.order, row.key}; });
        return rows;
    }

    /* Returns whether the bosses of a group are still next to each other. */
    bool sort_rows(std::vector<BossRow> &rows)
    {
        const auto *sort_specs = ImGui::TableGetSortSpecs();
        if (sort_specs == nullptr || sort_specs->SpecsCount == 0)
            return true;

        const auto column = sort_specs->Specs[0].ColumnUserID;
        const auto descending = sort_specs->Specs[0].SortDirection == ImGuiSortDirection_Descending;
        if (column == COLUMN_BOSS)
        {
            if (descending)
                std::ranges::reverse(rows);
            return true;
        }
        if (column == COLUMN_SPEC)
        {
            std::ranges::stable_sort(rows, [descending](const std::string_view lhs, const std::string_view rhs)
                                     { return descending ? rhs < lhs : lhs < rhs; }, [](const BossRow &row)
                                     { return std::string_view{row.specs.front().spec->name}; });
            return false;
        }

        const auto value = [column](const BossRow &row)
        {
            switch (column)
            {
            case COLUMN_KILLS:
                return row.kills;
            case COLUMN_PROOFS:
                return row.proof_count;
            case COLUMN_DPS:
                return row.record.dps;
            case COLUMN_RANK:
                return WingmanContent::RankValue(row.rank);
            default:
                return row.record.duration_ms;
            }
        };
        std::ranges::stable_sort(rows, [descending](const int lhs, const int rhs)
                                 {
                                     /* missing values are always at the end */
                                     if (lhs <= 0 || rhs <= 0)
                                         return lhs > 0;
                                     return descending ? lhs > rhs : lhs < rhs; }, value);
        return false;
    }

    /* A value that opens its log. */
    void render_log_link(const int value, const std::string &text, const std::string &log, const std::string &character)
    {
        if (value <= 0 || log.empty())
        {
            ImGui::TextDisabled("-");
            return;
        }
        if (ImGui::Selectable(text.c_str()))
            open_url(Wingman::LogUrl(log));
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s%sClick to open the log in your browser", character.c_str(), character.empty() ? "" : "\n");
    }

    void render_proofs(const BossRow &row, const KillProof::Player &proofs)
    {
        if (row.proof_count > 0)
            ImGui::TextUnformatted(WithSeparators(row.proof_count).c_str());
        else
            ImGui::TextDisabled(proofs.is_loading ? "..." : "-");
        if (!ImGui::IsItemHovered() || proofs.is_loading)
            return;

        ImGui::BeginTooltip();
        if (!proofs.error.empty())
            ImGui::TextUnformatted(proofs.error.c_str());
        else if (row.proofs.empty())
            ImGui::TextUnformatted("KillProof.me has no kill proof for this boss.");
        else
        {
            for (const auto &item : row.proofs)
                ImGui::Text("%s: %s", item.name.c_str(), WithSeparators(item.amount).c_str());
            ImGui::TextDisabled("Of all time, from KillProof.me");
        }
        ImGui::EndTooltip();
    }

    void render_group_header(const Group &group, const int kills)
    {
        WingmanTab::BeginGroupRow(group.color, 0.26f);
        ImGui::TextUnformatted(group.name.c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(WithSeparators(kills).c_str());
    }

    void render_boss_row(const BossRow &row, const KillProof::Player &proofs, const bool with_proofs, const bool with_ranks, const bool with_tag)
    {
        const auto size = ImGui::GetTextLineHeight();
        if (row.group.name.empty())
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
        }
        else
            WingmanTab::BeginGroupRow(row.group.color, 0.06f);
        ImGui::PushID(row.key.id);
        ImGui::PushID(static_cast<int>(row.key.mode));

        const auto *icon = row.icon_url.empty() ? nullptr : Icons::FromUrl(std::format("wingman_{}", row.key.id), row.icon_url);
        if (icon != nullptr && icon->Resource != nullptr)
            ImGui::Image(icon->Resource, ImVec2(size, size));
        else
            ImGui::Dummy(ImVec2(size, size));
        ImGui::SameLine(0.0f, Theme::Scaled(4.0f));
        if (with_tag && !row.group.tag.empty())
        {
            ImGui::TextColored(row.group.color, "%s", row.group.tag.c_str());
            ImGui::SameLine(0.0f, Theme::Scaled(4.0f));
        }
        ImGui::TextUnformatted(row.name.c_str());

        ImGui::TableNextColumn();
        ImGui::TextUnformatted(WithSeparators(row.kills).c_str());

        if (with_proofs)
        {
            ImGui::TableNextColumn();
            render_proofs(row, proofs);
        }

        ImGui::TableNextColumn();
        ImGui::BeginGroup();
        render_spec(*row.specs.front().spec);
        ImGui::SameLine(0.0f, Theme::Scaled(4.0f));
        ImGui::TextDisabled("%.0f%%", 100.0f * static_cast<float>(row.specs.front().kills) / static_cast<float>(row.kills));
        ImGui::EndGroup();
        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            for (const auto &[spec, kills] : row.specs | std::views::take(SHOWN_SPECS))
            {
                render_spec(*spec);
                ImGui::SameLine();
                ImGui::TextDisabled("%s", WithSeparators(kills).c_str());
            }
            ImGui::EndTooltip();
        }

        ImGui::TableNextColumn();
        if (row.record.spec != nullptr && row.record.dps > 0)
        {
            Professions::RenderIcon(*row.record.spec, size);
            ImGui::SameLine(0.0f, Theme::Scaled(4.0f));
        }
        const auto character = row.record.spec != nullptr ? std::format("{} ({})", row.record.character, row.record.spec->name) : row.record.character;
        render_log_link(row.record.dps, WithSeparators(row.record.dps) + "##Dps", row.record.dps_log, character);

        if (with_ranks)
        {
            ImGui::TableNextColumn();
            ImGui::TextColored(RankColor(row.rank), "%s", row.rank.empty() ? "-" : row.rank.c_str());
            if (!row.rank.empty() && ImGui::IsItemHovered())
                ImGui::SetTooltip("Damage rank compared to all players");
        }

        ImGui::TableNextColumn();
        const auto seconds = row.record.duration_ms / 1000;
        render_log_link(row.record.duration_ms, std::format("{}:{:02}##Time", seconds / 60, seconds % 60), row.record.duration_log, "");

        ImGui::PopID();
        ImGui::PopID();
    }

    /* The width of a column that shows its whole name, also with the arrow for sorting */
    float column_width(const char *name, const float min_width)
    {
        constexpr auto ARROW_SCALE = 0.65f; // as in ImGui::TableHeader
        const auto arrow_width = ImGui::GetFontSize() * ARROW_SCALE + ImGui::GetStyle().FramePadding.x;
        return (std::max)(Theme::Scaled(min_width), std::ceil(ImGui::CalcTextSize(name).x + arrow_width));
    }

    void render_boss_table(std::vector<BossRow> rows, const KillProof::Player &proofs, const bool with_proofs, const bool with_ranks)
    {
        constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Sortable;
        if (!ImGui::BeginTable(with_ranks ? "WingmanBosses" : "WingmanBossesAllTime", 5 + (with_proofs ? 1 : 0) + (with_ranks ? 1 : 0), flags))
            return;

        constexpr auto descending = ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_PreferSortDescending;
        ImGui::TableSetupColumn("Boss", ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_DefaultSort, 1.1f, COLUMN_BOSS);
        ImGui::TableSetupColumn("Kills", descending, column_width("Kills", 48.0f), COLUMN_KILLS);
        if (with_proofs)
            ImGui::TableSetupColumn("KP", descending, column_width("KP", 48.0f), COLUMN_PROOFS);
        ImGui::TableSetupColumn("Most Played", ImGuiTableColumnFlags_WidthStretch, 1.0f, COLUMN_SPEC);
        ImGui::TableSetupColumn(best_dps_name(), descending, column_width(best_dps_name(), 76.0f), COLUMN_DPS);
        if (with_ranks)
            ImGui::TableSetupColumn("Rank", descending, column_width("Rank", 44.0f), COLUMN_RANK);
        ImGui::TableSetupColumn("Fastest", ImGuiTableColumnFlags_WidthFixed, column_width("Fastest", 58.0f), COLUMN_TIME);
        ImGui::TableHeadersRow();

        const auto is_grouped = sort_rows(rows);
        std::map<int, int> group_kills;
        for (const auto &row : rows)
            group_kills[row.group.order] += row.kills;
        std::optional<int> shown_group;
        for (const auto &row : rows)
        {
            if (is_grouped && !row.group.name.empty() && shown_group != row.group.order)
            {
                render_group_header(row.group, group_kills[row.group.order]);
                shown_group = row.group.order;
            }
            render_boss_row(row, proofs, with_proofs, with_ranks, !is_grouped);
        }
        ImGui::EndTable();
    }

    /* A title between two lines */
    void render_area_title(const char *title)
    {
        const auto start = ImGui::GetCursorScreenPos();
        const auto width = ImGui::GetContentRegionAvail().x;
        const auto text_width = ImGui::CalcTextSize(title).x;
        const auto height = ImGui::GetTextLineHeight();
        const auto gap = Theme::Scaled(10.0f);
        const auto text_x = start.x + (width - text_width) * 0.5f;
        const auto y = std::floor(start.y + height * 0.5f);
        const auto color = ImGui::GetColorU32(ImVec4(Theme::MUTED_TEXT_COLOR.x, Theme::MUTED_TEXT_COLOR.y, Theme::MUTED_TEXT_COLOR.z, 0.5f));
        auto *draw_list = ImGui::GetWindowDrawList();
        draw_list->AddLine(ImVec2(start.x, y), ImVec2(text_x - gap, y), color);
        draw_list->AddLine(ImVec2(text_x + text_width + gap, y), ImVec2(start.x + width, y), color);
        draw_list->AddText(ImVec2(text_x, start.y), ImGui::GetColorU32(Theme::MUTED_TEXT_COLOR), title);
        ImGui::Dummy(ImVec2(width, height));
    }

    /* The place of the boss with the most kills, without changing the proportions */
    void draw_banner_picture(const std::vector<BossRow> &rows, const Wingman::Bosses &bosses, const ImVec2 &start, const ImVec2 &end)
    {
        const auto &favorite = *std::ranges::max_element(rows, {}, &BossRow::kills);
        const auto boss = bosses.by_id.find(favorite.key.id);
        if (boss == bosses.by_id.end() || boss->second.banner_url.empty())
            return;
        const auto *picture = Icons::FromUrl(std::format("wingman_banner_{}", favorite.key.id), boss->second.banner_url);
        if (picture == nullptr || picture->Resource == nullptr || picture->Width == 0 || picture->Height == 0)
            return;
        const auto scale = (std::max)((end.x - start.x) / static_cast<float>(picture->Width), (end.y - start.y) / static_cast<float>(picture->Height));
        const auto border = ImVec2(0.5f - (end.x - start.x) / scale / static_cast<float>(picture->Width) * 0.5f, 0.5f - (end.y - start.y) / scale / static_cast<float>(picture->Height) * 0.5f);
        ImGui::GetWindowDrawList()->AddImage(picture->Resource, start, end, border, ImVec2(1.0f - border.x, 1.0f - border.y));
    }

    /* The title of a table in the color of its content. A click opens or closes the table, returns whether it is open. */
    bool render_banner(const Content &content, const std::vector<BossRow> &rows, const Wingman::Bosses &bosses)
    {
        static std::map<std::string, bool> closed;
        auto &is_closed = closed[content.label];
        const auto start = ImGui::GetCursorScreenPos();
        const auto size = ImVec2(ImGui::GetContentRegionAvail().x, Theme::Scaled(46.0f));
        const auto end = ImVec2(start.x + size.x, start.y + size.y);
        if (ImGui::InvisibleButton(content.label, size))
            is_closed = !is_closed;
        const auto hover = Theme::Animate(ImGui::GetID(content.label), ImGui::IsItemHovered() ? 1.0f : 0.0f);

        auto *draw_list = ImGui::GetWindowDrawList();
        draw_banner_picture(rows, bosses, start, end);
        const auto &color = content.color;
        const auto left = ImGui::GetColorU32(ImVec4(color.x * 0.34f, color.y * 0.34f, color.z * 0.34f, 0.97f));
        const auto right = ImGui::GetColorU32(ImVec4(color.x * 0.34f, color.y * 0.34f, color.z * 0.34f, 0.55f - 0.2f * hover));
        draw_list->AddRectFilledMultiColor(start, end, left, right, right, left);
        draw_list->AddRectFilled(start, ImVec2(start.x + Theme::Scaled(5.0f), end.y), ImGui::GetColorU32(color));
        draw_list->AddRect(start, end, ImGui::GetColorU32(ImVec4(color.x, color.y, color.z, 0.45f + 0.55f * hover)));

        const auto font_size = ImGui::GetFontSize();
        const auto title_size = font_size * 1.35f;
        const auto center_y = (start.y + end.y) * 0.5f;
        const auto arrow_x = start.x + Theme::Scaled(20.0f);
        const auto arrow = Theme::Scaled(5.0f);
        if (is_closed)
            draw_list->AddTriangleFilled(ImVec2(arrow_x - arrow * 0.7f, center_y - arrow), ImVec2(arrow_x + arrow, center_y), ImVec2(arrow_x - arrow * 0.7f, center_y + arrow), ImGui::GetColorU32(color));
        else
            draw_list->AddTriangleFilled(ImVec2(arrow_x - arrow, center_y - arrow * 0.7f), ImVec2(arrow_x + arrow, center_y - arrow * 0.7f), ImVec2(arrow_x, center_y + arrow), ImGui::GetColorU32(color));

        const auto add_text = [draw_list](const float text_size, const ImVec2 &position, const ImVec4 &text_color, const char *text)
        {
            const auto shadow = Theme::Scaled(1.0f);
            draw_list->AddText(ImGui::GetFont(), text_size, ImVec2(position.x + shadow, position.y + shadow), IM_COL32(0, 0, 0, 200), text);
            draw_list->AddText(ImGui::GetFont(), text_size, position, ImGui::GetColorU32(text_color), text);
        };
        const auto title_x = arrow_x + Theme::Scaled(16.0f);
        const auto title_width = ImGui::GetFont()->CalcTextSizeA(title_size, FLT_MAX, 0.0f, content.label).x;
        add_text(title_size, ImVec2(title_x, center_y - title_size * 0.5f), ImVec4(1.0f, 1.0f, 1.0f, 1.0f), content.label);

        auto kills = 0;
        auto best_dps = 0;
        for (const auto &row : rows)
        {
            kills += row.kills;
            best_dps = (std::max)(best_dps, row.record.dps);
        }
        auto details = std::format("{} kills", WithSeparators(kills));
        const auto details_end = end.x - Theme::Scaled(12.0f);
        const auto fits = [&](const std::string &text)
        { return details_end - ImGui::CalcTextSize(text.c_str()).x > title_x + title_width + Theme::Scaled(12.0f); };
        if (const auto with_dps = std::format("{}  |  {} {}", details, best_dps_name(), WithSeparators(best_dps)); best_dps > 0 && fits(with_dps))
            details = with_dps;
        if (fits(details))
            add_text(font_size, ImVec2(details_end - ImGui::CalcTextSize(details.c_str()).x, center_y - font_size * 0.5f), ImVec4(0.92f, 0.93f, 0.96f, 1.0f), details.c_str());
        return !is_closed;
    }

    /* A button for each content in its color */
    void render_content_filter()
    {
        const auto spacing = Theme::Scaled(4.0f);
        const auto line_end = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        const auto padding = ImGui::GetStyle().FramePadding.x * 2.0f;
        for (auto index = 0; index < static_cast<int>(CONTENTS.size()); ++index)
        {
            const auto &[label, type, color] = CONTENTS[index];
            if (index > 0 && ImGui::GetItemRectMax().x + spacing + ImGui::CalcTextSize(label).x + padding <= line_end)
                ImGui::SameLine(0.0f, spacing);
            const auto is_active = index == content_index;
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(color.x, color.y, color.z, is_active ? 0.45f : 0.10f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(color.x, color.y, color.z, is_active ? 0.55f : 0.30f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(color.x, color.y, color.z, 0.60f));
            ImGui::PushStyleColor(ImGuiCol_Text, is_active ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f) : color);
            if (Theme::Button(label))
            {
                content_index = index;
                WingmanCards::Show(type);
            }
            ImGui::PopStyleColor(4);
        }
    }

    void render_bosses(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses)
    {
        if (Theme::RadioButton("Current Patch", !all_patches))
            all_patches = false;
        ImGui::SameLine();
        if (Theme::RadioButton("All Time", all_patches))
            all_patches = true;
        ImGui::SameLine(0.0f, Theme::Scaled(30.0f));
        if (Theme::RadioButton("DPS", !show_boon_dps))
            show_boon_dps = false;
        ImGui::SameLine();
        if (Theme::RadioButton("Boon DPS", show_boon_dps))
            show_boon_dps = true;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Your best logs with quickness or alacrity. Wingman has no rank for them.");
        ImGui::SameLine(0.0f, Theme::Scaled(30.0f));
        render_spec_choice();

        const auto &records = Wingman::RecordsOf(Settings::WingmanPlayer, all_patches);
        static const auto no_patch_kills = Wingman::PlayerStats{};
        const auto &patch_kills = all_patches ? no_patch_kills : Wingman::StatsOf(Settings::WingmanPlayer);
        const auto &error = records.error.empty() ? patch_kills.error : records.error;
        if (records.is_loading || patch_kills.is_loading || bosses.is_loading || !error.empty())
        {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", error.empty() ? "Loading..." : error.c_str());
            if (error.empty())
                return;
        }

        /* the kills of all time are still better than nothing */
        const auto with_patch_kills = !all_patches && error.empty();
        static const auto no_kills = Wingman::KillsByBoss{};
        const auto patch = patch_kills.by_patch.find(records.patch);
        const auto &kills = !with_patch_kills ? player.by_boss : (patch != patch_kills.by_patch.end() ? patch->second : no_kills);
        const auto &proofs = KillProof::Of(Settings::WingmanPlayer);
        static const auto no_stats = Wingman::PlayerStats{};
        /* the times of each spec are part of the stats, also for all patches */
        const auto &stats = chosen_spec != nullptr ? Wingman::StatsOf(Settings::WingmanPlayer) : no_stats;
        const auto rows = boss_rows(kills, records, stats, Wingman::RanksOf(Settings::WingmanPlayer), proofs, bosses);
        if (rows.empty())
        {
            ImGui::TextDisabled(with_patch_kills ? "There are no kills in the current patch." : "There are no kills on Wingman.");
            return;
        }

        ImGui::BeginChild("##BossTables");
        for (const auto &[title, contents] : AREAS)
        {
            auto has_title = false;
            for (const auto &content : contents)
            {
                std::vector<BossRow> table_rows;
                std::ranges::copy_if(rows, std::back_inserter(table_rows), [&content](const BossRow &row)
                                     { return row.type == content.type; });
                if (table_rows.empty())
                    continue;
                if (!has_title && title[0] != '\0')
                    render_area_title(title);
                has_title = true;
                if (!render_banner(content, table_rows, bosses))
                    continue;

                /* a line in the color of the content holds the table and its title together */
                const auto line_start = ImGui::GetItemRectMin().x;
                const auto line_top = ImGui::GetItemRectMax().y;
                const auto indent = Theme::Scaled(10.0f);
                ImGui::Indent(indent);
                ImGui::PushID(content.label);
                /* only raids and strikes have kill proofs, and the ranks are only known for the current patch */
                render_boss_table(std::move(table_rows), proofs, content.type == RAIDS.type || content.type == STRIKES.type, !all_patches && !show_boon_dps && chosen_spec == nullptr);
                ImGui::PopID();
                ImGui::Unindent(indent);
                ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(line_start, line_top), ImVec2(line_start + Theme::Scaled(5.0f), ImGui::GetItemRectMax().y), ImGui::GetColorU32(content.color));
                ImGui::Spacing();
            }
            if (has_title)
                ImGui::Dummy(ImVec2(0.0f, Theme::Scaled(8.0f)));
        }
        ImGui::EndChild();
    }

    struct Pick
    {
        std::string label;
        std::string account;
        std::string place; // in the Top 100, like "#12"
    };

    void render_pick(const Pick &pick, const ImVec4 &label_color, const ImVec4 &place_color = Theme::GOLD_COLOR)
    {
        ImGui::PushID(pick.account.c_str());
        const auto start = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable("##Pick", pick.account == Settings::WingmanPlayer))
            show_player(pick.account);
        if (!pick.place.empty() && ImGui::IsItemHovered())
            ImGui::SetTooltip("Place %s in the Top 100 of the current patch", pick.place.c_str() + 1);
        ImGui::PopID();

        auto *draw_list = ImGui::GetWindowDrawList();
        auto position = start;
        if (!pick.label.empty())
        {
            draw_list->AddText(position, ImGui::GetColorU32(label_color), pick.label.c_str());
            position.x += ImGui::CalcTextSize(pick.label.c_str()).x + Theme::Scaled(6.0f);
        }
        draw_list->AddText(position, ImGui::GetColorU32(ImGuiCol_Text), pick.account.c_str());
        if (!pick.place.empty())
        {
            position.x += ImGui::CalcTextSize(pick.account.c_str()).x + Theme::Scaled(6.0f);
            draw_list->AddText(position, ImGui::GetColorU32(place_color), pick.place.c_str());
        }
    }

    /* In two columns if there is space, sorted from top to bottom */
    void render_picks(const char *id, const std::vector<Pick> &picks, const ImVec4 &place_color = Theme::GOLD_COLOR)
    {
        const auto count = static_cast<int>(picks.size());
        auto width = 0.0f;
        for (const auto &pick : picks)
            width = (std::max)(width, ImGui::CalcTextSize((pick.label + pick.account + pick.place).c_str()).x + Theme::Scaled(22.0f));
        const auto columns = ImGui::GetContentRegionAvail().x >= width * 2.0f ? 2 : 1;
        const auto rows = (count + columns - 1) / columns;
        if (count == 0 || !ImGui::BeginTable(id, columns, ImGuiTableFlags_SizingStretchSame))
            return;
        for (auto index = 0; index < rows * columns; ++index)
        {
            ImGui::TableNextColumn();
            if (const auto pick = index / columns + index % columns * rows; pick < count)
                render_pick(picks[pick], Theme::MUTED_TEXT_COLOR, place_color);
        }
        ImGui::EndTable();
    }

    bool begin_picks(const std::string &label, const bool is_open)
    {
        return ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth |
                                                    (is_open ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None));
    }

    /* Saves the best players whenever they were loaded, so that the next start of the game shows them right away. */
    void store_top_players(const Wingman::Patch &patch)
    {
        static auto stored_at = std::chrono::steady_clock::time_point{};
        if (patch.is_loading || !patch.error.empty() || patch.loaded_at == stored_at)
            return;
        stored_at = patch.loaded_at;

        std::map<std::string, std::vector<std::string>> top_players;
        for (const auto &[type, players] : patch.by_type)
        {
            auto &accounts = top_players[type];
            for (const auto &player : players | std::views::take(TOP_PLAYERS))
                accounts.push_back(player.account);
        }
        if (top_players == Settings::WingmanTopPlayers)
            return;
        Settings::WingmanTopPlayers = std::move(top_players);
        Settings::Save(Globals::SettingsPath);
    }

    /* The own account, the squad and the best players of Wingman */
    void render_player_list(const std::string &own_account, const std::vector<std::string> &squad)
    {
        constexpr auto RAID_SQUAD_SIZE = size_t{10};

        /* the best raiders if all content is shown */
        const auto &chosen = CONTENTS[content_index];
        const auto &leaderboard = chosen.type == STRIKES.type || chosen.type == FRACTALS.type ? chosen : RAIDS;
        const auto &top = Wingman::CurrentPatch();
        const auto place_of = [&](const std::string &account)
        {
            const auto place = Wingman::PlaceOf(top, leaderboard.type, account);
            return place > 0 ? std::format("#{}", place) : std::string{};
        };

        if (!own_account.empty())
            render_pick(Pick{"You", own_account, place_of(own_account)}, Theme::GOLD_COLOR, leaderboard.color);

        std::vector<Pick> members;
        for (const auto &account : squad)
        {
            if (account != own_account)
                members.push_back(Pick{"", account, place_of(account)});
        }
        /* the own player is in the squad too, but already listed above */
        const auto squad_size = members.size() + (own_account.empty() ? 0 : 1);
        const auto has_squad = !members.empty() && begin_picks(std::format("Squad ({})###Squad", squad_size), squad_size <= RAID_SQUAD_SIZE);
        if (has_squad)
        {
            render_picks("##SquadPicks", members, leaderboard.color);
            /* with the own card first */
            std::vector<std::string> accounts;
            if (!own_account.empty())
                accounts.push_back(own_account);
            for (const auto &member : members)
                accounts.push_back(member.account);
            WingmanCards::RenderSquadCopy(accounts, Wingman::AllBosses(), leaderboard);
        }

        ImGui::PushStyleColor(ImGuiCol_Text, leaderboard.color);
        const auto is_open = begin_picks(std::format("Top 10 in {}###Top", leaderboard.label), true);
        ImGui::PopStyleColor();
        store_top_players(top);
        if (is_open)
        {
            std::vector<Pick> best;
            if (const auto players = Settings::WingmanTopPlayers.find(std::string{leaderboard.type}); players != Settings::WingmanTopPlayers.end())
            {
                for (const auto &account : players->second)
                    best.push_back(Pick{std::format("{}.", best.size() + 1), account});
            }
            render_picks("##TopPicks", best);
            if (!top.error.empty())
                ImGui::TextDisabled("%s", top.error.c_str());
            else if (best.empty())
                ImGui::TextDisabled(top.is_loading ? "Loading the players..." : "Wingman has no ranking for this patch yet.");
        }
        ImGui::Separator();
    }

    /* The card is as high as its content was in the previous frame. */
    template <typename F>
    void render_card(const char *title, const float width, float &content_height, const F &render_content)
    {
        Theme::BeginCard(title, ImVec2(width, Theme::CardHeight(0, 0, content_height)));
        const auto content_start = ImGui::GetCursorPosY();
        render_content();
        Theme::MeasureCardContent(content_start, content_height);
        Theme::EndCard();
    }

    void render_player_input()
    {
        static char account[64] = {};
        static std::string shown_account;
        if (shown_account != Settings::WingmanPlayer)
        {
            shown_account = Settings::WingmanPlayer;
            shown_account.copy(account, sizeof(account) - 1);
            account[(std::min)(shown_account.size(), sizeof(account) - 1)] = '\0';
        }

        ImGui::SetNextItemWidth(Theme::Scaled(180.0f));
        const auto submitted = ImGui::InputTextWithHint("##WingmanPlayer", "Player, like Name.1234", account, sizeof(account), ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::SameLine();
        if ((Theme::Button("Show") || submitted) && account[0] != '\0')
            show_player(account);
    }

    void render_specs(const std::vector<Wingman::SpecKills> &specs)
    {
        constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
        if (!ImGui::BeginTable("WingmanSpecs", 3, flags))
            return;

        ImGui::TableSetupColumn("Spec", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Kills", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(55.0f));
        ImGui::TableSetupColumn("Share", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableHeadersRow();
        const auto total = TotalOf(specs);
        const auto render_row = [total](const Specialization *spec, const std::string &name, const int kills)
        {
            const auto share = static_cast<float>(kills) / static_cast<float>(total);
            const auto color = spec != nullptr ? Professions::Find(spec->profession)->color : Theme::MUTED_TEXT_COLOR;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (spec != nullptr)
                render_spec(*spec);
            else
                ImGui::TextColored(color, "%s", name.c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(WithSeparators(kills).c_str());
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(color.x * 0.65f, color.y * 0.65f, color.z * 0.65f, 1.0f));
            ImGui::ProgressBar(share, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight()), std::format("{:.0f}%", share * 100.0f).c_str());
            ImGui::PopStyleColor();
        };
        for (const auto &[spec, kills] : specs | std::views::take(SHOWN_SPECS))
            render_row(spec, spec->name, kills);
        if (specs.size() > SHOWN_SPECS)
        {
            auto other_kills = 0;
            for (const auto &entry : specs | std::views::drop(SHOWN_SPECS))
                other_kills += entry.kills;
            render_row(nullptr, std::format("{} others", specs.size() - SHOWN_SPECS), other_kills);
        }
        ImGui::EndTable();
    }
}

void WingmanTab::Render(const std::string &own_account, const std::vector<std::string> &squad)
{
    static auto player_height = 0.0f;
    static auto specs_height = 0.0f;
    static auto card_height = 0.0f;

    const auto &account = Settings::WingmanPlayer;
    auto own_player = own_account.empty() ? account_of_key() : own_account;
    /* like ":Name.1234" for some */
    if (own_player.starts_with(':'))
        own_player.erase(0, 1);
    /* the name of the own account may only be known after some frames */
    if (!is_player_chosen && !own_player.empty())
    {
        is_player_chosen = true;
        Settings::WingmanPlayer = own_player;
    }
    const auto available = ImGui::GetContentRegionAvail();
    const auto side_by_side = available.x >= Theme::Scaled(900.0f);
    const auto width = side_by_side ? std::floor(available.x * 0.34f) : available.x;
    const auto start = ImGui::GetCursorPos();

    render_card("Player", width, player_height, [&]
                {
                    render_player_input();
                    render_player_list(own_player, squad);
                    if (account.empty())
                    {
                        ImGui::TextWrapped("Pick a player or enter an account name to see the statistics of this player on GW2 Wingman.");
                        return;
                    }
                    if (Theme::Button("Refresh"))
                    {
                        Wingman::Forget(account);
                        Wingman::UpdateCurrentPatch();
                        KillProof::Forget(account);
                        WingmanCards::Forget();
                        if (key_owner.account.empty())
                            key_owner.key.clear();
                    }
                    ImGui::SameLine();
                    if (Theme::Button("Open Profile"))
                        open_url(Wingman::ProfileUrl(account));

                    const auto &player = Wingman::KillsOf(account);
                    if (player.is_loading)
                        ImGui::TextDisabled("Loading the statistics...");
                    else if (!player.error.empty())
                    {
                        ImGui::PushStyleColor(ImGuiCol_Text, ERROR_COLOR);
                        ImGui::TextWrapped("%s", player.error.c_str());
                        ImGui::PopStyleColor();
                    }
                    else
                        render_summary(player, Wingman::AllBosses()); });

    if (account.empty())
        return;
    const auto &player = Wingman::KillsOf(account);
    if (player.is_loading || !player.error.empty())
        return;

    const auto &bosses = Wingman::AllBosses();
    render_card("Player Cards", width, card_height, [&]
                { WingmanCards::Render(player, bosses, account == own_player); });

    if (side_by_side)
        ImGui::SetCursorPos(ImVec2(start.x + width + ImGui::GetStyle().ItemSpacing.x, start.y));
    const auto height = side_by_side ? available.y : (std::max)(ImGui::GetContentRegionAvail().y, Theme::Scaled(350.0f));
    ImGui::BeginGroup(); /* keeps the specs in the column of the bosses */
    Theme::BeginCard("Kills and Logs", ImVec2(0.0f, height));
    render_content_filter();
    if (ImGui::BeginTabBar("##WingmanViews"))
    {
        if (Theme::BeginTabItem("Bosses"))
        {
            render_bosses(player, bosses);
            ImGui::EndTabItem();
        }
        if (Theme::BeginTabItem("Latest Logs"))
        {
            WingmanLogs::Render(account, bosses, CONTENTS[content_index], account == own_player);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    Theme::EndCard();
    if (const auto specs = SpecsOf(player, bosses, CONTENTS[content_index]); !specs.empty())
        render_card("Most Played Specs", 0.0f, specs_height, [&]
                    { render_specs(specs); });
    ImGui::EndGroup();
}
