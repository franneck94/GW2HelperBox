#include <chrono>
#include <iostream>
#include <list>
#include <map>
#include <ranges>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>

#include "nlohmann/json.hpp"

#include "httpclient/httpclient.h"

#include "API.h"
#include "Constants.h"
#include "Data.h"
#include "Settings.h"
#include "Trading.h"

using json = nlohmann::json;

static constexpr auto RETRY_INTERVAL = std::chrono::seconds(2);

static OrderedIntValues _collect_json(const json &jval, const std::string &prefix)
{
    OrderedIntValues kv;

    if (jval.is_object())
    {
        for (auto it = jval.begin(); it != jval.end(); ++it)
        {
            auto _kv = _collect_json(it.value(), prefix.empty() ? it.key() : prefix + "." + it.key());
            kv.insert(kv.end(), _kv.begin(), _kv.end());
        }
    }
    else if (jval.is_array())
    {
        for (size_t i = 0; i < jval.size(); ++i)
        {
            auto _kv = _collect_json(jval[i], prefix + "[" + std::to_string(i) + "]");
            kv.insert(kv.end(), _kv.begin(), _kv.end());
        }
    }
    else
    {
        if (jval.is_number_integer())
        {
            kv.emplace_back(prefix, static_cast<int>(jval));
        }
    }

    return kv;
}

static OrderedStringValues _collect_json_strings(const json &jval, const std::string &prefix)
{
    OrderedStringValues kv;

    if (jval.is_object())
    {
        for (auto it = jval.begin(); it != jval.end(); ++it)
        {
            auto _kv = _collect_json_strings(it.value(), prefix.empty() ? it.key() : prefix + "." + it.key());
            kv.insert(kv.end(), _kv.begin(), _kv.end());
        }
    }
    else if (jval.is_array())
    {
        for (size_t i = 0; i < jval.size(); ++i)
        {
            auto _kv = _collect_json_strings(jval[i], prefix + "[" + std::to_string(i) + "]");
            kv.insert(kv.end(), _kv.begin(), _kv.end());
        }
    }
    else if (jval.is_string())
    {
        kv.emplace_back(prefix, jval.get<std::string>());
    }

    return kv;
}

#ifdef PUBLIC_COMPILE
/* From the answer of the GW2 API to the one of the price server */
static json _to_server_price(const json &price)
{
    const auto buy = price.at("buys").at("unit_price").get<long long>();
    const auto sell = price.at("sells").at("unit_price").get<long long>();

    auto result = json::object();
    const auto add_coins = [&result](const std::string &name, const long long copper)
    {
        result[name + "_g"] = copper / 10000;
        result[name + "_s"] = copper % 10000 / 100;
        result[name + "_c"] = copper % 100;
    };
    add_coins("buy", buy);
    add_coins("sell", sell);
    add_coins("flip", Trading::AfterFees(sell) - buy);
    add_coins("sell_after_tax", Trading::AfterFees(sell));
    return result;
}
#endif

void Data::request_prices(std::string request_id)
{
    const auto custom_prefix = std::string{"custom_"};
#ifdef PUBLIC_COMPILE
    const auto item_id = request_id.substr(custom_prefix.size()); // there are only custom items
    auto future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/commerce/prices/" + std::wstring(item_id.begin(), item_id.end()));
#else
    const auto path = request_id.starts_with(custom_prefix) ? "price?item_id=" + request_id.substr(custom_prefix.size()) : request_id;
    auto future = HTTPClient::GetRequestAsync(API::LOCAL_API_URL + L"/" + std::wstring(path.begin(), path.end()));
#endif
    futures.push_back(Request(std::move(request_id), std::move(future)));
}

void Data::requesting()
{
    if (futures.empty() && !unanswered_requests.empty() && std::chrono::steady_clock::now() >= retry_time)
    {
        for (auto &request_id : std::exchange(unanswered_requests, {}))
            request_prices(std::move(request_id));
    }

    if (!requested)
    {
        std::wcout << "Requesting data from API...\n";
        futures.clear();
        unanswered_requests.clear();

#ifndef PUBLIC_COMPILE
        for (auto command : API::COMMANDS)
        {
            if (command == "ecto")
                command = "price?item_id=19721";
            else if (command == "rare_gear")
                command = "price?item_id=83008";
            else if (command == "krait_shield_craft" && Settings::EctoRate != 0.90F)
                command = "krait_shield_craft?ecto_rate=" + std::to_string(Settings::EctoRate);
            else if (command == "krait_trident_craft" && Settings::EctoRate != 0.90F)
                command = "krait_trident_craft?ecto_rate=" + std::to_string(Settings::EctoRate);
            else if (command == "krait_focus_craft" && Settings::EctoRate != 0.90F)
                command = "krait_focus_craft?ecto_rate=" + std::to_string(Settings::EctoRate);

            request_prices(std::move(command));
        }
#endif

        for (const auto &custom_item : Settings::CustomItems)
            request_prices("custom_" + std::to_string(custom_item.item_id));

        requested = true;
        api_data.clear();
        api_string_data.clear();
    }
}

void Data::storing()
{
    loaded = futures.empty() && unanswered_requests.empty();

    auto it = futures.begin();

    while (it != futures.end())
    {
        if (it->future.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        {
            auto j = json{};
            auto request_id = it->request_id;
            std::string request;
            try
            {
                request = it->future.get();
                is_server_missing = request.empty();
                if (is_server_missing)
                {
                    unanswered_requests.push_back(std::move(request_id));
                    retry_time = std::chrono::steady_clock::now() + RETRY_INTERVAL;
                    it = futures.erase(it);
                    return;
                }
                j = json::parse(request);
#ifdef PUBLIC_COMPILE
                j = _to_server_price(j);
#endif
            }
            catch (const std::exception &e)
            {
                std::cerr << "Request failed for request_id '" << request_id << "': " << e.what() << std::endl;
                it = futures.erase(it);
                return;
            }

            if (request_id == "price?item_id=19721")
                request_id = "ecto";
            else if (request_id == "price?item_id=83008")
                request_id = "rare_gear";
            else if (request_id.find("krait_shield_craft") != std::string::npos)
                request_id = "krait_shield_craft";
            else if (request_id.find("krait_trident_craft") != std::string::npos)
                request_id = "krait_trident_craft";
            else if (request_id.find("krait_focus_craft") != std::string::npos)
                request_id = "krait_focus_craft";

            auto kv = _collect_json(j, "");
            auto string_kv = _collect_json_strings(j, "");

            api_data[request_id] = kv;
            api_string_data[request_id] = string_kv;
            it = futures.erase(it);
            return; /* return early in this frame */
        }

        ++it;
    }
}

static std::vector<MyOrderEntry> _parse_transactions(const json &jarr)
{
    if (!jarr.is_array())
        throw std::runtime_error(jarr.value("text", std::string{"Unexpected response from GW2 API."}) + " (the API key needs the \"tradingpost\" permission)");

    auto entries = std::vector<MyOrderEntry>{};

    for (const auto &item : jarr)
    {
        entries.push_back(MyOrderEntry{
            .item_id = item.value("item_id", 0),
            .item_name = std::string{},
            .quantity = item.value("quantity", 0),
            .my_price = item.value("price", 0),
            .curr_price = 0,
            .order_id = item.value("id", 0LL),
        });
    }

    return entries;
}

void MyOrders::request(const std::string &api_key)
{
    if (requested)
        return;

    requested = true;
    loaded = false;
    error.clear();

    if (api_key.empty())
    {
        error = "Set an API key in the Settings tab to load your orders.";
        buys.clear();
        sells.clear();
        buys_current.clear();
        sells_current.clear();
        stage = Stage::Idle;
        loaded = true;
        return;
    }

    const auto token = std::wstring(api_key.begin(), api_key.end());
    const std::wstring base = L"https://api.guildwars2.com/v2/commerce/transactions/current/";

    buys_future = HTTPClient::GetRequestAsync(base + L"buys?page=0&page_size=200&access_token=" + token);
    sells_future = HTTPClient::GetRequestAsync(base + L"sells?page=0&page_size=200&access_token=" + token);
    items_futures.clear();
    prices_futures.clear();
    stage = Stage::Transactions;
}

void MyOrders::store()
{
    if (stage == Stage::Transactions)
    {
        if (!buys_future.has_value() || !sells_future.has_value())
            return;
        if (buys_future->wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        if (sells_future->wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;

        try
        {
            raw_buys = _parse_transactions(json::parse(buys_future->get()));
            raw_sells = _parse_transactions(json::parse(sells_future->get()));
        }
        catch (const std::exception &e)
        {
            error = std::string("Failed to load your orders: ") + e.what();
            buys.clear();
            sells.clear();
            buys_current.clear();
            sells_current.clear();
            buys_future.reset();
            sells_future.reset();
            stage = Stage::Idle;
            loaded = true;
            return;
        }

        buys_future.reset();
        sells_future.reset();

        auto ids = std::set<int>{};
        for (const auto &entry : raw_buys)
            ids.insert(entry.item_id);
        for (const auto &entry : raw_sells)
            ids.insert(entry.item_id);

        if (ids.empty())
        {
            error.clear();
            buys.clear();
            sells.clear();
            buys_current.clear();
            sells_current.clear();
            stage = Stage::Idle;
            loaded = true;
            return;
        }

        constexpr auto MAX_IDS = 200; // that the API accepts at once
        for (const auto &chunk : ids | std::views::chunk(MAX_IDS))
        {
            std::wstring ids_param;
            for (const auto id : chunk)
            {
                if (!ids_param.empty())
                    ids_param += L",";
                ids_param += std::to_wstring(id);
            }

            items_futures.push_back(HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/items?lang=en&ids=" + ids_param));
            prices_futures.push_back(HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/commerce/prices?ids=" + ids_param));
        }
        stage = Stage::Details;
        return;
    }

    if (stage == Stage::Details)
    {
        const auto is_ready = [](const std::future<std::string> &future)
        { return future.wait_for(std::chrono::seconds(0)) == std::future_status::ready; };
        if (!std::ranges::all_of(items_futures, is_ready) || !std::ranges::all_of(prices_futures, is_ready))
            return;

        try
        {
            auto names = std::map<int, std::string>{};
            for (auto &future : items_futures)
            {
                for (const auto &item : json::parse(future.get()))
                    names[item.value("id", 0)] = item.value("name", std::string{});
            }

            auto highest_buy = std::map<int, int>{};
            auto lowest_sell = std::map<int, int>{};
            for (auto &future : prices_futures)
            {
                for (const auto &price : json::parse(future.get()))
                {
                    const auto id = price.value("id", 0);
                    if (price.contains("buys"))
                        highest_buy[id] = price["buys"].value("unit_price", 0);
                    if (price.contains("sells"))
                        lowest_sell[id] = price["sells"].value("unit_price", 0);
                }
            }

            const auto lookup_name = [&](int item_id)
            {
                const auto it = names.find(item_id);
                return it != names.end() ? it->second : std::to_string(item_id);
            };

            /* split orders into outbid/undercut ones and those still leading the market */
            buys.clear();
            buys_current.clear();
            for (auto entry : raw_buys)
            {
                const auto it = highest_buy.find(entry.item_id);
                if (it == highest_buy.end())
                    continue;

                entry.item_name = lookup_name(entry.item_id);
                entry.curr_price = it->second;
                if (entry.curr_price > entry.my_price)
                    buys.push_back(std::move(entry));
                else
                    buys_current.push_back(std::move(entry));
            }

            sells.clear();
            sells_current.clear();
            for (auto entry : raw_sells)
            {
                const auto it = lowest_sell.find(entry.item_id);
                if (it == lowest_sell.end())
                    continue;

                entry.item_name = lookup_name(entry.item_id);
                entry.curr_price = it->second;
                if (entry.curr_price != 0 && entry.curr_price < entry.my_price)
                    sells.push_back(std::move(entry));
                else
                    sells_current.push_back(std::move(entry));
            }

            error.clear();
        }
        catch (const std::exception &e)
        {
            error = std::string("Failed to parse order details: ") + e.what();
            buys.clear();
            sells.clear();
            buys_current.clear();
            sells_current.clear();
        }

        items_futures.clear();
        prices_futures.clear();
        raw_buys.clear();
        raw_sells.clear();
        stage = Stage::Idle;
        loaded = true;
    }
}

void Data::shutdown()
{
    for (auto &request : futures)
        request.future.wait();

    futures.clear();

    for (auto &[api_key, orders] : my_orders)
        orders.shutdown();
}

void MyOrders::shutdown()
{
    for (auto *requests : {&items_futures, &prices_futures})
    {
        for (const auto &future : *requests)
            future.wait();
        requests->clear();
    }

    for (auto *future : {&buys_future, &sells_future})
    {
        if (future->has_value())
        {
            (*future)->wait();
            future->reset();
        }
    }

    stage = Stage::Idle;
}
