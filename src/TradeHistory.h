#pragma once

#include <chrono>
#include <map>
#include <string>
#include <utility>
#include <vector>

/* What was bought and sold on the trading post. The API keeps it for 90 days. */
namespace TradeHistory
{
    struct Transaction
    {
        int item_id = 0;
        int price = 0; // of one item
        int quantity = 0;
        bool is_instant = false; // not an order that waited for somebody
    };

    /* From old to new. The ID is only needed for transactions of the same second. */
    using Transactions = std::map<std::pair<std::chrono::sys_seconds, long long>, Transaction>;

    struct ItemSummary
    {
        int item_id = 0;
        long long bought = 0;
        long long sold = 0;
        long long flipped = 0; // the sold ones that were bought on the trading post before
        long long spent = 0;
        long long earned = 0; // after fees
        long long profit = 0; // only of the flipped ones, after fees
    };

    /* Throws an exception with the message of the API if the response is not a list of transactions. */
    Transactions Parse(const std::string &response);
    /* Of everything since the given time. The oldest items are sold first, they can have been bought before that time. */
    std::vector<ItemSummary> Summarize(const Transactions &buys, const Transactions &sells, std::chrono::sys_seconds since);

    struct FilledOrder
    {
        int item_id = 0;
        int quantity = 0;
        long long total = 0; // before fees
        bool is_buy = false;
    };

    /* Checks every minute whether orders of this account were filled. Has to be called in each frame, returns each filled order once. */
    std::vector<FilledOrder> PollFilledOrders(const std::string &api_key);

    /* Loads the transactions when it is called for the first time with this API key. */
    void Render(const std::string &api_key);
}
