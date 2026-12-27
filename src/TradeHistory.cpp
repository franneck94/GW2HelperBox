#include <algorithm>
#include <array>
#include <chrono>
#include <deque>
#include <format>
#include <future>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "httpclient/httpclient.h"
#include "imgui.h"
#include "nlohmann/json.hpp"

#include "Settings.h"
#include "Shared.h"
#include "Theme.h"
#include "TradeHistory.h"
#include "Trading.h"

using json = nlohmann::json;

namespace
{
    using TradeHistory::FilledOrder;
    using TradeHistory::ItemSummary;
    using TradeHistory::Transactions;

    constexpr auto MAX_PAGES = 100;
    constexpr auto MAX_ROWS = 200;
    constexpr auto POLL_INTERVAL = std::chrono::seconds(60);
    const auto ERROR_COLOR = ImVec4(1.0f, 0.6f, 0.2f, 1.0f);
    const auto PROFIT_COLOR = ImVec4(0.4f, 1.0f, 0.4f, 1.0f);

    struct Period
    {
        const char *name;
        int days;
    };
    constexpr std::array PERIODS = {
        Period{"Last 24 Hours", 1},
        Period{"Last 7 Days", 7},
        Period{"Last 30 Days", 30},
        Period{"Last 90 Days", 90},
    };

    enum Column
    {
        COLUMN_ITEM,
        COLUMN_BOUGHT,
        COLUMN_SOLD,
        COLUMN_SPENT,
        COLUMN_EARNED,
        COLUMN_PROFIT,
        COLUMN_COUNT,
    };

    /* Either everything bought or everything sold */
    struct Side
    {
        const wchar_t *endpoint;
        Transactions transactions;
        std::optional<std::future<std::string>> page_future;
        int page = 0;
        bool is_loaded = false;

        std::optional<std::future<std::string>> poll_future;
        std::set<Transactions::key_type> known;
        bool has_baseline = false; // everything before the first poll is not new
    };

    std::array<Side, 2> create_sides()
    {
        return {Side{.endpoint = L"buys"}, Side{.endpoint = L"sells"}};
    }

    /* The trades of one account */
    struct History
    {
        std::string api_key;
        std::array<Side, 2> sides = create_sides();
        std::optional<std::chrono::steady_clock::time_point> poll_time;
        bool is_requested = false;
        std::string load_error;
        std::vector<ItemSummary> summaries;
        bool is_summary_outdated = true;
    };

    std::map<std::string, History> histories; // by API key
    std::string shown_key;

    /* of the last chosen period, or of the week */
    int period_index()
    {
        const auto period = std::ranges::find(PERIODS, Settings::TradeHistoryDays, &Period::days);
        return period != PERIODS.end() ? static_cast<int>(period - PERIODS.begin()) : 1;
    }

    History &history_of(const std::string &api_key)
    {
        auto &history = histories[api_key];
        history.api_key = api_key;
        return history;
    }

    bool is_ready(const std::future<std::string> &future)
    {
        return future.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }

    std::future<std::string> request_page(const std::string &api_key, const Side &side, const int page)
    {
        const auto token = std::wstring(api_key.begin(), api_key.end());
        return HTTPClient::GetRequestAsync(std::format(L"https://api.guildwars2.com/v2/commerce/transactions/history/{}?page={}&page_size={}&access_token={}",
                                                       side.endpoint, page, Trading::PAGE_SIZE, token));
    }

    void start_loading(History &history)
    {
        history.is_requested = true;
        history.load_error.clear();
        for (auto &side : history.sides)
        {
            side.page = 0;
            side.is_loaded = false;
            side.page_future = request_page(history.api_key, side, 0);
        }
    }

    void store_page(History &history, Side &side)
    {
        if (!side.page_future.has_value() || !is_ready(*side.page_future))
            return;

        const auto response = side.page_future->get();
        side.page_future.reset();
        try
        {
            auto transactions = TradeHistory::Parse(response);
            const auto is_last = transactions.empty();
            side.transactions.merge(transactions);
            history.is_summary_outdated = true;
            ++side.page;
            if (is_last || side.page == MAX_PAGES)
                side.is_loaded = true;
            else
                side.page_future = request_page(history.api_key, side, side.page);
        }
        catch (const std::exception &e)
        {
            history.load_error = e.what();
            side.is_loaded = true;
        }
    }

    void store_poll(History &history, Side &side, const bool is_buy, std::map<std::pair<int, bool>, FilledOrder> &filled_orders)
    {
        if (!side.poll_future.has_value() || !is_ready(*side.poll_future))
            return;

        const auto response = side.poll_future->get();
        side.poll_future.reset();
        try
        {
            auto transactions = TradeHistory::Parse(response);
            for (const auto &[key, transaction] : transactions)
            {
                const auto is_new = side.known.insert(key).second;
                if (!is_new || !side.has_baseline || transaction.is_instant)
                    continue;

                auto &filled_order = filled_orders[{transaction.item_id, is_buy}];
                filled_order.item_id = transaction.item_id;
                filled_order.is_buy = is_buy;
                filled_order.quantity += transaction.quantity;
                filled_order.total += static_cast<long long>(transaction.price) * transaction.quantity;
            }
            side.has_baseline = true;
            if (history.is_requested)
            {
                side.transactions.merge(transactions);
                history.is_summary_outdated = true;
            }
        }
        catch (const std::exception &)
        {
            /* the next poll gets the same transactions */
        }
    }

    bool is_loading(const History &history)
    {
        return std::ranges::any_of(history.sides, [](const Side &side)
                                   { return side.page_future.has_value(); });
    }

    void sort_summaries(std::vector<ItemSummary> &summaries, const ImGuiTableSortSpecs &specs)
    {
        if (specs.SpecsCount == 0)
            return;

        const auto sort_by = [&summaries, &specs](const auto &projection)
        {
            if (specs.Specs[0].SortDirection == ImGuiSortDirection_Ascending)
                std::ranges::stable_sort(summaries, std::less{}, projection);
            else
                std::ranges::stable_sort(summaries, std::greater{}, projection);
        };
        switch (specs.Specs[0].ColumnIndex)
        {
        case COLUMN_ITEM:
            sort_by([](const ItemSummary &summary)
                    { return Trading::ItemName(summary.item_id); });
            break;
        case COLUMN_BOUGHT:
            sort_by(&ItemSummary::bought);
            break;
        case COLUMN_SOLD:
            sort_by(&ItemSummary::sold);
            break;
        case COLUMN_SPENT:
            sort_by(&ItemSummary::spent);
            break;
        case COLUMN_EARNED:
            sort_by(&ItemSummary::earned);
            break;
        default:
            sort_by(&ItemSummary::profit);
        }
    }

    ImVec4 profit_color(const long long profit)
    {
        return profit < 0 ? Theme::WARNING_TEXT_COLOR : PROFIT_COLOR;
    }

    void render_totals(const std::vector<ItemSummary> &summaries)
    {
        auto total = ItemSummary{};
        for (const auto &summary : summaries)
        {
            total.spent += summary.spent;
            total.earned += summary.earned;
            total.profit += summary.profit;
        }

        const auto render_total = [](const char *label, const long long copper, const Theme::CoinStyle &style = {})
        {
            ImGui::TextDisabled("%s", label);
            ImGui::SameLine(0.0f, Theme::Scaled(5.0f));
            Theme::CoinText(copper, style);
        };
        render_total("Spent", total.spent);
        ImGui::SameLine(0.0f, Theme::Scaled(16.0f));
        render_total("Earned", total.earned);
        ImGui::SameLine(0.0f, Theme::Scaled(16.0f));
        render_total("Flip Profit", total.profit, {.color = profit_color(total.profit), .with_sign = true});
        ImGui::SameLine();
        ImGui::TextDisabled("(?)");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Earned is after the fees of 15%%.\nFlip Profit only counts items that you bought and sold on the trading post in the last 90 days.\n"
                              "Items from loot or crafting are in Earned, but not in Flip Profit.");
    }

    void render_quantity(const long long quantity)
    {
        if (quantity == 0)
            ImGui::TextDisabled("-");
        else
            ImGui::Text("%lld", quantity);
    }

    void render_coins(const long long copper)
    {
        if (copper == 0)
            ImGui::TextDisabled("-");
        else
            Theme::CoinText(copper);
    }

    void render_summary(const ItemSummary &summary)
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        const auto name = Trading::ItemName(summary.item_id);
        ImGui::TextUnformatted(name.c_str());
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s\nBought: %lld, Sold: %lld", name.c_str(), summary.bought, summary.sold);
        ImGui::TableNextColumn();
        render_quantity(summary.bought);
        ImGui::TableNextColumn();
        render_quantity(summary.sold);
        ImGui::TableNextColumn();
        render_coins(summary.spent);
        ImGui::TableNextColumn();
        render_coins(summary.earned);
        ImGui::TableNextColumn();
        if (summary.flipped == 0)
            ImGui::TextDisabled("-");
        else
        {
            Theme::CoinText(summary.profit, {.color = profit_color(summary.profit), .with_sign = true});
            if (summary.flipped < summary.sold)
            {
                ImGui::SameLine();
                ImGui::TextDisabled("(?)");
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Of %lld of the %lld sold items, the others were not bought on the trading post in the last 90 days.", summary.flipped, summary.sold);
            }
        }
    }

    void render_table(History &history)
    {
        auto &summaries = history.summaries;
        constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Sortable | ImGuiTableFlags_Hideable;
        const auto is_narrow = ImGui::GetContentRegionAvail().x < Theme::Scaled(700.0f);
        if (!ImGui::BeginTable(is_narrow ? "TradeHistoryTable" : "WideTradeHistoryTable", COLUMN_COUNT, flags))
            return;

        constexpr auto number_flags = ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_PreferSortDescending;
        ImGui::TableSetupColumn("Item", ImGuiTableColumnFlags_WidthStretch);
        const auto optional_flags = number_flags | (is_narrow ? ImGuiTableColumnFlags_DefaultHide : 0);
        ImGui::TableSetupColumn("Bought", optional_flags, Theme::Scaled(60.0f));
        ImGui::TableSetupColumn("Sold", optional_flags, Theme::Scaled(60.0f));
        ImGui::TableSetupColumn("Spent", number_flags, Theme::Scaled(115.0f));
        ImGui::TableSetupColumn("Earned", number_flags, Theme::Scaled(115.0f));
        ImGui::TableSetupColumn("Flip Profit", number_flags | ImGuiTableColumnFlags_DefaultSort, Theme::Scaled(140.0f));
        ImGui::TableHeadersRow();

        if (auto *specs = ImGui::TableGetSortSpecs(); specs != nullptr && (specs->SpecsDirty || history.is_summary_outdated))
        {
            sort_summaries(summaries, *specs);
            specs->SpecsDirty = false;
        }
        history.is_summary_outdated = false;

        std::ranges::for_each(summaries | std::views::take(MAX_ROWS), render_summary);
        ImGui::EndTable();

        if (summaries.size() > MAX_ROWS)
            ImGui::TextDisabled("Only the first %d of %zu items are shown, the sums at the top contain all of them.", MAX_ROWS, summaries.size());
    }
}

TradeHistory::Transactions TradeHistory::Parse(const std::string &response)
{
    if (response.empty())
        throw std::runtime_error("The GW2 API did not answer.");

    const auto entries = json::parse(response);
    if (!entries.is_array())
    {
        const auto error = entries.value("text", std::string{"Unexpected response from GW2 API."});
        if (Trading::IsBehindLastPage(error))
            return {};
        throw std::runtime_error(error);
    }

    Transactions transactions;
    for (const auto &entry : entries)
    {
        const auto created = entry.value("created", std::string{});
        const auto purchased = entry.at("purchased").get<std::string>();
        std::chrono::sys_seconds time;
        std::istringstream stream{purchased.substr(0, std::string_view{"2026-01-31T12:00:00"}.size())}; // always UTC
        if (!(stream >> std::chrono::parse("%FT%T", time)))
            throw std::runtime_error("Unexpected date from GW2 API.");
        transactions.try_emplace({time, entry.at("id").get<long long>()},
                                 Transaction{entry.at("item_id").get<int>(), entry.at("price").get<int>(), entry.at("quantity").get<int>(), created == purchased});
    }
    return transactions;
}

std::vector<TradeHistory::ItemSummary> TradeHistory::Summarize(const Transactions &buys, const Transactions &sells, const std::chrono::sys_seconds since)
{
    struct Stock
    {
        std::chrono::sys_seconds time;
        int price;
        int quantity;
    };

    std::map<int, ItemSummary> summaries;
    std::map<int, std::deque<Stock>> stocks;
    for (const auto &[key, buy] : buys)
    {
        stocks[buy.item_id].push_back(Stock{key.first, buy.price, buy.quantity});
        if (key.first < since)
            continue;
        auto &summary = summaries[buy.item_id];
        summary.bought += buy.quantity;
        summary.spent += static_cast<long long>(buy.price) * buy.quantity;
    }

    for (const auto &[key, sell] : sells)
    {
        auto &stock = stocks[sell.item_id];
        auto open_quantity = sell.quantity;
        auto cost = 0LL;
        while (open_quantity > 0 && !stock.empty() && stock.front().time <= key.first)
        {
            auto &oldest = stock.front();
            const auto quantity = (std::min)(open_quantity, oldest.quantity);
            cost += static_cast<long long>(oldest.price) * quantity;
            open_quantity -= quantity;
            oldest.quantity -= quantity;
            if (oldest.quantity == 0)
                stock.pop_front();
        }
        if (key.first < since)
            continue;

        const auto flipped = sell.quantity - open_quantity;
        auto &summary = summaries[sell.item_id];
        summary.sold += sell.quantity;
        summary.flipped += flipped;
        summary.earned += Trading::AfterFees(static_cast<long long>(sell.price) * sell.quantity);
        summary.profit += Trading::AfterFees(static_cast<long long>(sell.price) * flipped) - cost;
    }

    std::vector<ItemSummary> result;
    for (auto &[item_id, summary] : summaries)
    {
        summary.item_id = item_id;
        result.push_back(summary);
    }
    return result;
}

std::vector<TradeHistory::FilledOrder> TradeHistory::PollFilledOrders(const std::string &api_key)
{
    if (api_key.empty())
        return {};
    auto &history = history_of(api_key);

    const auto now = std::chrono::steady_clock::now();
    if (!history.poll_time.has_value() || now - *history.poll_time >= POLL_INTERVAL)
    {
        history.poll_time = now;
        for (auto &side : history.sides)
            side.poll_future = request_page(history.api_key, side, 0);
    }

    std::map<std::pair<int, bool>, FilledOrder> filled_orders;
    auto &[buys, sells] = history.sides;
    store_poll(history, buys, true, filled_orders);
    store_poll(history, sells, false, filled_orders);
    const auto values = filled_orders | std::views::values;
    return {values.begin(), values.end()};
}

void TradeHistory::Render(const std::string &api_key)
{
    if (api_key.empty())
    {
        ImGui::TextColored(ERROR_COLOR, "Set an API key in the Settings tab to load your trade history.");
        return;
    }

    auto &history = history_of(api_key);
    auto &[buys, sells] = history.sides;
    if (shown_key != api_key)
    {
        /* the period and the sorting may have changed while another account was shown */
        shown_key = api_key;
        history.is_summary_outdated = true;
    }
    if (!history.is_requested)
        start_loading(history);
    for (auto &side : history.sides)
        store_page(history, side);

    ImGui::SetNextItemWidth(Theme::Scaled(160.0f));
    if (Theme::BeginCombo("##TradeHistoryPeriod", PERIODS[period_index()].name))
    {
        for (auto index = 0; index < static_cast<int>(PERIODS.size()); ++index)
        {
            if (ImGui::Selectable(PERIODS[index].name, index == period_index()))
            {
                Settings::TradeHistoryDays = PERIODS[index].days;
                Settings::Save(Globals::SettingsPath);
                history.is_summary_outdated = true;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (is_loading(history))
        ImGui::Text("Loading... (%zu transactions)", buys.transactions.size() + sells.transactions.size());
    else if (Theme::Button("Refresh##TradeHistory"))
        start_loading(history);
    if (!history.load_error.empty())
        ImGui::TextColored(ERROR_COLOR, "The history is incomplete: %s", history.load_error.c_str());
    else if (!is_loading(history) && std::ranges::any_of(history.sides, [](const Side &side)
                                                  { return side.page == MAX_PAGES; }))
        ImGui::TextColored(ERROR_COLOR, "Only the newest %d transactions of each kind were loaded.", MAX_PAGES * Trading::PAGE_SIZE);

    if (history.is_summary_outdated)
    {
        const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
        history.summaries = Summarize(buys.transactions, sells.transactions, now - std::chrono::days{PERIODS[period_index()].days});
    }

    if (history.summaries.empty())
    {
        if (!is_loading(history))
            ImGui::TextDisabled("Nothing was bought or sold in this time.");
        return;
    }
    render_totals(history.summaries);
    render_table(history);
}
