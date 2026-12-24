#pragma once

#include <string>

/* The cards of the Calculators tab that compare what can be sold on the trading post. */
namespace Conversions
{
    /* What the currencies of the wallet are worth in gold. */
    void render_currency_converter(float width);
    /* Whether an item brings more when it is sold or when it is salvaged. */
    void render_salvage_calculator(float width);

    struct WalletGold
    {
        bool is_loading = false;
        std::string error;
        long long copper = 0;
    };
    /* Loads the wallet on the first call. */
    WalletGold wallet_gold();
    void refresh_wallet();
}
