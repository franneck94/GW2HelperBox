#pragma once

#include <string>
#include <string_view>

/* Things that everything around the trading post needs. */
namespace Trading
{
    constexpr auto PAGE_SIZE = 200; // the most entries the API gives at once

    /* What is left of a sale after the listing and the exchange fee. */
    constexpr long long AfterFees(const long long copper)
    {
        return copper * 85 / 100;
    }

    /* Names of new items are loaded in the background, until then it is the ID. */
    std::string ItemName(int item_id);
    /* Stores the names that have arrived and requests the missing ones. */
    void UpdateItemNames();

    /* The API answers like that behind the last page. */
    bool IsBehindLastPage(std::string_view error);
}
