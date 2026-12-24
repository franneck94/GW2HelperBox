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
#include <numeric>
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
#include "RaiderCard.h"
#include "Settings.h"
#include "Shared.h"
#include "SkinPictures.h"
#include "Theme.h"
#include "Wingman.h"
#include "WingmanTab.h"

namespace
{
    constexpr auto SHOWN_SPECS = 10;
    constexpr auto COPY_SCALE = 2; // Discord makes the picture smaller, so it has to be large to stay sharp
    const auto ERROR_COLOR = ImVec4(1.0f, 0.6f, 0.2f, 1.0f);

    struct Content
    {
        const char *label;
        std::string_view type; // empty for raids, strikes and fractals together
    };
    constexpr auto CONTENTS = std::array{Content{"All Bosses", ""}, Content{"Raids", "raid"}, Content{"Strikes", "strike"},
                                         Content{"Fractals", "fractal"}, Content{"Golems", "golem"}};
    /* Each has its own table, the last one is for bosses that Wingman does not describe. */
    constexpr auto BOSS_TABLES = std::array{Content{"Raids", "raid"}, Content{"Strikes", "strike"}, Content{"Fractals", "fractal"},
                                            Content{"Golems", "golem"}, Content{"Other Bosses", ""}};

    struct Wing
    {
        const char *name;
        ImVec4 color; // similar to the boss icons of Wingman
    };
    const auto WINGS = std::array{
        Wing{"Spirit Vale", ImVec4(0.86f, 0.38f, 0.38f, 1.0f)},
        Wing{"Salvation Pass", ImVec4(0.88f, 0.58f, 0.30f, 1.0f)},
        Wing{"Stronghold of the Faithful", ImVec4(0.85f, 0.78f, 0.44f, 1.0f)},
        Wing{"Bastion of the Penitent", ImVec4(0.45f, 0.78f, 0.40f, 1.0f)},
        Wing{"Hall of Chains", ImVec4(0.40f, 0.78f, 0.73f, 1.0f)},
        Wing{"Mythwright Gambit", ImVec4(0.45f, 0.60f, 0.95f, 1.0f)},
        Wing{"The Key of Ahdashim", ImVec4(0.85f, 0.48f, 0.80f, 1.0f)},
        Wing{"Mount Balrior", ImVec4(0.63f, 0.52f, 0.98f, 1.0f)},
    };

    /* Strikes have no wings, so they are grouped by expansion. */
    struct StrikeGroup
    {
        const char *name;
        const char *tag;
        ImVec4 color;
        std::vector<int> boss_ids;
    };
    const auto STRIKE_GROUPS = std::array{
        StrikeGroup{"The Icebrood Saga", "IBS", ImVec4(0.50f, 0.76f, 0.95f, 1.0f), {22154, 22343, 22492, 22521, 22711}},
        StrikeGroup{"End of Dragons", "EoD", ImVec4(0.36f, 0.78f, 0.66f, 1.0f), {24033, 23957, 24485, 24375}},
        StrikeGroup{"Secrets of the Obscure", "SotO", ImVec4(0.88f, 0.76f, 0.42f, 1.0f), {25705, 25989}},
        StrikeGroup{"Visions of Eternity", "VoE", ImVec4(0.90f, 0.54f, 0.44f, 1.0f), {27124, 28106}},
        StrikeGroup{"Core Game", "Core", ImVec4(0.76f, 0.79f, 0.84f, 1.0f), {25413, 21333}},
    };

    struct Tile
    {
        std::string label;
        std::string value;
        ImVec4 color;
    };

    /* A raid wing, or the strikes of an expansion */
    struct BossGroup
    {
        int order = 0;
        std::string name; // empty for bosses without a group
        std::string tag;  // short, like "W1"
        ImVec4 color;
    };

    struct BossRow
    {
        Wingman::BossKey key;
        std::string name;
        std::string type; // as in Content
        std::string icon_url;
        BossGroup group;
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

    struct Card
    {
        std::string account; // empty until it is drawn
        RaiderCard::Content content;
        std::string texture;
        bool copied = false;
        std::string error;
    } card;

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

    void show_player(const std::string &account)
    {
        if (!Wingman::KillsOf(account).error.empty())
            Wingman::Forget(account);
        Settings::WingmanPlayer = account;
        Settings::Save(Globals::SettingsPath);
    }

    void open_url(const std::string &url)
    {
        ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    std::string with_separators(const int number)
    {
        auto text = std::to_string(number);
        for (auto position = static_cast<int>(text.size()) - 3; position > 0; position -= 3)
            text.insert(position, ",");
        return text;
    }

    int total_of(const std::vector<Wingman::SpecKills> &specs)
    {
        return std::accumulate(specs.begin(), specs.end(), 0, [](const int sum, const Wingman::SpecKills &entry)
                               { return sum + entry.kills; });
    }

    ImVec4 rank_color(const std::string &rank)
    {
        if (rank.starts_with("S"))
            return Theme::GOLD_COLOR;
        if (rank.starts_with("A"))
            return ImVec4(0.55f, 0.85f, 0.5f, 1.0f);
        if (rank.starts_with("B"))
            return ImVec4(0.45f, 0.72f, 0.95f, 1.0f);
        return Theme::MUTED_TEXT_COLOR;
    }

    /* From SSS to F, a plus is better and a minus is worse */
    int rank_value(const std::string &rank)
    {
        if (rank.empty())
            return -1;
        const auto letter = rank.front() == 'S' ? 6 + static_cast<int>(std::ranges::count(rank, 'S')) : 'G' - rank.front();
        return letter * 3 + (rank.ends_with('+') ? 1 : 0) - (rank.ends_with('-') ? 1 : 0);
    }

    const char *mode_suffix(const Wingman::Mode mode)
    {
        switch (mode)
        {
        case Wingman::Mode::Challenge:
            return " CM";
        case Wingman::Mode::Legendary:
            return " LCM";
        default:
            return "";
        }
    }

    bool is_shown(const Wingman::Bosses &bosses, const int boss_id, const Content &content)
    {
        const auto boss = bosses.by_id.find(boss_id);
        if (boss == bosses.by_id.end())
            return content.type.empty();
        const auto &type = boss->second.type;
        return content.type.empty() ? type == "raid" || type == "strike" || type == "fractal" : type == content.type;
    }

    /* All bosses together include the golems here, as on the website of Wingman. */
    std::vector<Wingman::SpecKills> specs_of(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses, const Content &content)
    {
        std::vector<int> boss_ids;
        for (const auto &boss : player.by_boss | std::views::keys)
        {
            if (content.type.empty() || is_shown(bosses, boss.id, content))
                boss_ids.push_back(boss.id);
        }
        return Wingman::SpecsAt(player, boss_ids);
    }

    void render_spec(const Specialization &spec)
    {
        Professions::RenderIcon(spec, ImGui::GetTextLineHeight());
        ImGui::SameLine(0.0f, Theme::Scaled(4.0f));
        ImGui::TextColored(Professions::Find(spec.profession)->color, "%s", spec.name);
    }

    enum class Role
    {
        Dps,
        BoonDps,
        Healer
    };

    /* Wingman does not tell the role. In the logs healers have much less DPS than all others who give boons. */
    Role role_of(const Wingman::Kill &kill, const Wingman::BossDps &boss)
    {
        constexpr auto MIN_BOONS = 30.0;
        constexpr auto MAX_HEALER_DPS = 0.35f; // of the median of all players
        if (kill.boons < MIN_BOONS)
            return Role::Dps;
        return static_cast<float>(kill.dps) < MAX_HEALER_DPS * static_cast<float>(boss.median) ? Role::Healer : Role::BoonDps;
    }

    /* How often a player was far below the top log of the same specialization and role at the same boss */
    struct LowDps
    {
        int kills = 0; // without those as healer
        int low = 0;
        int healer_kills = 0;

        LowDps &operator+=(const LowDps &other)
        {
            kills += other.kills;
            low += other.low;
            healer_kills += other.healer_kills;
            return *this;
        }
    };
    using LowDpsBySpec = std::map<const Specialization *, LowDps>;

    LowDpsBySpec compare_with_top_logs(const Wingman::PatchKills &player, const Wingman::LatestPatch &patch, const Wingman::Bosses &bosses, const Content &content)
    {
        constexpr auto MIN_SHARE = 0.65f; // of the top log
        LowDpsBySpec by_spec;
        for (const auto &kill : player.latest)
        {
            const auto boss = patch.dps_at.find(kill.boss);
            if (kill.patch != patch.name || !is_shown(bosses, kill.boss.id, content) || boss == patch.dps_at.end())
                continue;

            const auto role = role_of(kill, boss->second);
            if (role == Role::Healer)
            {
                ++by_spec[kill.spec].healer_kills;
                continue;
            }
            const auto &top_logs = role == Role::BoonDps ? boss->second.top_boon : boss->second.top;
            if (const auto top = top_logs.find(kill.spec); top != top_logs.end())
            {
                auto &result = by_spec[kill.spec];
                ++result.kills;
                result.low += static_cast<float>(kill.dps) < MIN_SHARE * static_cast<float>(top->second) ? 1 : 0;
            }
        }
        return by_spec;
    }

    std::string low_percentage(const LowDps &result)
    {
        return std::format("{:.0f}%", 100.0f * static_cast<float>(result.low) / static_cast<float>(result.kills));
    }

    void render_low_dps_summary(const Wingman::Bosses &bosses)
    {
        const auto &player = Wingman::PatchKillsOf(Settings::WingmanPlayer);
        const auto &patch = Wingman::CurrentPatch();
        if (player.is_loading || patch.is_loading)
        {
            ImGui::TextDisabled("Loading the DPS of the last kills...");
            return;
        }

        LowDps total;
        for (const auto &result : compare_with_top_logs(player, patch, bosses, CONTENTS[content_index]) | std::views::values)
            total += result;
        ImGui::BeginGroup();
        ImGui::TextUnformatted("More than 35% below the top log:");
        ImGui::SameLine();
        if (total.kills == 0)
            ImGui::TextDisabled("no kills to compare");
        else
        {
            ImGui::TextColored(Theme::AccentColor(), "%s", low_percentage(total).c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("of %d %s", total.kills, total.kills == 1 ? "kill" : "kills");
        }
        ImGui::EndGroup();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("How many kills had more than 35%% less DPS than the top log of the same spec at the same boss.\n"
                              "Kills with quickness or alacrity are compared with the top log of the boon supports.\n"
                              "Kills as healer are not counted, here %d.\n"
                              "Only kills of the current patch in the last 250 logs, as Wingman does not send more.",
                              total.healer_kills);
    }

    /* As many next to each other as there is space for. */
    void render_tiles(const std::vector<Tile> &tiles)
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

    void render_ranks(const Wingman::PlayerRanks &ranks)
    {
        if (ranks.is_loading)
        {
            ImGui::TextDisabled("Loading the ranks...");
            return;
        }
        if (!ranks.error.empty())
        {
            ImGui::TextDisabled("%s", ranks.error.c_str());
            return;
        }

        std::vector<Tile> tiles{Tile{"Overall", ranks.global, rank_color(ranks.global)}};
        for (const auto &[category, rank] : ranks.by_category)
        {
            if (!rank.empty())
                tiles.push_back(Tile{category, rank, rank_color(rank)});
        }
        ImGui::TextDisabled("Ranks in the current patch");
        render_tiles(tiles);
    }

    void render_summary(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses)
    {
        render_ranks(Wingman::RanksOf(Settings::WingmanPlayer));
        render_low_dps_summary(bosses);
        ImGui::Spacing();

        std::vector<Tile> tiles;
        for (const auto &content : CONTENTS)
        {
            if (const auto kills = total_of(specs_of(player, bosses, content)); kills > 0)
                tiles.push_back(Tile{content.label, with_separators(kills), ImGui::GetStyleColorVec4(ImGuiCol_Text)});
        }
        if (!tiles.empty())
        {
            ImGui::TextDisabled("Kills of all time");
            render_tiles(tiles);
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

    BossGroup group_of(const int boss_id, const Wingman::Boss &boss)
    {
        if (boss.type == "raid" && boss.wing > 0)
        {
            const auto tag = std::format("W{}", boss.wing);
            const auto index = static_cast<size_t>(boss.wing) - 1;
            if (index >= WINGS.size())
                return BossGroup{boss.wing, std::format("Wing {}", boss.wing), tag, Theme::SILVER_COLOR};
            return BossGroup{boss.wing, std::format("Wing {} - {}", boss.wing, WINGS[index].name), tag, WINGS[index].color};
        }
        if (boss.type == "strike")
        {
            const auto group = std::ranges::find_if(STRIKE_GROUPS, [boss_id](const StrikeGroup &entry)
                                                    { return std::ranges::contains(entry.boss_ids, boss_id); });
            const auto order = static_cast<int>(group - STRIKE_GROUPS.begin());
            if (group == STRIKE_GROUPS.end())
                return BossGroup{order, "Other Strikes", "", Theme::SILVER_COLOR};
            return BossGroup{order, group->name, group->tag, group->color};
        }
        return {};
    }

    std::vector<BossRow> boss_rows(const Wingman::KillsByBoss &kills_by_boss, const Wingman::PlayerRecords &records, const Wingman::PlayerRanks &ranks, const KillProof::Player &proofs, const Wingman::Bosses &bosses)
    {
        std::vector<BossRow> rows;
        for (const auto &[key, specs] : kills_by_boss)
        {
            if (!is_shown(bosses, key.id, CONTENTS[content_index]))
                continue;

            BossRow row;
            row.key = key;
            if (const auto boss = bosses.by_id.find(key.id); boss != bosses.by_id.end())
            {
                row.name = boss->second.name;
                row.type = boss->second.type;
                row.icon_url = boss->second.icon_url;
                row.group = group_of(key.id, boss->second);
                row.order = boss->second.order;
            }
            else
            {
                row.name = std::format("Boss {}", key.id);
                row.order = key.id;
            }
            row.name += mode_suffix(key.mode);
            for (const auto &[spec, kills] : specs)
                row.specs.push_back(Wingman::SpecKills{spec, kills});
            std::ranges::stable_sort(row.specs, std::greater{}, &Wingman::SpecKills::kills);
            row.kills = total_of(row.specs);
            row.proofs = KillProof::ItemsAt(proofs, key);
            for (const auto &item : row.proofs)
                row.proof_count += item.amount;
            if (const auto record = records.by_boss.find(key); record != records.by_boss.end())
                row.record = record->second;
            if (const auto rank = ranks.damage_by_boss.find(key); rank != ranks.damage_by_boss.end())
                row.rank = rank->second;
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
                return rank_value(row.rank);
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
            ImGui::TextUnformatted(with_separators(row.proof_count).c_str());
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
                ImGui::Text("%s: %s", item.name.c_str(), with_separators(item.amount).c_str());
            ImGui::TextDisabled("Of all time, from KillProof.me");
        }
        ImGui::EndTooltip();
    }

    /* Starts a row with a stripe at the left side, both in the color of the group. */
    void begin_group_row(const ImVec4 &color, const float background_alpha)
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

    void render_group_header(const BossGroup &group, const int kills)
    {
        begin_group_row(group.color, 0.26f);
        ImGui::TextUnformatted(group.name.c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(with_separators(kills).c_str());
    }

    void render_boss_row(const BossRow &row, const KillProof::Player &proofs, const bool with_ranks, const bool with_tag)
    {
        const auto size = ImGui::GetTextLineHeight();
        if (row.group.name.empty())
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
        }
        else
            begin_group_row(row.group.color, 0.06f);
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
        ImGui::TextUnformatted(with_separators(row.kills).c_str());

        ImGui::TableNextColumn();
        render_proofs(row, proofs);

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
                ImGui::TextDisabled("%s", with_separators(kills).c_str());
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
        render_log_link(row.record.dps, with_separators(row.record.dps) + "##Dps", row.record.dps_log, character);

        if (with_ranks)
        {
            ImGui::TableNextColumn();
            ImGui::TextColored(rank_color(row.rank), "%s", row.rank.empty() ? "-" : row.rank.c_str());
            if (!row.rank.empty() && ImGui::IsItemHovered())
                ImGui::SetTooltip("Damage rank compared to all players");
        }

        ImGui::TableNextColumn();
        const auto seconds = row.record.duration_ms / 1000;
        render_log_link(row.record.duration_ms, std::format("{}:{:02}##Time", seconds / 60, seconds % 60), row.record.duration_log, "");

        ImGui::PopID();
        ImGui::PopID();
    }

    void render_boss_table(std::vector<BossRow> rows, const KillProof::Player &proofs, const bool with_ranks)
    {
        constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Sortable;
        if (!ImGui::BeginTable(with_ranks ? "WingmanBosses" : "WingmanBossesAllTime", with_ranks ? 7 : 6, flags))
            return;

        constexpr auto descending = ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_PreferSortDescending;
        ImGui::TableSetupColumn("Boss", ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_DefaultSort, 1.35f, COLUMN_BOSS);
        ImGui::TableSetupColumn("Kills", descending, Theme::Scaled(48.0f), COLUMN_KILLS);
        ImGui::TableSetupColumn("KP", descending, Theme::Scaled(48.0f), COLUMN_PROOFS);
        ImGui::TableSetupColumn("Most Played", ImGuiTableColumnFlags_WidthStretch, 1.0f, COLUMN_SPEC);
        ImGui::TableSetupColumn("Best DPS", descending, Theme::Scaled(76.0f), COLUMN_DPS);
        if (with_ranks)
            ImGui::TableSetupColumn("Rank", descending, Theme::Scaled(44.0f), COLUMN_RANK);
        ImGui::TableSetupColumn("Fastest", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(58.0f), COLUMN_TIME);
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
            render_boss_row(row, proofs, with_ranks, !is_grouped);
        }
        ImGui::EndTable();
    }

    void render_bosses(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses)
    {
        if (ImGui::RadioButton("Current Patch", !all_patches))
            all_patches = false;
        ImGui::SameLine();
        if (ImGui::RadioButton("All Time", all_patches))
            all_patches = true;

        const auto &records = Wingman::RecordsOf(Settings::WingmanPlayer, all_patches);
        static const auto no_patch_kills = Wingman::PatchKills{};
        const auto &patch_kills = all_patches ? no_patch_kills : Wingman::PatchKillsOf(Settings::WingmanPlayer);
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
        const auto rows = boss_rows(kills, records, Wingman::RanksOf(Settings::WingmanPlayer), proofs, bosses);
        if (rows.empty())
        {
            ImGui::TextDisabled(with_patch_kills ? "There are no kills in the current patch." : "There are no kills on Wingman.");
            return;
        }

        ImGui::BeginChild("##BossTables");
        for (const auto &[label, type] : BOSS_TABLES)
        {
            std::vector<BossRow> table_rows;
            std::ranges::copy_if(rows, std::back_inserter(table_rows), [type](const BossRow &row)
                                 { return row.type == type; });
            if (table_rows.empty())
                continue;

            ImGui::PushStyleColor(ImGuiCol_Text, Theme::AccentColor());
            const auto is_open = ImGui::CollapsingHeader(label, ImGuiTreeNodeFlags_DefaultOpen);
            ImGui::PopStyleColor();
            if (!is_open)
                continue;
            ImGui::PushID(label);
            render_boss_table(std::move(table_rows), proofs, !all_patches); /* the ranks are only known for the current patch */
            ImGui::PopID();
            ImGui::Spacing();
        }
        ImGui::EndChild();
    }

    /* Requests the icon, the path is empty as long as it is loading. */
    bool load_icon(const std::string &name, const std::string &url, std::filesystem::path &path)
    {
        Icons::FromUrl(name, url);
        if (Icons::IsLoading(name))
            return false;
        path = Icons::Path(name);
        return true;
    }

    bool load_spec_icon(const Specialization &spec, std::filesystem::path &path)
    {
        return load_icon(std::format("spec_{}", spec.name), SkinPictures::Url(std::format("{} tango icon 200px.png", spec.name)), path);
    }

    /* Returns false as long as something is loading. */
    bool collect_card(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses, RaiderCard::Content &content)
    {
        const auto &ranks = Wingman::RanksOf(Settings::WingmanPlayer);
        const auto &records = Wingman::RecordsOf(Settings::WingmanPlayer, true);
        if (bosses.is_loading || ranks.is_loading || records.is_loading)
            return false;

        content.account = Settings::WingmanPlayer;
        content.rank = RaiderCard::Rank{"RANK", ranks.global, rank_color(ranks.global)};
        for (const auto &[category, rank] : ranks.by_category)
        {
            if (!rank.empty())
                content.category_ranks.push_back(RaiderCard::Rank{category, rank, rank_color(rank)});
        }

        auto is_complete = true;
        const auto specs = specs_of(player, bosses, CONTENTS.front());
        if (!specs.empty())
        {
            const auto &main_spec = *specs.front().spec;
            const auto total = total_of(specs);
            content.spec = main_spec.name;
            content.spec_color = Professions::Find(main_spec.profession)->color;
            content.spec_details = std::format("{:.0f}% of {} kills", 100.0f * static_cast<float>(specs.front().kills) / static_cast<float>(total), with_separators(total));
            is_complete = load_spec_icon(main_spec, content.spec_icon) && is_complete;
        }

        std::map<int, int> kills;
        for (const auto &[key, boss_specs] : player.by_boss)
        {
            if (is_shown(bosses, key.id, CONTENTS.front()))
                kills[key.id] += std::ranges::fold_left(boss_specs | std::views::values, 0, std::plus{});
        }
        const auto name_of = [&bosses](const int boss_id)
        {
            const auto boss = bosses.by_id.find(boss_id);
            return boss != bosses.by_id.end() ? boss->second.name : std::format("Boss {}", boss_id);
        };
        if (const auto signature = std::ranges::max_element(kills, {}, [](const auto &entry)
                                                            { return entry.second; });
            signature != kills.end())
        {
            const auto &[boss_id, count] = *signature;
            const auto boss_specs = Wingman::SpecsAt(player, {boss_id});
            auto row = RaiderCard::Row{"SIGNATURE BOSS", name_of(boss_id), std::format("kills, mostly as {}", boss_specs.front().spec->name), with_separators(count), {}};
            if (const auto boss = bosses.by_id.find(boss_id); boss != bosses.by_id.end())
                is_complete = load_icon(std::format("wingman_{}", boss_id), boss->second.icon_url, row.icon) && is_complete;
            content.rows.push_back(std::move(row));
        }

        const std::pair<const Wingman::BossKey, Wingman::BossRecord> *best = nullptr;
        for (const auto &entry : records.by_boss)
        {
            if (is_shown(bosses, entry.first.id, CONTENTS.front()) && entry.second.spec != nullptr && (best == nullptr || entry.second.dps > best->second.dps))
                best = &entry;
        }
        if (best != nullptr && best->second.dps > 0)
        {
            const auto &[key, record] = *best;
            auto row = RaiderCard::Row{"BEST DPS", name_of(key.id) + mode_suffix(key.mode), std::format("as {}", record.spec->name), with_separators(record.dps), {}};
            is_complete = load_spec_icon(*record.spec, row.icon) && is_complete;
            content.rows.push_back(std::move(row));
        }
        return is_complete;
    }

    void render_card_content(const Wingman::PlayerKills &player, const Wingman::Bosses &bosses)
    {
        if (card.account != Settings::WingmanPlayer)
        {
            RaiderCard::Content content;
            if (!collect_card(player, bosses, content))
            {
                ImGui::TextDisabled("Drawing the card...");
                return;
            }
            card = Card{.account = Settings::WingmanPlayer, .content = content};
            if (content.spec.empty())
                card.error = "This player has no kills on Wingman.";
            else if (auto png = RaiderCard::Draw(content); png.empty())
                card.error = "The card could not be drawn.";
            else
            {
                card.texture = std::format("GW2HB_CARD_{:x}", std::hash<std::string>{}(png));
                Globals::APIDefs->Textures_LoadFromMemory(card.texture.c_str(), png.data(), png.size(), nullptr);
            }
        }
        if (!card.error.empty())
        {
            ImGui::TextColored(ERROR_COLOR, "%s", card.error.c_str());
            return;
        }

        if (ImGui::Button("Copy Picture"))
            card.copied = RaiderCard::CopyToClipboard(RaiderCard::Draw(card.content, COPY_SCALE));
        ImGui::SameLine();
        ImGui::TextDisabled(card.copied ? "Copied! Paste it with Ctrl+V." : "For Discord");

        /* without the scrollbar, as it would come and go with the height of the picture */
        const auto available_width = ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x * 2.0f;
        const auto width = (std::min)(available_width, Theme::Scaled(330.0f));
        const auto size = ImVec2(width, width * static_cast<float>(RaiderCard::HEIGHT) / static_cast<float>(RaiderCard::WIDTH));
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (available_width - width) * 0.5f);
        const auto *texture = Globals::APIDefs->Textures_Get(card.texture.c_str());
        if (texture != nullptr && texture->Resource != nullptr)
            ImGui::Image(texture->Resource, size);
        else
            ImGui::Dummy(size);
    }

    void render_content_combo()
    {
        ImGui::SetNextItemWidth(Theme::Scaled(110.0f));
        if (ImGui::BeginCombo("##WingmanContent", CONTENTS[content_index].label))
        {
            for (auto index = 0; index < static_cast<int>(CONTENTS.size()); ++index)
            {
                if (ImGui::Selectable(CONTENTS[index].label, index == content_index))
                    content_index = index;
            }
            ImGui::EndCombo();
        }
    }

    struct Pick
    {
        std::string label;
        std::string account;
    };

    void render_pick(const Pick &pick, const ImVec4 &label_color)
    {
        ImGui::PushID(pick.account.c_str());
        const auto start = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable("##Pick", pick.account == Settings::WingmanPlayer))
            show_player(pick.account);
        ImGui::PopID();

        auto *draw_list = ImGui::GetWindowDrawList();
        auto position = start;
        if (!pick.label.empty())
        {
            draw_list->AddText(position, ImGui::GetColorU32(label_color), pick.label.c_str());
            position.x += ImGui::CalcTextSize(pick.label.c_str()).x + Theme::Scaled(6.0f);
        }
        draw_list->AddText(position, ImGui::GetColorU32(ImGuiCol_Text), pick.account.c_str());
    }

    /* In two columns if there is space, sorted from top to bottom */
    void render_picks(const char *id, const std::vector<Pick> &picks)
    {
        const auto count = static_cast<int>(picks.size());
        auto width = 0.0f;
        for (const auto &pick : picks)
            width = (std::max)(width, ImGui::CalcTextSize((pick.label + pick.account).c_str()).x + Theme::Scaled(16.0f));
        const auto columns = ImGui::GetContentRegionAvail().x >= width * 2.0f ? 2 : 1;
        const auto rows = (count + columns - 1) / columns;
        if (count == 0 || !ImGui::BeginTable(id, columns, ImGuiTableFlags_SizingStretchSame))
            return;
        for (auto index = 0; index < rows * columns; ++index)
        {
            ImGui::TableNextColumn();
            if (const auto pick = index / columns + index % columns * rows; pick < count)
                render_pick(picks[pick], Theme::MUTED_TEXT_COLOR);
        }
        ImGui::EndTable();
    }

    bool begin_picks(const std::string &label, const bool is_open)
    {
        return ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth |
                                                    (is_open ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None));
    }

    /* The own account, the squad and the best players of Wingman */
    void render_player_list(const std::string &own_account, const std::vector<std::string> &squad)
    {
        constexpr auto RAID_SQUAD_SIZE = size_t{10};

        if (!own_account.empty())
            render_pick(Pick{"You", own_account}, Theme::GOLD_COLOR);

        std::vector<Pick> members;
        for (const auto &account : squad)
        {
            if (account != own_account)
                members.push_back(Pick{"", account});
        }
        if (!members.empty() && begin_picks(std::format("Squad ({})###Squad", members.size()), members.size() <= RAID_SQUAD_SIZE))
            render_picks("##SquadPicks", members);

        if (begin_picks("Top 10 in Raids", true))
        {
            const auto &top = Wingman::CurrentPatch();
            if (top.is_loading)
                ImGui::TextDisabled("Loading the players...");
            else if (!top.error.empty())
                ImGui::TextDisabled("%s", top.error.c_str());
            else if (top.players.empty())
                ImGui::TextDisabled("Wingman has no ranking for this patch yet.");

            std::vector<Pick> best;
            for (const auto &player : top.players)
                best.push_back(Pick{std::format("{}.", best.size() + 1), player.account});
            render_picks("##TopPicks", best);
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
        if ((ImGui::Button("Show") || submitted) && account[0] != '\0')
            show_player(account);
    }

    void render_low_dps_cell(const LowDps &result)
    {
        if (result.kills == 0)
            ImGui::TextDisabled("-");
        else
            ImGui::TextUnformatted(low_percentage(result).c_str());
        if (!ImGui::IsItemHovered())
            return;
        ImGui::BeginTooltip();
        if (result.kills > 0)
            ImGui::Text("%d of the last %d %s in the current patch had more than 35%% less DPS\nthan the top log of this spec at the same boss.",
                        result.low, result.kills, result.kills == 1 ? "kill" : "kills");
        else
            ImGui::TextUnformatted("No kills of the current patch to compare.");
        if (result.healer_kills > 0)
            ImGui::TextDisabled("%d %s as healer not counted", result.healer_kills, result.healer_kills == 1 ? "kill" : "kills");
        ImGui::EndTooltip();
    }

    void render_specs(const std::vector<Wingman::SpecKills> &specs, LowDpsBySpec low_dps)
    {
        constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
        if (!ImGui::BeginTable("WingmanSpecs", 4, flags))
            return;

        ImGui::TableSetupColumn("Spec", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Kills", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(55.0f));
        ImGui::TableSetupColumn("Share", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Low DPS", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Low DPS").x);
        ImGui::TableHeadersRow();
        const auto total = total_of(specs);
        const auto render_row = [total](const Specialization *spec, const std::string &name, const int kills, const LowDps &low)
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
            ImGui::TextUnformatted(with_separators(kills).c_str());
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(color.x * 0.65f, color.y * 0.65f, color.z * 0.65f, 1.0f));
            ImGui::ProgressBar(share, ImVec2(-FLT_MIN, ImGui::GetTextLineHeight()), std::format("{:.0f}%", share * 100.0f).c_str());
            ImGui::PopStyleColor();
            ImGui::TableNextColumn();
            render_low_dps_cell(low);
        };
        for (const auto &[spec, kills] : specs | std::views::take(SHOWN_SPECS))
            render_row(spec, spec->name, kills, low_dps[spec]);
        if (specs.size() > SHOWN_SPECS)
        {
            auto other_kills = 0;
            LowDps others;
            for (const auto &entry : specs | std::views::drop(SHOWN_SPECS))
            {
                other_kills += entry.kills;
                others += low_dps[entry.spec];
            }
            render_row(nullptr, std::format("{} others", specs.size() - SHOWN_SPECS), other_kills, others);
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
    const auto available = ImGui::GetContentRegionAvail();
    const auto side_by_side = available.x >= Theme::Scaled(900.0f);
    const auto width = side_by_side ? std::floor(available.x * 0.34f) : available.x;
    const auto start = ImGui::GetCursorPos();

    render_card("Player", width, player_height, [&]
                {
                    render_player_input();
                    render_player_list(own_account.empty() ? account_of_key() : own_account, squad);
                    if (account.empty())
                    {
                        ImGui::TextWrapped("Pick a player or enter an account name to see the statistics of this player on GW2 Wingman.");
                        return;
                    }
                    if (ImGui::Button("Refresh"))
                    {
                        Wingman::Forget(account);
                        KillProof::Forget(account);
                        card.account.clear();
                        if (key_owner.account.empty())
                            key_owner.key.clear();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("Open Profile"))
                        open_url(Wingman::ProfileUrl(account));
                    render_content_combo();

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
    render_card("Raider Card", width, card_height, [&]
                { render_card_content(player, bosses); });

    if (side_by_side)
        ImGui::SetCursorPos(ImVec2(start.x + width + ImGui::GetStyle().ItemSpacing.x, start.y));
    const auto height = side_by_side ? available.y : (std::max)(ImGui::GetContentRegionAvail().y, Theme::Scaled(350.0f));
    ImGui::BeginGroup(); /* keeps the specs in the column of the bosses */
    Theme::BeginCard("Bosses", ImVec2(0.0f, height));
    render_bosses(player, bosses);
    Theme::EndCard();
    if (const auto specs = specs_of(player, bosses, CONTENTS[content_index]); !specs.empty())
        render_card("Most Played Specs", 0.0f, specs_height, [&]
                    { render_specs(specs, compare_with_top_logs(Wingman::PatchKillsOf(account), Wingman::CurrentPatch(), bosses, CONTENTS[content_index])); });
    ImGui::EndGroup();
}
