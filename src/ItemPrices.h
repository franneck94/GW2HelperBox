#pragma once

#include <future>
#include <map>
#include <set>
#include <string>
#include <vector>

struct ItemPrice
{
    int buy_order = 0;   // highest buy order (copper)
    int instant_buy = 0; // lowest sell listing (copper)
    int demand = 0;      // number of items in all buy orders
    int supply = 0;      // number of items in all sell listings
};

/* Loads trading post prices in the background. */
class ItemPrices
{
public:
    /* Adds to the prices that are already there, items with an old price get a new one. */
    void Request(const std::vector<int> &item_ids);
    /* Also stores the prices that have arrived. */
    bool IsLoading();
    /* nullptr if there is no price (yet), account bound items never get one. */
    const ItemPrice *Find(int item_id) const;
    /* Whether the price is missing because of a failed request. */
    bool HasFailed(int item_id) const;
    bool HasFailures() const { return !failed.empty(); }

private:
    struct Batch
    {
        std::vector<int> item_ids;
        std::future<std::string> response;
    };

    void store(const Batch &batch, const std::string &response);

    std::vector<Batch> batches;
    std::map<int, ItemPrice> prices;
    std::set<int> failed;
};
