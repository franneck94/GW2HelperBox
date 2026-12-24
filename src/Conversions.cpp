#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <future>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "httpclient/httpclient.h"
#include "imgui.h"
#include "nlohmann/json.hpp"

#include "ConversionData.h"
#include "Conversions.h"
#include "Icons.h"
#include "ItemNames.h"
#include "ItemPrices.h"
#include "Settings.h"
#include "Theme.h"

using json = nlohmann::json;

namespace
{
    constexpr auto SALES_AFTER_TAX = 0.85;
    constexpr auto SHOWN_OFFERS = 8;
    constexpr auto SHOWN_LIMITED_OFFERS = 4;
    constexpr auto TRADEABLE_SHARE = 0.1; // of all orders, trading more than that changes the price too much
    constexpr auto MAX_ASKING_FACTOR = 2; // listings far above the highest buy order rarely sell
    constexpr auto MAX_SEARCH_RESULTS = 50;
    const auto ERROR_COLOR = ImVec4(1.0f, 0.6f, 0.2f, 1.0f);
    const auto PROFIT_COLOR = ImVec4(0.4f, 1.0f, 0.4f, 1.0f);

    constexpr auto COIN_ID = 1; // the currency
    constexpr auto ECTO_ID = 19721;
    constexpr std::array SALVAGE_ITEM_IDS = {ECTO_ID, 85016, 84731, 83008}; // always shown, the last three are unidentified gear
    constexpr auto LUCENT_MOTE_ID = 89140;
    constexpr std::array CHARM_IDS = {89103, 89258, 89216};  // Brilliance, Potence, Skill
    constexpr std::array SYMBOL_IDS = {89098, 89141, 89182}; // Control, Enhancement, Pain
    constexpr auto MIN_ECTO_LEVEL = 68;
    constexpr auto COPPER_FED_COST = 3;
    constexpr auto SILVER_FED_COST = 60;

    struct RatedOffer
    {
        const ConversionData::Offer *offer;
        double value;       // copper per unit of the currency
        double spent = 0.0; // how much of the owned currency should be spent on it
    };

    struct RatedCurrency
    {
        int id;
        const char *name;
        const char *icon_url;
        int category;
        long long owned;
        std::vector<RatedOffer> offers; // the ones to spend the currency on first, then by value
        double total_value = 0.0;
    };

    struct SalvageRow
    {
        int item_id;
        std::string name;
        std::string kit;
        double sell_value;
        double salvage_value;
        std::string note;
    };

    /* An item that was picked in the search */
    struct SearchedItem
    {
        int id;
        std::string name;
        std::string type;
        std::string subtype;
        std::string rarity;
        int level = 0;
        bool can_be_salvaged = true;
    };

    ItemPrices prices;
    bool prices_requested = false;
    bool sell_with_orders = false; // list the items instead of selling them to the highest buy order
    bool only_owned_currencies = true;

    std::optional<std::future<std::string>> wallet_future;
    std::map<int, long long> wallet; // currency ID and amount
    std::string wallet_key;
    std::string wallet_error;

    std::vector<SearchedItem> searched_items;
    std::optional<std::future<std::string>> searched_item_future;
    std::string search_error;

    bool is_ready(const std::future<std::string> &future)
    {
        return future.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    }

    std::span<const ConversionData::ItemAmount> items_of(const auto &entry)
    {
        return std::span{ConversionData::ITEMS}.subspan(entry.first_item, entry.item_count);
    }

    void request_prices()
    {
        std::set<int> item_ids = {ECTO_ID, LUCENT_MOTE_ID};
        item_ids.insert_range(CHARM_IDS);
        item_ids.insert_range(SYMBOL_IDS);
        for (const auto &item : ConversionData::ITEMS)
            item_ids.insert(item.item_id);
        for (const auto &salvage : ConversionData::SALVAGE)
            item_ids.insert(salvage.item_id);
        for (const auto &item : searched_items)
            item_ids.insert(item.id);
        prices.Request(std::vector<int>(item_ids.begin(), item_ids.end()));
        prices_requested = true;
    }

    void request_wallet()
    {
        wallet_key = Settings::APIKey;
        wallet.clear();
        wallet_error.clear();
        wallet_future.reset();
        if (!wallet_key.empty())
            wallet_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/account/wallet?access_token=" + std::wstring(wallet_key.begin(), wallet_key.end()));
    }

    void store_wallet()
    {
        if (!wallet_future.has_value() || !is_ready(*wallet_future))
            return;

        try
        {
            const auto response = json::parse(wallet_future->get());
            if (response.is_array())
            {
                for (const auto &currency : response)
                    wallet[currency.value("id", 0)] = currency.value("value", 0LL);
            }
            else
                wallet_error = response.value("text", std::string{"Unexpected response from GW2 API."});
        }
        catch (const std::exception &)
        {
            wallet_error = "The wallet could not be loaded.";
        }
        wallet_future.reset();
    }

    /* Loads the data for both cards when one of them is shown for the first time. */
    void update_data()
    {
        if (!prices_requested)
            request_prices();
        if (wallet_key != Settings::APIKey)
            request_wallet();
        store_wallet();
    }

    /* What selling one item brings after tax, nothing if nobody buys it. */
    double sell_value(const int item_id)
    {
        const auto *price = prices.Find(item_id);
        if (price == nullptr || price->buy_order == 0)
            return 0.0;
        return (sell_with_orders ? std::clamp(price->instant_buy, price->buy_order, price->buy_order * MAX_ASKING_FACTOR) : price->buy_order) * SALES_AFTER_TAX;
    }

    std::optional<double> buy_cost(const int item_id)
    {
        const auto *price = prices.Find(item_id);
        const auto cost = price == nullptr ? 0 : (sell_with_orders ? price->buy_order : price->instant_buy);
        return cost > 0 ? std::optional<double>{cost} : std::nullopt;
    }

    std::optional<double> value_of(const std::span<const ConversionData::ItemAmount> items)
    {
        auto value = 0.0;
        for (const auto &[item_id, amount] : items)
        {
            if (amount > 0.0f)
            {
                value += amount * sell_value(item_id);
                continue;
            }
            const auto cost = buy_cost(item_id);
            if (!cost.has_value())
                return std::nullopt;
            value += amount * *cost;
        }
        return value;
    }

    /* Spends the owned amount on the best offers first, but only as often as the items can be traded. */
    void plan_spending(RatedCurrency &currency)
    {
        std::map<int, double> tradeable;
        const auto tradeable_amount = [&tradeable](const ConversionData::ItemAmount &item) -> double &
        {
            const auto [entry, is_new] = tradeable.try_emplace(item.item_id, 0.0);
            if (const auto *price = prices.Find(item.item_id); is_new && price != nullptr)
                entry->second = (item.amount > 0.0f ? price->demand : price->supply) * TRADEABLE_SHARE;
            return entry->second;
        };

        auto remaining = static_cast<double>(currency.owned);
        for (auto &rated_offer : currency.offers)
        {
            const auto &offer = *rated_offer.offer;
            if (*offer.limit != '\0')
                continue;

            auto purchases = remaining / offer.cost;
            for (const auto &item : items_of(offer))
                purchases = (std::min)(purchases, tradeable_amount(item) / std::abs(item.amount));
            purchases = std::floor(purchases);
            if (purchases < 1.0)
                continue;

            for (const auto &item : items_of(offer))
                tradeable_amount(item) -= purchases * std::abs(item.amount);
            rated_offer.spent = purchases * offer.cost;
            remaining -= rated_offer.spent;
            currency.total_value += rated_offer.spent * rated_offer.value;
        }
        std::ranges::stable_sort(currency.offers, std::greater{}, [](const RatedOffer &rated_offer)
                                 { return rated_offer.spent * rated_offer.value; });
    }

    std::vector<RatedCurrency> rate_currencies()
    {
        std::map<int, RatedCurrency> currencies;
        for (const auto &currency : ConversionData::CURRENCIES)
        {
            const auto owned = wallet.find(currency.id);
            currencies[currency.id] = RatedCurrency{currency.id, currency.name, currency.icon_url, currency.category, owned != wallet.end() ? owned->second : 0, {}};
        }

        for (const auto &offer : ConversionData::OFFERS)
        {
            const auto value = value_of(items_of(offer));
            if (value.has_value() && *value > offer.coins)
                currencies[offer.currency_id].offers.push_back(RatedOffer{&offer, (*value - offer.coins) / offer.cost});
        }

        std::vector<RatedCurrency> rated;
        for (auto &currency : currencies | std::views::values)
        {
            if (currency.offers.empty() || (only_owned_currencies && !wallet.empty() && currency.owned == 0))
                continue;

            std::ranges::sort(currency.offers, std::greater{}, &RatedOffer::value);
            plan_spending(currency);
            rated.push_back(std::move(currency));
        }
        std::ranges::stable_sort(rated, std::greater{}, &RatedCurrency::total_value);
        return rated;
    }

    std::string grouped_number(const long long number)
    {
        auto text = std::to_string(number);
        for (auto position = static_cast<int>(text.size()) - 3; position > 0; position -= 3)
            text.insert(static_cast<size_t>(position), ",");
        return text;
    }

    /* Many currencies are worth less than one copper. */
    void render_unit_value(const double copper)
    {
        if (copper >= 100.0)
            Theme::CoinText(static_cast<long long>(copper));
        else
        {
            ImGui::TextColored(Theme::COPPER_COLOR, "%.2f", copper);
            Theme::Coin(Theme::COPPER_COLOR);
        }
    }

    void render_price_controls(const char *id)
    {
        ImGui::PushID(id);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Sell");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(Theme::Scaled(170.0f));
        auto mode = sell_with_orders ? 1 : 0;
        const char *modes[] = {"Instantly", "With sell orders"};
        if (ImGui::Combo("##SellMode", &mode, modes, IM_ARRAYSIZE(modes)))
            sell_with_orders = mode == 1;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Instantly: to the highest buy orders.\nWith sell orders: for the lowest price of other sellers, but at most twice the highest buy order. This can take long.\nThe trading post tax of 15%% is already deducted.");
        ImGui::SameLine();
        if (prices.IsLoading())
            ImGui::TextUnformatted("Loading prices...");
        else
        {
            if (ImGui::Button("Refresh"))
            {
                request_prices();
                request_wallet();
            }
            if (prices.HasFailures())
            {
                ImGui::SameLine();
                ImGui::TextColored(ERROR_COLOR, "Some prices could not be loaded");
            }
        }
        ImGui::PopID();
    }

    void render_currency_name(const RatedCurrency &currency)
    {
        const auto size = ImGui::GetTextLineHeight();
        const auto *icon = Icons::FromUrl("currency_" + std::to_string(currency.id), currency.icon_url);
        if (icon != nullptr && icon->Resource != nullptr)
            ImGui::Image((ImTextureID)icon->Resource, ImVec2(size, size));
        else
            ImGui::Dummy(ImVec2(size, size));
        ImGui::SameLine(0.0f, Theme::Scaled(5.0f));
        ImGui::TextUnformatted(currency.name);
    }

    void render_offer_row(const RatedOffer &rated)
    {
        const auto &offer = *rated.offer;
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Indent();
        ImGui::TextUnformatted(offer.name);
        if (ImGui::IsItemHovered())
        {
            ImGui::BeginTooltip();
            const auto items = items_of(offer);
            ImGui::Text("%g %s", offer.cost, offer.cost == 1.0f ? "unit of the currency" : "units of the currency");
            if (offer.coins > 0)
            {
                ImGui::SameLine();
                ImGui::TextUnformatted("and");
                ImGui::SameLine();
                Theme::CoinText(offer.coins);
            }
            if (std::ranges::any_of(items, [](const auto &item)
                                    { return item.amount < 0.0f; }))
                ImGui::TextUnformatted("The other ingredients are bought on the trading post.");
            if (items.size() > 1 || items.front().amount != 1.0f)
                ImGui::TextUnformatted("The value is an average, a single one can bring less.");
            ImGui::EndTooltip();
        }
        ImGui::Unindent();
        ImGui::TableNextColumn();
        if (rated.spent > 0.0)
            ImGui::Text("Spend %s", grouped_number(static_cast<long long>(rated.spent)).c_str());
        ImGui::TableNextColumn();
        render_unit_value(rated.value);
        ImGui::TableNextColumn();
        if (rated.spent > 0.0)
            Theme::CoinText(static_cast<long long>(rated.spent * rated.value));
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(offer.source);
        if (*offer.limit != '\0')
        {
            ImGui::SameLine();
            ImGui::TextColored(ERROR_COLOR, "(%s)", offer.limit);
        }
        if (*offer.requirement != '\0')
        {
            ImGui::SameLine();
            ImGui::TextDisabled("(?)");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Needs: %s", offer.requirement);
        }
    }

    /* What to do with the owned amount and the best limited offers, without a wallet simply the best offers. */
    void render_offer_rows(const RatedCurrency &currency)
    {
        const auto is_planned = [](const RatedOffer &rated_offer)
        { return rated_offer.spent > 0.0; };
        const auto is_limited = [](const RatedOffer &rated_offer)
        { return *rated_offer.offer->limit != '\0'; };

        if (currency.total_value <= 0.0)
        {
            std::ranges::for_each(currency.offers | std::views::take(SHOWN_OFFERS), render_offer_row);
            return;
        }
        std::ranges::for_each(currency.offers | std::views::filter(is_planned) | std::views::take(SHOWN_OFFERS), render_offer_row);
        std::ranges::for_each(currency.offers | std::views::filter(is_limited) | std::views::take(SHOWN_LIMITED_OFFERS), render_offer_row);
    }

    void render_currency_row(const RatedCurrency &currency)
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::PushID(currency.id);
        const auto open = ImGui::TreeNodeEx("##Currency", ImGuiTreeNodeFlags_SpanFullWidth);
        ImGui::PopID();
        ImGui::SameLine();
        render_currency_name(currency);
        ImGui::TableNextColumn();
        if (wallet.empty())
            ImGui::TextDisabled("-");
        else
            ImGui::TextUnformatted(grouped_number(currency.owned).c_str());
        ImGui::TableNextColumn();
        const auto &best = currency.offers.front();
        render_unit_value(best.value);
        ImGui::TableNextColumn();
        if (currency.total_value > 0.0)
            Theme::CoinText(static_cast<long long>(currency.total_value));
        else
        {
            ImGui::TextDisabled("-");
            if (!wallet.empty() && ImGui::IsItemHovered())
                ImGui::SetTooltip("The offers are limited, cost more than you have\nor give items that not enough players buy.");
        }
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(best.offer->name);
        if (*best.offer->limit != '\0')
        {
            ImGui::SameLine();
            ImGui::TextColored(ERROR_COLOR, "(%s)", best.offer->limit);
        }

        if (open)
        {
            render_offer_rows(currency);
            ImGui::TreePop();
        }
    }

    /* Returns whether the category is open. */
    bool render_category_row(const char *name, auto &currencies)
    {
        ImGui::TableNextRow();
        ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ImGui::GetColorU32(ImGuiCol_TableHeaderBg));
        ImGui::TableNextColumn();
        ImGui::PushStyleColor(ImGuiCol_Text, Theme::AccentColor());
        const auto open = ImGui::TreeNodeEx(name, ImGuiTreeNodeFlags_SpanFullWidth | ImGuiTreeNodeFlags_DefaultOpen);
        ImGui::PopStyleColor();

        auto total_value = 0.0;
        for (const auto &currency : currencies)
            total_value += currency.total_value;
        ImGui::TableSetColumnIndex(3);
        if (total_value > 0.0)
            Theme::CoinText(static_cast<long long>(total_value));
        return open;
    }

    bool contains_ignoring_case(const std::string_view text, const std::string_view search)
    {
        return !std::ranges::search(text, search, {}, [](const unsigned char character)
                                    { return std::tolower(character); }, [](const unsigned char character)
                                    { return std::tolower(character); })
                    .empty();
    }

    std::vector<const ConversionData::Salvage *> salvage_results(const int item_id)
    {
        std::vector<const ConversionData::Salvage *> results;
        for (const auto &salvage : ConversionData::SALVAGE)
        {
            if (salvage.item_id == item_id)
                results.push_back(&salvage);
        }
        return results;
    }

    const char *item_name(const int item_id)
    {
        const auto item = std::ranges::lower_bound(ItemNames::ITEMS, item_id, {}, &ItemNames::Item::id);
        return item != std::end(ItemNames::ITEMS) && item->id == item_id ? item->name : "?";
    }

    /* The row with the kit that brings the most. */
    SalvageRow rate_researched_item(const int item_id)
    {
        auto row = SalvageRow{item_id, item_name(item_id), "", sell_value(item_id), 0.0, ""};
        for (const auto *salvage : salvage_results(item_id))
        {
            const auto value = value_of(items_of(*salvage)).value_or(0.0) - salvage->kit_cost;
            if (row.kit.empty() || value > row.salvage_value)
            {
                row.kit = salvage->kit;
                row.salvage_value = value;
            }
        }
        return row;
    }

    SalvageRow rate_searched_item(const SearchedItem &item)
    {
        if (!salvage_results(item.id).empty())
            return rate_researched_item(item.id);

        auto row = SalvageRow{item.id, item.name, "", sell_value(item.id), 0.0, ""};
        if (!item.can_be_salvaged)
        {
            row.note = "Can't be salvaged";
            return row;
        }

        if (item.type == "UpgradeComponent" && (item.subtype == "Rune" || item.subtype == "Sigil"))
        {
            for (const auto &upgrade : ConversionData::UPGRADE_SALVAGE)
            {
                if (item.subtype != upgrade.kind || !item.name.starts_with(upgrade.size))
                    continue;
                /* which charm or symbol it is depends on the item, so count the cheapest one */
                const auto &extra_ids = item.subtype == "Rune" ? CHARM_IDS : SYMBOL_IDS;
                const auto extra_value = (std::ranges::min)(extra_ids | std::views::transform(sell_value));
                row.kit = "Any";
                row.salvage_value = upgrade.motes * sell_value(LUCENT_MOTE_ID) + upgrade.extras * extra_value - COPPER_FED_COST;
                return row;
            }
        }

        const auto is_equipment = item.type == "Weapon" || item.type == "Armor" || item.type == "Trinket" || item.type == "Back";
        if (is_equipment && item.level >= MIN_ECTO_LEVEL && (item.rarity == "Rare" || item.rarity == "Exotic"))
        {
            row.kit = "Silver-Fed / Mystic / Master's";
            row.salvage_value = Settings::EctoRate * sell_value(ECTO_ID) - SILVER_FED_COST;
            row.note = "Only the ectos are counted, with the ecto rate from the Settings tab.";
            return row;
        }

        row.note = "No salvage data";
        return row;
    }

    void store_searched_item()
    {
        if (!searched_item_future.has_value() || !is_ready(*searched_item_future))
            return;

        try
        {
            const auto response = json::parse(searched_item_future->get());
            if (response.contains("id"))
            {
                const auto flags = response.value("flags", std::vector<std::string>{});
                auto item = SearchedItem{response.value("id", 0), response.value("name", std::string{}), response.value("type", std::string{}),
                                         response.value("details", json::object()).value("type", std::string{}), response.value("rarity", std::string{}),
                                         response.value("level", 0), std::ranges::find(flags, "NoSalvage") == flags.end()};
                prices.Request({item.id});
                searched_items.insert(searched_items.begin(), std::move(item));
            }
            else
                search_error = response.value("text", std::string{"Unexpected response from GW2 API."});
        }
        catch (const std::exception &)
        {
            search_error = "The item could not be loaded.";
        }
        searched_item_future.reset();
    }

    void render_item_search()
    {
        static char search[64] = {};
        static std::vector<const ItemNames::Item *> results;

        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Check item");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(Theme::Scaled(260.0f));
        if (ImGui::InputTextWithHint("##SalvageSearch", "Name, at least 3 letters", search, sizeof(search)))
        {
            results.clear();
            if (std::string_view{search}.size() >= 3)
            {
                for (const auto &item : ItemNames::ITEMS)
                {
                    if (contains_ignoring_case(item.name, search))
                        results.push_back(&item);
                    if (results.size() == MAX_SEARCH_RESULTS)
                        break;
                }
            }
        }
        ImGui::SameLine();
        if (searched_item_future.has_value())
            ImGui::TextUnformatted("Loading...");
        else if (!search_error.empty())
            ImGui::TextColored(ERROR_COLOR, "%s", search_error.c_str());
        else if (results.empty() && std::string_view{search}.size() >= 3)
            ImGui::TextDisabled("Nothing found");
        else
            ImGui::NewLine();

        if (results.empty())
            return;

        const auto shown_results = static_cast<float>((std::min)(results.size(), size_t{6}));
        if (ImGui::ListBoxHeader("##SalvageSearchResults", ImVec2(-1.0f, ImGui::GetTextLineHeightWithSpacing() * shown_results + ImGui::GetStyle().FramePadding.y * 2.0f)))
        {
            for (const auto *item : results)
            {
                /* many items share a name, but not their stats */
                if (!ImGui::Selectable((std::string(item->name) + "  (" + std::to_string(item->id) + ")").c_str()))
                    continue;
                if (std::ranges::find(searched_items, item->id, &SearchedItem::id) == searched_items.end())
                {
                    search_error.clear();
                    searched_item_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/items/" + std::to_wstring(item->id) + L"?lang=en");
                }
                search[0] = '\0';
                results.clear();
                break;
            }
            ImGui::ListBoxFooter();
        }
    }

    void render_salvage_row(const SalvageRow &row)
    {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(row.name.c_str());
        ImGui::TableNextColumn();
        Theme::CoinText(static_cast<long long>(row.sell_value));
        ImGui::TableNextColumn();
        if (row.kit.empty())
        {
            ImGui::TextDisabled("-");
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", row.note.c_str());
            ImGui::TableNextColumn();
            return;
        }
        Theme::CoinText(static_cast<long long>(row.salvage_value));
        if (!row.note.empty())
        {
            ImGui::SameLine();
            ImGui::TextDisabled("(?)");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", row.note.c_str());
        }

        ImGui::TableNextColumn();
        const auto difference = static_cast<long long>(row.salvage_value) - static_cast<long long>(row.sell_value);
        ImGui::TextColored(difference > 0 ? PROFIT_COLOR : Theme::AccentColor(), difference > 0 ? "Salvage" : "Sell");
        ImGui::SameLine(0.0f, Theme::Scaled(6.0f));
        Theme::CoinText(std::abs(difference));
        ImGui::TableNextColumn();
        if (difference > 0)
            ImGui::TextUnformatted(row.kit.c_str());
        else
            ImGui::TextDisabled("-");
    }
}

Conversions::WalletValue Conversions::wallet_value()
{
    update_data();
    auto value = WalletValue{prices.IsLoading() || wallet_future.has_value(), wallet_error};
    if (value.is_loading || wallet.empty())
        return value;

    if (const auto coins = wallet.find(COIN_ID); coins != wallet.end())
        value.gold = coins->second;
    for (const auto &currency : rate_currencies())
        value.currencies += static_cast<long long>(currency.total_value);
    return value;
}

void Conversions::refresh_wallet()
{
    request_wallet();
}

void Conversions::render_currency_converter(const float width)
{
    update_data();
    const auto currencies = rate_currencies();

    /* the card is as high as its content was in the previous frame, so that only the tab scrolls */
    static auto content_height = 0.0f;
    Theme::BeginCard("Currency Converter", ImVec2(width, Theme::CardHeight(0, 1, content_height)));
    render_price_controls("Currencies");
    const auto content_start = ImGui::GetCursorPosY();

    if (Settings::APIKey.empty())
        ImGui::TextDisabled("Add an API key in the Settings tab to see what your wallet is worth.");
    else if (wallet_future.has_value())
        ImGui::TextDisabled("Loading wallet...");
    else if (!wallet_error.empty())
        ImGui::TextColored(ERROR_COLOR, "%s (the API key needs the \"wallet\" permission)", wallet_error.c_str());
    else
        ImGui::Checkbox("Only currencies I have", &only_owned_currencies);

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
    if (ImGui::BeginTable("CurrencyTable", 5, flags))
    {
        ImGui::TableSetupColumn("Currency", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("You Have", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(90.0f));
        ImGui::TableSetupColumn("Value of One", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(100.0f));
        ImGui::TableSetupColumn("Total Value", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(120.0f));
        ImGui::TableSetupColumn("Best Use", ImGuiTableColumnFlags_WidthStretch, 1.3f);
        ImGui::TableHeadersRow();

        for (size_t category = 0; category < std::size(ConversionData::CURRENCY_CATEGORIES); ++category)
        {
            auto entries = currencies | std::views::filter([category](const RatedCurrency &currency)
                                                           { return currency.category == static_cast<int>(category); });
            if (!entries.empty() && render_category_row(ConversionData::CURRENCY_CATEGORIES[category], entries))
            {
                std::ranges::for_each(entries, render_currency_row);
                ImGui::TreePop();
            }
        }
        ImGui::EndTable();
    }
    if (currencies.empty() && !prices.IsLoading())
        ImGui::TextDisabled("None of your currencies can be turned into gold right now.");

    Theme::MeasureCardContent(content_start, content_height);
    Theme::EndCard();
}

void Conversions::render_salvage_calculator(const float width)
{
    update_data();
    store_searched_item();

    static auto content_height = 0.0f;
    Theme::BeginCard("Salvage or Sell", ImVec2(width, Theme::CardHeight(0, 1, content_height)));
    render_price_controls("Salvage");
    const auto content_start = ImGui::GetCursorPosY();
    render_item_search();

    std::vector<SalvageRow> rows;
    for (const auto &item : searched_items)
        rows.push_back(rate_searched_item(item));

    for (const auto item_id : SALVAGE_ITEM_IDS)
    {
        if (std::ranges::find(searched_items, item_id, &SearchedItem::id) == searched_items.end())
            rows.push_back(rate_researched_item(item_id));
    }
    std::ranges::stable_sort(rows.begin() + static_cast<std::ptrdiff_t>(searched_items.size()), rows.end(), std::greater{},
                             [](const SalvageRow &row)
                             { return row.salvage_value - row.sell_value; });

    constexpr ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
    if (ImGui::BeginTable("SalvageTable", 5, flags))
    {
        ImGui::TableSetupColumn("Item", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn("Sell", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(110.0f));
        ImGui::TableSetupColumn("Salvage", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(125.0f));
        ImGui::TableSetupColumn("Better", ImGuiTableColumnFlags_WidthFixed, Theme::Scaled(150.0f));
        ImGui::TableSetupColumn("Salvage Kit", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableHeadersRow();
        for (const auto &row : rows)
            render_salvage_row(row);
        ImGui::EndTable();
    }

    Theme::MeasureCardContent(content_start, content_height);
    Theme::EndCard();
}
