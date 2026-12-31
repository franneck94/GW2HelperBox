#include <algorithm>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <ctime>
#include <format>
#include <ranges>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <Windows.h>
#include <shellapi.h>

#include "imgui.h"

#include "Icons.h"
#include "Professions.h"
#include "Theme.h"
#include "WingmanLogs.h"

namespace
{
    using WingmanContent::WithSeparators;

    constexpr auto UPDATE_INTERVAL = std::chrono::minutes(10);

    constexpr auto MAX_LOGS = size_t{50}; // Wingman always sends 250

    auto with_fails = false;
    std::set<std::string> closed_days; // as in date_of

    void open_log(const std::string &log)
    {
        ShellExecuteA(nullptr, "open", Wingman::LogUrl(log).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    /* The full path of the combat replayer, empty if no folder of PATH has it */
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

    void open_replay(const std::string &log)
    {
        /* the name is from a website and becomes an argument */
        if (!std::ranges::all_of(log, [](const char c)
                                 { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-'; }))
            return;
        const auto url = Wingman::LogUrl(log);
        ShellExecuteW(nullptr, L"open", replayer_path().c_str(), std::wstring(url.begin(), url.end()).c_str(), nullptr, SW_SHOWNORMAL);
    }

    std::string format_time(const std::time_t time, const char *format)
    {
        std::tm local = {};
        char text[32] = {};
        if (localtime_s(&local, &time) == 0)
            std::strftime(text, sizeof(text), format, &local);
        return text;
    }

    std::string date_of(const std::time_t time)
    {
        return format_time(time, "%d %b %Y");
    }

    std::string name_of_day(const std::string &date)
    {
        constexpr auto DAY = std::time_t{24 * 60 * 60};
        const auto now = std::time(nullptr);
        if (date == date_of(now))
            return "Today";
        return date == date_of(now - DAY) ? "Yesterday" : date;
    }

    std::string format_duration(const int duration_ms)
    {
        const auto seconds = duration_ms / 1000;
        return std::format("{}:{:02}", seconds / 60, seconds % 60);
    }

    /* A log that is the best of all specs has its own color, the best one of only its spec is golden. */
    ImVec4 share_color(const float share, const bool is_best_of_all)
    {
        if (is_best_of_all)
            return ImVec4(0.72f, 0.45f, 1.0f, 1.0f);
        if (share >= 1.0f)
            return Theme::GOLD_COLOR;
        if (share >= 0.8f)
            return ImVec4(0.36f, 0.80f, 0.38f, 1.0f);
        if (share >= 0.5f)
            return ImVec4(0.90f, 0.66f, 0.25f, 1.0f);
        return Theme::MUTED_TEXT_COLOR;
    }

    const Wingman::TopLog *find_top(const std::map<const Specialization *, Wingman::TopLog> &tops, const Specialization *spec)
    {
        const auto top = tops.find(spec);
        return top != tops.end() && top->second.dps > 0 ? &top->second : nullptr;
    }

    /* The top log of all specs that give a boon, nullptr without one */
    const Wingman::TopLog *best_of(const std::map<const Specialization *, Wingman::TopLog> &tops)
    {
        const auto best = std::ranges::max_element(tops, {}, [](const auto &top)
                                                   { return top.second.dps; });
        return best != tops.end() ? &best->second : nullptr;
    }

    int reached_dps(const Wingman::PlayerLog &log)
    {
        return log.boon_dps > 0 ? log.boon_dps : log.dps;
    }

    /* The top logs that a log is compared with, of its spec and of all specs */
    std::pair<const Wingman::TopLog *, const Wingman::TopLog *> tops_of(const Wingman::PlayerLog &log, const Wingman::BossTops *tops)
    {
        if (tops == nullptr)
            return {nullptr, nullptr};
        if (log.boon_dps > 0)
            return {find_top(tops->by_boon_spec, log.spec), best_of(tops->by_boon_spec)};
        return {find_top(tops->by_spec, log.spec), &tops->overall};
    }

    bool is_best_of_all(const Wingman::PlayerLog &log, const Wingman::TopLog *top_of_all)
    {
        return top_of_all != nullptr && top_of_all->dps > 0 && reached_dps(log) >= top_of_all->dps;
    }

    /* How much of the top log was reached. Players who give quickness or alacrity are compared by their boon DPS with
       the top logs of such players. A click opens the top log. */
    void render_share(const char *id, const Wingman::PlayerLog &log, const Wingman::TopLog *top, const bool is_best)
    {
        const auto is_boon = log.boon_dps > 0;
        const auto reached = reached_dps(log);
        const auto *unit = is_boon ? "boon DPS" : "DPS";
        if (top == nullptr || top->dps <= 0 || reached <= 0)
        {
            ImGui::TextDisabled("-");
            return;
        }
        const auto share = static_cast<float>(reached) / static_cast<float>(top->dps);
        const auto color = share_color(share, is_best);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(color.x * 0.6f, color.y * 0.6f, color.z * 0.6f, 1.0f));
        const auto position = ImGui::GetCursorPos();
        const auto size = ImVec2(ImGui::GetContentRegionAvail().x, ImGui::GetTextLineHeight());
        ImGui::ProgressBar((std::min)(share, 1.0f), size, "");
        ImGui::PopStyleColor();
        const auto text = std::format("{:.1f}%", share * 100.0f);
        const auto start = ImGui::GetItemRectMin();
        ImGui::GetWindowDrawList()->AddText(ImVec2(start.x + (size.x - ImGui::CalcTextSize(text.c_str()).x) * 0.5f, start.y), ImGui::GetColorU32(ImGuiCol_Text), text.c_str());
        ImGui::SetCursorPos(position);
        if (ImGui::InvisibleButton(id, size) && !top->log.empty())
            open_log(top->log);
        if (!ImGui::IsItemHovered())
            return;

        ImGui::BeginTooltip();
        ImGui::Text("Top log: %s %s", WithSeparators(top->dps).c_str(), unit);
        if (top->spec != nullptr)
        {
            Professions::RenderIcon(*top->spec, ImGui::GetTextLineHeight());
            ImGui::SameLine(0.0f, Theme::Scaled(4.0f));
            ImGui::Text("%s by %s", top->spec->name, top->account.c_str());
        }
        if (reached < top->dps)
            ImGui::TextDisabled("%s %s more than this log", WithSeparators(top->dps - reached).c_str(), unit);
        if (is_boon)
        {
            ImGui::Separator();
            ImGui::Text("Your boon DPS: about %s", WithSeparators(log.boon_dps).c_str());
            ImGui::TextDisabled("The DPS times the boon uptime");
        }
        if (!top->log.empty())
            ImGui::TextDisabled("Click to open the top log in your browser");
        ImGui::EndTooltip();
    }

    void render_boss(const Wingman::PlayerLog &log, const Wingman::Bosses &bosses)
    {
        const auto size = ImGui::GetTextLineHeight();
        const auto boss = bosses.by_id.find(log.boss.id);
        const auto *icon = boss == bosses.by_id.end() ? nullptr : Icons::FromUrl(std::format("wingman_{}", log.boss.id), boss->second.icon_url);
        if (icon != nullptr && icon->Resource != nullptr)
            ImGui::Image(icon->Resource, ImVec2(size, size), ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), ImVec4(1.0f, 1.0f, 1.0f, log.is_kill ? 1.0f : 0.4f));
        else
            ImGui::Dummy(ImVec2(size, size));
        ImGui::SameLine(0.0f, Theme::Scaled(4.0f));

        if (!replayer_path().empty())
        {
            ImGui::PushID(log.id.c_str());
            if (Theme::SmallButton(">##Replay"))
                open_replay(log.id);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Watch this log in GW2 Combat Replayer");
            ImGui::PopID();
            ImGui::SameLine(0.0f, Theme::Scaled(4.0f));
        }

        const auto name = WingmanContent::NameOf(bosses, log.boss.id) + WingmanContent::ModeSuffix(log.boss.mode);
        if (!log.is_kill)
            ImGui::PushStyleColor(ImGuiCol_Text, Theme::MUTED_TEXT_COLOR);
        if (ImGui::Selectable(name.c_str()))
            open_log(log.id);
        if (!log.is_kill)
            ImGui::PopStyleColor();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s\nClick to open this log in your browser", name.c_str());
    }

    /* At the right of the character, for players whose percentages are about their boon DPS */
    void render_boon_marker()
    {
        constexpr auto *TEXT = "bDPS";
        const auto color = ImVec4(0.45f, 0.75f, 1.0f, 1.0f);
        const auto padding = Theme::Scaled(4.0f);
        const auto width = ImGui::CalcTextSize(TEXT).x + padding * 2.0f;
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (std::max)(ImGui::GetContentRegionAvail().x - width, 0.0f));
        const auto start = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(width, ImGui::GetTextLineHeight()));
        auto *draw_list = ImGui::GetWindowDrawList();
        draw_list->AddRectFilled(start, ImVec2(start.x + width, start.y + ImGui::GetTextLineHeight()), ImGui::GetColorU32(ImVec4(color.x, color.y, color.z, 0.18f)), padding);
        draw_list->AddText(ImVec2(start.x + padding, start.y), ImGui::GetColorU32(color), TEXT);
    }

    void render_character(const Wingman::PlayerLog &log)
    {
        ImGui::BeginGroup();
        if (log.spec != nullptr)
        {
            Professions::RenderIcon(*log.spec, ImGui::GetTextLineHeight());
            ImGui::SameLine(0.0f, Theme::Scaled(4.0f));
        }
        ImGui::TextUnformatted(log.character.c_str());
        if (log.boon_dps > 0)
            render_boon_marker();
        ImGui::EndGroup();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s%s%s%s", log.character.c_str(), log.spec != nullptr ? "\n" : "", log.spec != nullptr ? log.spec->name : "", log.boon_dps > 0 ? ", gives quickness or alacrity (boon DPS log)" : "");
    }

    void render_log(const Wingman::PlayerLog &log, const Wingman::Bosses &bosses)
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        render_boss(log, bosses);
        ImGui::TableNextColumn();
        render_character(log);

        ImGui::TableNextColumn();
        const auto dps = WithSeparators(log.dps);
        if (!log.is_kill)
            ImGui::TextDisabled("%s", dps.c_str());
        else if (log.is_personal_best)
        {
            ImGui::TextColored(Theme::GOLD_COLOR, "%s", dps.c_str());
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Personal best with this spec in this patch");
        }
        else
            ImGui::TextUnformatted(dps.c_str());

        const Wingman::BossTops *tops = nullptr;
        ImGui::TableNextColumn();
        if (!log.is_kill)
        {
            /* the DPS of a fail cannot be compared with the one of a whole fight */
            ImGui::TextDisabled("Fail, %d%% left", log.boss_health);
            ImGui::TableNextColumn();
        }
        else
        {
            const auto &patch = Wingman::PatchOf(log.patch);
            if (const auto boss = patch.tops.find(log.boss); boss != patch.tops.end())
                tops = &boss->second;
            const auto [spec_top, all_top] = tops_of(log, tops);
            const auto is_best = is_best_of_all(log, all_top);
            if (patch.is_loading)
                ImGui::TextDisabled("...");
            else
                render_share("##Spec", log, spec_top, is_best);
            ImGui::TableNextColumn();
            if (patch.is_loading)
                ImGui::TextDisabled("...");
            else
                render_share("##All", log, all_top, is_best);
        }

        ImGui::TableNextColumn();
        const auto duration = format_duration(log.duration_ms);
        if (log.is_kill)
            ImGui::TextUnformatted(duration.c_str());
        else
            ImGui::TextDisabled("%s", duration.c_str());
        if (tops != nullptr && tops->duration_ms > 0 && ImGui::IsItemHovered())
            ImGui::SetTooltip("Fastest kill in this patch: %s", format_duration(tops->duration_ms).c_str());

        ImGui::TableNextColumn();
        ImGui::TextDisabled("%s", format_time(log.end, "%H:%M").c_str());
    }

    /* A click on the row closes or opens the day. Returns false if it is closed. */
    bool render_day(const std::string &date, const size_t log_count)
    {
        const auto &color = Theme::AccentColor();
        ImGui::TableNextRow();
        ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(ImVec4(color.x, color.y, color.z, 0.12f)));
        ImGui::TableNextColumn();

        auto is_closed = closed_days.contains(date);
        const auto start = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable(("##" + date).c_str(), false, ImGuiSelectableFlags_SpanAllColumns))
        {
            is_closed = !is_closed;
            if (is_closed)
                closed_days.insert(date);
            else
                closed_days.erase(date);
        }

        auto *draw_list = ImGui::GetWindowDrawList();
        const auto text_color = ImGui::GetColorU32(color);
        const auto arrow = Theme::Scaled(4.0f);
        const auto center = ImVec2(start.x + Theme::Scaled(6.0f), start.y + ImGui::GetTextLineHeight() * 0.5f);
        if (is_closed)
            draw_list->AddTriangleFilled(ImVec2(center.x - arrow * 0.7f, center.y - arrow), ImVec2(center.x + arrow, center.y), ImVec2(center.x - arrow * 0.7f, center.y + arrow), text_color);
        else
            draw_list->AddTriangleFilled(ImVec2(center.x - arrow, center.y - arrow * 0.7f), ImVec2(center.x + arrow, center.y - arrow * 0.7f), ImVec2(center.x, center.y + arrow), text_color);
        draw_list->AddText(ImVec2(start.x + Theme::Scaled(16.0f), start.y), text_color, std::format("{} ({})", name_of_day(date), log_count).c_str());
        return !is_closed;
    }

    void render_table(const std::vector<const Wingman::PlayerLog *> &logs, const Wingman::Bosses &bosses)
    {
        constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY;
        if (!ImGui::BeginTable("WingmanLogs", 7, flags))
            return;

        const auto fixed = [](const char *name, const float width)
        { ImGui::TableSetupColumn(name, ImGuiTableColumnFlags_WidthFixed, (std::max)(Theme::Scaled(width), ImGui::CalcTextSize(name).x)); };
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Boss", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn("Character", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        fixed("DPS", 52.0f);
        fixed("vs. Same Spec", 104.0f);
        fixed("vs. All Specs", 104.0f);
        fixed("Time", 40.0f);
        fixed("At", 40.0f);
        ImGui::TableHeadersRow();

        for (auto first = logs.begin(); first != logs.end();)
        {
            const auto date = date_of((*first)->end);
            const auto last = std::find_if(first, logs.end(), [&date](const auto *log)
                                           { return date_of(log->end) != date; });
            if (render_day(date, static_cast<size_t>(last - first)))
            {
                for (const auto *log : std::ranges::subrange(first, last))
                {
                    ImGui::PushID(log->id.c_str());
                    render_log(*log, bosses);
                    ImGui::PopID();
                }
            }
            first = last;
        }
        ImGui::EndTable();
    }
}

bool WingmanLogs::RenderSummary(const Wingman::PlayerLog &log)
{
    const auto &patch = Wingman::PatchOf(log.patch);
    if (patch.is_loading)
        return false;
    const Wingman::BossTops *tops = nullptr;
    if (const auto boss = patch.tops.find(log.boss); boss != patch.tops.end())
        tops = &boss->second;

    render_character(log);
    ImGui::Text("DPS %s%s", WithSeparators(log.dps).c_str(), log.boon_dps > 0 ? std::format(", boon DPS {}", WithSeparators(log.boon_dps)).c_str() : "");
    if (log.is_personal_best)
        ImGui::TextColored(Theme::GOLD_COLOR, "Personal best");
    const auto [spec_top, all_top] = tops_of(log, tops);
    const auto is_best = is_best_of_all(log, all_top);
    const auto render_line = [&log, is_best](const char *label, const Wingman::TopLog *top)
    {
        ImGui::TextDisabled("%s", label);
        ImGui::SameLine();
        if (top == nullptr || top->dps <= 0 || reached_dps(log) <= 0)
        {
            ImGui::TextDisabled("-");
            return;
        }
        const auto share = static_cast<float>(reached_dps(log)) / static_cast<float>(top->dps);
        ImGui::TextColored(share_color(share, is_best), "%.1f%%", share * 100.0f);
    };
    render_line("vs. Same Spec", spec_top);
    render_line("vs. All Specs", all_top);
    ImGui::Text("Time %s, at %s", format_duration(log.duration_ms).c_str(), format_time(log.end, "%H:%M").c_str());
    return true;
}

void WingmanLogs::Render(const std::string &account, const Wingman::Bosses &bosses, const WingmanContent::Content &content)
{
    const auto &stats = Wingman::StatsOf(account);
    if (stats.is_loading || bosses.is_loading)
    {
        ImGui::TextDisabled("Loading the logs...");
        return;
    }

    const auto age = std::chrono::steady_clock::now() - stats.loaded_at;
    if (Theme::Button("Update") || age >= UPDATE_INTERVAL)
        Wingman::UpdateStats(account);
    ImGui::SameLine();
    Theme::Checkbox("Fails", &with_fails);
    ImGui::SameLine();
    if (const auto minutes = std::chrono::duration_cast<std::chrono::minutes>(age).count(); stats.is_updating)
        ImGui::TextDisabled("Loading...");
    else if (minutes == 0)
        ImGui::TextDisabled("Updated just now");
    else
        ImGui::TextDisabled("Updated %d min ago", static_cast<int>(minutes));

    if (const auto &patch = Wingman::CurrentPatch(); !patch.error.empty())
        ImGui::TextColored(Theme::WARNING_TEXT_COLOR, "The top logs could not be loaded.");

    std::vector<const Wingman::PlayerLog *> logs;
    for (const auto &log : stats.logs)
    {
        if (logs.size() == MAX_LOGS)
            break;
        if ((log.is_kill || with_fails) && WingmanContent::Contains(content, bosses, log.boss.id))
            logs.push_back(&log);
    }
    if (!logs.empty())
        render_table(logs, bosses);
    else if (stats.logs.empty() && !stats.error.empty())
        ImGui::TextDisabled("%s", stats.error.c_str());
    else
        ImGui::TextDisabled(with_fails ? "There are no logs in the latest 250 ones." : "There are no kills in the latest 250 logs.");
}
