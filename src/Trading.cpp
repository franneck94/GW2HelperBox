#include <algorithm>
#include <chrono>
#include <format>
#include <future>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>

#include "httpclient/httpclient.h"
#include "nlohmann/json.hpp"

#include "ItemNames.h"
#include "Trading.h"

using json = nlohmann::json;

namespace
{
    std::map<int, std::string> loaded_names;
    std::set<int> missing_names;
    std::set<int> requested_names; // only once, some items have no name at all
    std::optional<std::future<std::string>> names_future;
}

std::string Trading::ItemName(const int item_id)
{
    const auto item = std::ranges::lower_bound(ItemNames::ITEMS, item_id, {}, &ItemNames::Item::id);
    if (item != std::end(ItemNames::ITEMS) && item->id == item_id)
        return item->name;
    if (const auto name = loaded_names.find(item_id); name != loaded_names.end())
        return name->second;

    if (!requested_names.contains(item_id))
        missing_names.insert(item_id);
    return std::format("Item #{}", item_id);
}

void Trading::UpdateItemNames()
{
    if (names_future.has_value())
    {
        if (names_future->wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        try
        {
            const auto items = json::parse(names_future->get());
            if (items.is_array())
            {
                for (const auto &item : items)
                    loaded_names[item.at("id").get<int>()] = item.at("name").get<std::string>();
            }
        }
        catch (const std::exception &)
        {
            /* the IDs are shown instead */
        }
        names_future.reset();
    }

    if (missing_names.empty())
        return;

    std::wstring ids;
    for (auto count = 0; count < PAGE_SIZE && !missing_names.empty(); ++count)
    {
        const auto item_id = missing_names.extract(missing_names.begin()).value();
        requested_names.insert(item_id);
        ids += (ids.empty() ? L"" : L",") + std::to_wstring(item_id);
    }
    names_future = HTTPClient::GetRequestAsync(L"https://api.guildwars2.com/v2/items?lang=en&ids=" + ids);
}

bool Trading::IsBehindLastPage(const std::string_view error)
{
    return error.starts_with("page out of range");
}
