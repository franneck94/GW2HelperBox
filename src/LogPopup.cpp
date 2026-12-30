#include <algorithm>
#include <array>
#include <chrono>
#include <ctime>
#include <format>
#include <optional>
#include <string>

#include <Windows.h>
#include <shellapi.h>

#include "imgui.h"

#include "FightTimer.h"
#include "Icons.h"
#include "LogPopup.h"
#include "Popup.h"
#include "Settings.h"
#include "Shared.h"
#include "Theme.h"
#include "Wingman.h"
#include "WingmanContent.h"
#include "WingmanLogs.h"

namespace
{
    using Clock = std::chrono::steady_clock;
    using std::chrono::seconds;

    /* Wingman asks to avoid polling. So there are only a few small requests for the kills after a fight, and the large
       one for the logs only when there is a new kill. */
    constexpr auto CHECKS = std::array{seconds(45), seconds(90), seconds(150), seconds(240), seconds(360)};
    constexpr auto MAX_LOG_REQUESTS = 2;    // per fight
    constexpr auto MIN_FIGHT = seconds(30); // shorter ones are not a boss
    constexpr auto COMBAT_GAP = seconds(8); // some bosses leave the combat for a moment
    constexpr auto MIN_POPUP_SECONDS = 15;

    enum class Step
    {
        Idle,
        Waiting, // for the next check
        Kills,
        Logs
    };

    struct Watch
    {
        std::string account;
        std::optional<int> kills; // before the fight, empty as long as they are not known
        bool is_loading_baseline = false;

        std::optional<Clock::time_point> fight_start;
        Clock::time_point last_combat;

        Step step = Step::Idle;
        Clock::time_point fight_end;
        std::time_t fight_end_time = 0;
        size_t check = 0;
        int log_requests = 0;

        std::optional<Wingman::PlayerLog> log; // of the popup
        float shown_seconds = 0.0f;
    } watch;

    int total_of(const Wingman::PlayerKills &player)
    {
        auto total = 0;
        for (const auto &[boss, specs] : player.by_boss)
        {
            for (const auto &[spec, kills] : specs)
                total += kills;
        }
        return total;
    }

    bool is_in_watched_map()
    {
        const auto *rtapi = Globals::RTAPIData;
        return rtapi != nullptr && rtapi->GameBuild != 0 && FightTimer::IsRaidOrStrikeMap(static_cast<int>(rtapi->MapID));
    }

    /* The kills before the first fight, to see which one is new */
    void load_baseline()
    {
        if (watch.kills.has_value() || watch.step != Step::Idle)
            return;
        if (!watch.is_loading_baseline)
        {
            Wingman::RefreshKills(watch.account);
            watch.is_loading_baseline = true;
        }
        const auto &player = Wingman::KillsOf(watch.account);
        if (player.is_loading || player.is_updating)
            return;
        watch.is_loading_baseline = false;
        if (player.error.empty())
            watch.kills = total_of(player);
    }

    void follow_fight()
    {
        const auto now = Clock::now();
        if (Globals::IsInCombat() && is_in_watched_map())
        {
            if (!watch.fight_start.has_value())
                watch.fight_start = now;
            watch.last_combat = now;
            return;
        }
        if (!watch.fight_start.has_value() || now - watch.last_combat < COMBAT_GAP)
            return;

        if (watch.last_combat - *watch.fight_start >= MIN_FIGHT && watch.kills.has_value())
        {
            watch.step = Step::Waiting;
            watch.fight_end = watch.last_combat;
            watch.fight_end_time = std::time(nullptr) - std::chrono::duration_cast<seconds>(now - watch.last_combat).count();
            watch.check = 0;
            watch.log_requests = 0;
        }
        watch.fight_start.reset();
    }

    /* Without an upload, for example after a wipe, the checks simply run out. */
    void next_check()
    {
        ++watch.check;
        watch.step = watch.check < CHECKS.size() ? Step::Waiting : Step::Idle;
    }

    void check_wingman()
    {
        if (watch.step == Step::Waiting && Clock::now() - watch.fight_end >= CHECKS[watch.check])
        {
            Wingman::RefreshKills(watch.account);
            watch.step = Step::Kills;
        }
        else if (watch.step == Step::Kills)
        {
            const auto &player = Wingman::KillsOf(watch.account);
            if (player.is_loading || player.is_updating)
                return;
            if (!player.error.empty() || total_of(player) <= *watch.kills)
            {
                next_check();
                return;
            }
            /* the first call of StatsOf loads them, too */
            Wingman::UpdateStats(watch.account);
            Wingman::StatsOf(watch.account);
            ++watch.log_requests;
            watch.step = Step::Logs;
        }
        else if (watch.step == Step::Logs)
        {
            const auto &stats = Wingman::StatsOf(watch.account);
            if (stats.is_loading || stats.is_updating)
                return;
            /* the clocks of the uploader and of this computer can differ a bit */
            const auto log = std::ranges::find_if(stats.logs, [](const Wingman::PlayerLog &entry)
                                                  { return entry.is_kill && entry.end >= watch.fight_end_time - 120; });
            if (log != stats.logs.end())
            {
                watch.log = *log;
                watch.shown_seconds = 0.0f;
                watch.kills = total_of(Wingman::KillsOf(watch.account));
                watch.step = Step::Idle;
            }
            else if (watch.log_requests < MAX_LOG_REQUESTS)
                next_check();
            else
                watch.step = Step::Idle;
        }
    }

    void render_popup(float &offset_y)
    {
        if (!watch.log.has_value() || (watch.shown_seconds == 0.0f && Settings::HideNotificationsInCombat && Globals::IsInCombat()))
            return;
        const auto &bosses = Wingman::AllBosses();
        if (bosses.is_loading || Wingman::PatchOf(watch.log->patch).is_loading)
            return;

        const auto &log = *watch.log;
        const auto boss = bosses.by_id.find(log.boss.id);
        const auto name = WingmanContent::NameOf(bosses, log.boss.id) + WingmanContent::ModeSuffix(log.boss.mode);
        const auto popup = Popup{
            .id = "NewLog" + log.id,
            .title = name,
            .color = ImVec4(0.45f, 0.75f, 1.0f, 1.0f),
            .icon = boss == bosses.by_id.end() ? nullptr : Icons::FromUrl(std::format("wingman_{}", log.boss.id), boss->second.icon_url),
            .icon_letter = name.empty() ? '?' : name.front(),
            .width = 300.0f,
            .age = watch.shown_seconds,
            .duration = static_cast<float>((std::max)(Settings::PopupSeconds, MIN_POPUP_SECONDS)),
        };
        const auto is_shown = popup.Render(offset_y, [&log]
                                           {
                                               WingmanLogs::RenderSummary(log);
                                               ImGui::TextDisabled("Click to open the log");
                                               if (ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                                                   ShellExecuteA(nullptr, "open", Wingman::LogUrl(log.id).c_str(), nullptr, nullptr, SW_SHOWNORMAL); });

        watch.shown_seconds += (std::min)(ImGui::GetIO().DeltaTime, 0.1f);
        if (!is_shown)
            watch.log.reset();
    }
}

void LogPopup::Update(float &offset_y)
{
    const auto *rtapi = Globals::RTAPIData;
    if (!Settings::ShowLogPopups || rtapi == nullptr || rtapi->GameBuild == 0 || rtapi->AccountName[0] == '\0')
        return;

    /* like ":Name.1234" for some */
    auto account = std::string{rtapi->AccountName};
    if (account.starts_with(':'))
        account.erase(0, 1);
    if (account != watch.account)
        watch = Watch{account};

    if (is_in_watched_map())
        load_baseline();
    else if (watch.step == Step::Idle)
        watch.kills.reset(); // loaded again for the next raid or strike, as kills can be uploaded in between
    follow_fight();
    check_wingman();
    render_popup(offset_y);
}
