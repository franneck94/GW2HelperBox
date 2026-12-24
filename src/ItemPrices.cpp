#include <chrono>
#include <ranges>
#include <string>
#include <vector>

#include "httpclient/httpclient.h"
#include "nlohmann/json.hpp"

#include "ItemPrices.h"

using json = nlohmann::json;

namespace
{
    constexpr auto BATCH_SIZE = 200; // the most IDs the API accepts at once
}

void ItemPrices::Request(const std::vector<int> &item_ids)
{
    for (const auto &chunk : item_ids | std::views::chunk(BATCH_SIZE))
    {
        std::wstring ids;
        for (const auto item_id : chunk)
        {
            if (!ids.empty())
                ids += L",";
            ids += std::to_wstring(item_id);
        }
        batches.push_back(Batch{std::vector<int>(chunk.begin(), chunk.end()),
                                HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/commerce/prices?ids=" + ids)});
    }
}

bool ItemPrices::IsLoading()
{
    std::erase_if(batches, [this](Batch &batch)
                  {
                      if (batch.response.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                          return false;
                      store(batch, batch.response.get());
                      return true; });
    return !batches.empty();
}

const ItemPrice *ItemPrices::Find(const int item_id) const
{
    const auto price = prices.find(item_id);
    return price != prices.end() ? &price->second : nullptr;
}

bool ItemPrices::HasFailed(const int item_id) const
{
    return failed.contains(item_id);
}

void ItemPrices::store(const Batch &batch, const std::string &response)
{
    try
    {
        const auto entries = json::parse(response);
        /* the API answers with an error if none of the items can be traded */
        if (entries.is_array() || entries.value("text", std::string{}) == "all ids provided are invalid")
        {
            if (entries.is_array())
            {
                for (const auto &entry : entries)
                {
                    const auto &buy_orders = entry.at("buys");
                    const auto &listings = entry.at("sells");
                    prices[entry.at("id").get<int>()] = ItemPrice{buy_orders.value("unit_price", 0), listings.value("unit_price", 0), buy_orders.value("quantity", 0), listings.value("quantity", 0)};
                }
            }
            for (const auto item_id : batch.item_ids)
                failed.erase(item_id);
            return;
        }
    }
    catch (const std::exception &)
    {
        /* handled below like any other response without prices */
    }
    failed.insert(batch.item_ids.begin(), batch.item_ids.end());
}
