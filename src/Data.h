#pragma once

#include <chrono>
#include <future>
#include <list>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Types.h"

/* The open orders of one account */
class MyOrders
{
public:
    bool requested = false;
    bool loaded = false;
    std::string error;
    std::vector<MyOrderEntry> buys;
    std::vector<MyOrderEntry> sells;
    /* orders that are still the best on the market (highest bid / lowest sell) */
    std::vector<MyOrderEntry> buys_current;
    std::vector<MyOrderEntry> sells_current;

    void request(const std::string &api_key);
    void store();
    void shutdown();

private:
    /* fetching orders from the official GW2 API is a two-stage pipeline: first the current
       transactions, then the item names and market prices needed to display and filter them */
    enum class Stage
    {
        Idle,
        Transactions,
        Details,
    };

    Stage stage = Stage::Idle;

    std::vector<MyOrderEntry> raw_buys;
    std::vector<MyOrderEntry> raw_sells;

    std::optional<std::future<std::string>> buys_future;
    std::optional<std::future<std::string>> sells_future;
    std::vector<std::future<std::string>> items_futures;
    std::vector<std::future<std::string>> prices_futures;
};

class Data
{
public:
    bool requested = false;
    bool loaded = false;
    /* The local server did not answer, because it still has to be downloaded or to start. */
    bool is_server_missing = false;

    std::list<Request> futures;
    std::map<std::string, OrderedIntValues> api_data;
    std::map<std::string, OrderedStringValues> api_string_data;

    void requesting();
    void storing();

    std::map<std::string, MyOrders> my_orders; // by API key

    void shutdown();

private:
    void request_prices(std::string request_id);

    std::vector<std::string> unanswered_requests; // are sent again at the retry time
    std::chrono::steady_clock::time_point retry_time{};
};
